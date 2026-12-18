import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GlassStyle
import SheetsGrid as Cells

ApplicationWindow {
    id: root
    width: 1120
    height: 680
    minimumWidth: 640
    minimumHeight: 420
    visible: true
    title: (book.modified ? "• " : "") + book.name

    property bool mayClose: false
    property var afterSave: null
    property bool editing: false
    property string draft: ""
    property point target               // the cell being edited
    property int replaceFrom: -1        // where the reference that is being picked begins
    property var styleNow: ({})
    property var summaryNow: ({})

    // What the selection says in the bars, at most once per frame
    function refresh() {
        styleNow = book.style(grid.current.x, grid.current.y)
        summaryNow = grid.selection.width * grid.selection.height > 1 ? book.summary(grid.selection) : {}
        if (!editing) draft = book.input(grid.current.x, grid.current.y)
        if (!address.activeFocus) address.text = book.addressOf(grid.selection)
    }
    Connections { target: book; function onChanged() { Qt.callLater(root.refresh) } }
    Connections { target: grid; function onSelectionChanged() { Qt.callLater(root.refresh) } }

    function edit(text, inCell = true) {
        target = Qt.point(grid.current.x, grid.current.y)
        draft = text ?? book.input(target.x, target.y)
        editing = true
        const field = inCell ? cellField : bar
        field.forceActiveFocus()
        field.cursorPosition = draft.length
    }
    function stop() { editing = false; replaceFrom = -1; grid.forceActiveFocus(); Qt.callLater(refresh) }
    function commit(columns, rows) {
        if (!editing) return true
        let text = draft
        if (text.startsWith("=") && text.length > 1 && !book.isFormula(text)) {
            const open = text.split("(").length - text.split(")").length // the last bracket is easily forgotten
            if (open > 0 && book.isFormula(text + ")".repeat(open))) text += ")".repeat(open)
            else { toast.show(qsTr("This formula is not complete yet")); return false }
        }
        const at = target
        stop()
        book.setInput(at.x, at.y, text)
        if (columns || rows) grid.move(columns, rows)
        return true
    }
    // A cell clicked while writing a formula goes into it
    function canPick(field) { return editing && draft.startsWith("=") && (replaceFrom >= 0 || /[=(,;+\-*\/^&<>:]\s*$/.test(draft.slice(0, field.cursorPosition))) }
    function pick(area, first) {
        const field = bar.activeFocus ? bar : cellField, end = field.cursorPosition
        if (first && replaceFrom < 0) replaceFrom = end
        const name = book.addressOf(area), from = replaceFrom
        draft = draft.slice(0, from) + name + draft.slice(end)
        field.cursorPosition = from + name.length
    }
    function typedIn(field) { replaceFrom = -1; draft = field.text }

    function guarded(action) {
        if (!commit(0, 0)) return
        if (!book.modified) return action()
        afterSave = action
        unsaved.open()
    }
    function finish() { const action = afterSave; afterSave = null; if (action) action() }
    function openFile(url) { if (!book.load(url)) errorDialog.show(book.error); refresh() }
    function save() {
        if (!commit(0, 0)) return
        if (!book.url.toString()) saveDialog.open()
        else if (book.losses.length) lossDialog.open()
        else saveTo(book.url)
    }
    function saveTo(url) {
        if (/\.(csv|tsv|txt)$/i.test(url.toString()) && book.onlyInXlsx()) { csvDialog.url = url; return csvDialog.open() }
        write(url)
    }
    function write(url) {
        if (book.save(url)) finish()
        else { afterSave = null; errorDialog.show(book.error) }
    }
    function sum() {
        const s = grid.selection
        const text = book.sumFor(grid.current.x, grid.current.y)
        if (s.height > 1 && s.height < 100000) { // below the selected numbers
            for (let c = s.x; c < s.x + s.width; ++c)
                book.setInput(c, s.y + s.height, "=SUM(" + book.addressOf(Qt.rect(c, s.y, 1, s.height)) + ")")
            grid.select(Qt.rect(s.x, s.y + s.height, s.width, 1))
        } else edit(text)
    }
    function format(changes) { book.setStyle(grid.selection, changes) }
    function showFind() { findBar.visible = true; findField.forceActiveFocus(); findField.selectAll() }
    function find(backwards) {
        const hit = book.find(findField.text, Qt.point(grid.current.x, grid.current.y), backwards)
        findBar.missing = findField.length > 0 && hit.x < 0
        if (hit.x >= 0) grid.select(Qt.rect(hit.x, hit.y, 1, 1))
    }

    Component.onCompleted: { if (initialFile.toString()) openFile(initialFile); refresh(); grid.forceActiveFocus() }
    onClosing: close => {
        if (mayClose || (!book.modified && !editing)) return
        close.accepted = false
        guarded(() => { mayClose = true; root.close() })
    }

    Shortcut { sequences: [StandardKey.New]; onActivated: root.guarded(() => { book.clearAll(); grid.forceActiveFocus() }) }
    Shortcut { sequences: [StandardKey.Open]; onActivated: root.guarded(openDialog.open) }
    Shortcut { sequences: [StandardKey.Save]; onActivated: root.save() }
    Shortcut { sequence: "Ctrl+Shift+S"; onActivated: if (root.commit(0, 0)) saveDialog.open() }
    Shortcut { sequence: "Ctrl+F"; onActivated: root.showFind() }
    Shortcut { sequences: ["Ctrl+Z"]; enabled: !root.editing; onActivated: book.undo() }
    Shortcut { sequences: ["Ctrl+Y", "Ctrl+Shift+Z"]; enabled: !root.editing; onActivated: book.redo() }
    Shortcut { sequences: ["Ctrl+C"]; enabled: grid.activeFocus; onActivated: book.copy(grid.selection) }
    Shortcut { sequences: ["Ctrl+X"]; enabled: grid.activeFocus; onActivated: book.copy(grid.selection, true) }
    Shortcut { sequences: ["Ctrl+V"]; enabled: grid.activeFocus; onActivated: root.paste() }
    Shortcut { sequence: "Ctrl+A"; enabled: grid.activeFocus; onActivated: grid.select(Qt.rect(0, 0, 16384, 1048576)) }
    Shortcut { sequence: "Ctrl+D"; enabled: grid.activeFocus; onActivated: root.fillDown() }
    Shortcut { sequence: "Ctrl+B"; onActivated: root.format({ bold: !root.styleNow.bold }) }
    Shortcut { sequence: "Ctrl+I"; onActivated: root.format({ italic: !root.styleNow.italic }) }
    Shortcut { sequence: "Alt+="; enabled: !root.editing; onActivated: root.sum() }
    Shortcut { sequence: "Ctrl+PgDown"; onActivated: if (root.commit(0, 0)) book.sheet = Math.min(book.sheets.length - 1, book.sheet + 1) }
    Shortcut { sequence: "Ctrl+PgUp"; onActivated: if (root.commit(0, 0)) book.sheet = Math.max(0, book.sheet - 1) }
    function paste() { const area = book.paste(grid.selection); if (area.width > 0) grid.select(area) }
    function fillDown() {
        const s = grid.selection
        if (s.height > 1) { book.copy(Qt.rect(s.x, s.y, s.width, 1)); book.paste(Qt.rect(s.x, s.y + 1, s.width, s.height - 1)) }
        else if (s.y > 0) { book.copy(Qt.rect(s.x, s.y - 1, s.width, 1)); book.paste(s) }
    }

    component Tool: ToolButton {
        property string symbol
        property string hint
        display: AbstractButton.IconOnly
        icon.source: "../icons/" + symbol + ".svg"
        focusPolicy: Qt.NoFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered && !down
        ToolTip.delay: 600
    }
    component Divider: Rectangle { implicitWidth: 1; implicitHeight: 20; Layout.leftMargin: 4; Layout.rightMargin: 4; color: Theme.separator }
    component Line: Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }

    header: Column {
        Rectangle {
            width: parent.width; height: 48
            color: Theme.window
            Line {}
            RowLayout {
                anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
                spacing: 2
                ToolButton {
                    text: qsTr("File")
                    focusPolicy: Qt.NoFocus
                    onClicked: fileMenu.popup(this, 0, height + 4)
                    Menu {
                        id: fileMenu
                        MenuItem { text: qsTr("New"); onTriggered: root.guarded(() => { book.clearAll(); grid.forceActiveFocus() }) }
                        MenuItem { text: qsTr("Open…"); onTriggered: root.guarded(openDialog.open) }
                        MenuSeparator {}
                        MenuItem { text: qsTr("Save"); onTriggered: root.save() }
                        MenuItem { text: qsTr("Save as…"); onTriggered: if (root.commit(0, 0)) saveDialog.open() }
                    }
                }
                Divider {}
                Tool { symbol: "undo"; hint: qsTr("Undo"); enabled: book.canUndo && !root.editing; onClicked: book.undo() }
                Tool { symbol: "redo"; hint: qsTr("Redo"); enabled: book.canRedo && !root.editing; onClicked: book.redo() }
                Divider {}
                ComboBox {
                    Layout.preferredWidth: 130
                    focusPolicy: Qt.NoFocus
                    Accessible.name: qsTr("Format")
                    model: [qsTr("Automatic"), qsTr("Number"), qsTr("Currency"), qsTr("Percent"), qsTr("Date"), qsTr("Date and time"), qsTr("Text")]
                    currentIndex: root.styleNow.kind ?? 0
                    onActivated: index => {
                        if (index === 2) root.format({ kind: 2, symbol: root.styleNow.symbol || Qt.locale().currencySymbol() || "$" })
                        else root.format({ kind: index })
                        currentIndex = Qt.binding(() => root.styleNow.kind ?? 0)
                    }
                }
                Tool { symbol: "fewer-decimals"; hint: qsTr("Fewer decimals"); onClicked: root.format({ moreDecimals: -1 }) }
                Tool { symbol: "more-decimals"; hint: qsTr("More decimals"); onClicked: root.format({ moreDecimals: 1 }) }
                Divider {}
                Tool { symbol: "bold"; hint: qsTr("Bold"); checked: !!root.styleNow.bold; onClicked: root.format({ bold: !root.styleNow.bold }) }
                Tool { symbol: "italic"; hint: qsTr("Italic"); checked: !!root.styleNow.italic; onClicked: root.format({ italic: !root.styleNow.italic }) }
                Tool {
                    symbol: "color"; hint: qsTr("Text colour"); onClicked: textColors.open()
                    SwatchPopup {
                        id: textColors
                        colors: ["#5B6270", "#E5484D", "#F0803C", "#B8860B", "#2E9E5B", "#2F7CF6", "#7A5CF0", "#E5559B", "#1A9BB0", "#8B5A2B"]
                        noneText: qsTr("Usual colour")
                        onPicked: value => root.format({ color: value.toString() })
                        onCleared: root.format({ color: "" })
                    }
                }
                Tool {
                    symbol: "highlight"; hint: qsTr("Cell colour"); onClicked: fills.open()
                    SwatchPopup {
                        id: fills
                        colors: ["#FFF3A3", "#FFD9A8", "#FFC9CC", "#F9CCE3", "#DED3FF", "#CFE2FF", "#C5EEF5", "#CBF0D9", "#E6E9EF", "#E8D9C5"]
                        noneText: qsTr("No colour")
                        onPicked: value => root.format({ fill: value.toString() })
                        onCleared: root.format({ fill: "" })
                    }
                }
                Divider { visible: root.width >= 860 }
                Repeater {
                    model: [{ s: "align-left", h: qsTr("Align left") }, { s: "align-center", h: qsTr("Align centre") }, { s: "align-right", h: qsTr("Align right") }]
                    delegate: Tool {
                        required property var modelData
                        required property int index
                        visible: root.width >= 860
                        symbol: modelData.s; hint: modelData.h
                        checked: root.styleNow.align === index + 1
                        onClicked: root.format({ align: checked ? 0 : index + 1 })
                    }
                }
                Divider {}
                Tool { symbol: "sum"; hint: qsTr("Add up"); enabled: !root.editing; onClicked: root.sum() }
                Tool { symbol: "chart"; hint: qsTr("Chart"); onClicked: if (root.commit(0, 0)) chart.show(grid.selection.width * grid.selection.height > 1 ? grid.selection : book.region(grid.current.x, grid.current.y)) }
                Tool { symbol: "search"; hint: qsTr("Find"); onClicked: findBar.visible ? findBar.close() : root.showFind() }
                Tool { symbol: "more"; hint: qsTr("More"); onClicked: cellMenu.popup(this, 0, height + 4) }
                Item { Layout.fillWidth: true }
                Button { text: qsTr("Save"); highlighted: true; focusPolicy: Qt.NoFocus; enabled: book.modified || !book.url.toString(); onClicked: root.save() }
            }
        }
        Rectangle {
            width: parent.width; height: 44
            color: Theme.window
            Line {}
            RowLayout {
                anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
                spacing: 8
                TextField {
                    id: address
                    Layout.preferredWidth: 104
                    implicitHeight: 32
                    horizontalAlignment: Text.AlignHCenter
                    Accessible.name: qsTr("Cell")
                    onAccepted: { const area = book.areaOf(text); if (area.width > 0) grid.select(area); grid.forceActiveFocus(); root.refresh() }
                    Keys.onEscapePressed: { grid.forceActiveFocus(); root.refresh() }
                    onActiveFocusChanged: if (activeFocus) selectAll()
                }
                ToolButton { text: "fx"; font.italic: true; focusPolicy: Qt.NoFocus; Accessible.name: qsTr("Functions"); ToolTip.text: qsTr("Functions"); ToolTip.visible: hovered; ToolTip.delay: 600; onClicked: functionList.open() }
                TextField {
                    id: bar
                    Layout.fillWidth: true
                    implicitHeight: 32
                    Accessible.name: qsTr("Contents of the cell")
                    text: root.draft
                    font.pixelSize: 13
                    onActiveFocusChanged: if (activeFocus && !root.editing) { root.edit(undefined, false) }
                    onTextEdited: root.typedIn(this)
                    Keys.onPressed: event => root.editorKey(event)
                }
            }
        }
        Rectangle {
            id: findBar
            property bool missing: false
            function close() { visible = false; grid.forceActiveFocus() }
            visible: false
            width: parent.width; height: 48
            color: Theme.surface
            Line {}
            RowLayout {
                anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
                spacing: 8
                TextField {
                    id: findField
                    Layout.preferredWidth: 280
                    placeholderText: qsTr("Find")
                    Accessible.name: placeholderText
                    color: findBar.missing ? Theme.danger : Theme.text
                    onAccepted: root.find(false)
                    onTextEdited: findBar.missing = false
                    Keys.onEscapePressed: findBar.close()
                }
                ToolButton { text: "↑"; focusPolicy: Qt.NoFocus; Accessible.name: qsTr("Previous"); onClicked: root.find(true) }
                ToolButton { text: "↓"; focusPolicy: Qt.NoFocus; Accessible.name: qsTr("Next"); onClicked: root.find(false) }
                Item { Layout.fillWidth: true }
                Tool { symbol: "close"; hint: qsTr("Close"); onClicked: findBar.close() }
            }
        }
    }

    function editorKey(event) {
        const shift = event.modifiers & Qt.ShiftModifier
        event.accepted = true
        if (event.key === Qt.Key_Escape) stop()
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) commit(0, shift ? -1 : 1)
        else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) commit(event.key === Qt.Key_Backtab || shift ? -1 : 1, 0)
        else if ((event.key === Qt.Key_Up || event.key === Qt.Key_Down) && !draft.startsWith("=")) commit(0, event.key === Qt.Key_Up ? -1 : 1)
        else event.accepted = false
    }

    Cells.Grid {
        id: grid
        anchors.fill: parent
        book: root.document
        dark: Theme.dark
        focus: true
        picking: root.editing && root.canPick(bar.activeFocus ? bar : cellField)
        formula: root.editing && root.draft.startsWith("=") ? root.draft : ""
        Accessible.role: Accessible.Table
        Accessible.name: qsTr("Cells")
        onTyped: text => root.edit(text)
        onEditRequested: root.edit()
        onDeleteRequested: book.clear(selection)
        onPicked: (area, first) => root.pick(area, first)
        onMenuRequested: (x, y) => { if (root.commit(0, 0)) cellMenu.popup(grid, x, y) }
        onActiveFocusChanged: if (activeFocus && root.editing) root.commit(0, 0)

        Rectangle { // the editor in the cell
            id: cellEditor
            readonly property rect place: { grid.contentX; grid.contentY; grid.headerWidth; return grid.cellRect(root.target.x, root.target.y) }
            visible: root.editing && !bar.activeFocus
            x: place.x - 1; y: place.y - 1
            width: Math.min(Math.max(place.width + 1, cellField.contentWidth + 22), grid.width - Math.max(0, x)); height: place.height + 1
            color: Theme.surface
            border { width: 2; color: Theme.accent }
            TextInput {
                id: cellField
                anchors { fill: parent; leftMargin: 7; rightMargin: 7 }
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                text: root.draft
                font { family: "Inter"; pixelSize: 13 }
                color: Theme.text
                selectByMouse: true
                selectionColor: "#662F7CF6"
                selectedTextColor: Theme.text
                Accessible.name: qsTr("Contents of the cell")
                onTextEdited: root.typedIn(this)
                Keys.onPressed: event => root.editorKey(event)
            }
        }
        ScrollBar {
            id: down
            orientation: Qt.Vertical
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom; topMargin: grid.headerHeight }
            size: (grid.height - grid.headerHeight) / grid.contentHeight
            policy: ScrollBar.AlwaysOn
            onPositionChanged: if (pressed) grid.contentY = position * grid.contentHeight
            Binding { target: down; property: "position"; value: grid.contentY / grid.contentHeight; when: !down.pressed }
        }
        ScrollBar {
            id: across
            orientation: Qt.Horizontal
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: grid.headerWidth }
            size: (grid.width - grid.headerWidth) / grid.contentWidth
            policy: ScrollBar.AlwaysOn
            onPositionChanged: if (pressed) grid.contentX = position * grid.contentWidth
            Binding { target: across; property: "position"; value: grid.contentX / grid.contentWidth; when: !across.pressed }
        }
    }
    readonly property var document: book

    footer: Rectangle {
        implicitHeight: 40
        color: Theme.window
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        RowLayout {
            anchors { fill: parent; leftMargin: 10; rightMargin: 14; topMargin: 1 }
            spacing: 4
            ListView {
                Layout.fillWidth: true
                Layout.maximumWidth: contentWidth
                implicitHeight: 30
                orientation: ListView.Horizontal
                spacing: 4
                clip: true
                model: book.sheets
                currentIndex: book.sheet
                delegate: ToolButton {
                    required property string modelData
                    required property int index
                    implicitHeight: 30
                    text: modelData
                    font { pixelSize: 12; weight: checked ? Font.DemiBold : Font.Normal }
                    checked: index === book.sheet
                    focusPolicy: Qt.NoFocus
                    onClicked: if (root.commit(0, 0)) book.sheet = index
                    onDoubleClicked: rename.open()
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: if (root.commit(0, 0)) { book.sheet = parent.index; sheetMenu.popup() } }
                }
            }
            Tool { implicitHeight: 30; symbol: "plus"; hint: qsTr("New sheet"); onClicked: if (root.commit(0, 0)) book.addSheet() }
            Item { Layout.fillWidth: true }
            component Fact: Label { color: Theme.textSecondary; font.pixelSize: 12; Layout.leftMargin: 10; elide: Text.ElideRight }
            Fact { visible: (root.summaryNow.numbers ?? 0) > 0 && root.width > 900; text: qsTr("Smallest %1").arg(root.summaryNow.least) }
            Fact { visible: (root.summaryNow.numbers ?? 0) > 0 && root.width > 900; text: qsTr("Largest %1").arg(root.summaryNow.most) }
            Fact { visible: (root.summaryNow.numbers ?? 0) > 0; text: qsTr("Average %1").arg(root.summaryNow.average) }
            Fact { visible: (root.summaryNow.count ?? 0) > 0; text: qsTr("Count %1").arg(root.summaryNow.count) }
            Fact { visible: (root.summaryNow.numbers ?? 0) > 0; color: Theme.text; font.weight: Font.DemiBold; text: qsTr("Sum %1").arg(root.summaryNow.sum) }
        }
    }

    Menu {
        id: cellMenu
        readonly property rect area: grid.selection
        readonly property bool wholeRows: area.width >= 16384
        readonly property bool wholeColumns: area.height >= 1048576
        readonly property int rows: wholeColumns ? 1 : area.height
        readonly property int columns: wholeRows ? 1 : area.width
        MenuItem { text: qsTr("Cut"); onTriggered: book.copy(grid.selection, true) }
        MenuItem { text: qsTr("Copy"); onTriggered: book.copy(grid.selection) }
        MenuItem { text: qsTr("Paste"); onTriggered: root.paste() }
        MenuItem { text: qsTr("Clear"); onTriggered: book.clear(grid.selection) }
        MenuSeparator {}
        MenuItem { enabled: !cellMenu.wholeColumns; text: cellMenu.rows > 1 ? qsTr("Insert %1 rows above").arg(cellMenu.rows) : qsTr("Insert a row above"); onTriggered: book.insertRows(grid.selection.y, cellMenu.rows) }
        MenuItem { enabled: !cellMenu.wholeRows; text: cellMenu.columns > 1 ? qsTr("Insert %1 columns on the left").arg(cellMenu.columns) : qsTr("Insert a column on the left"); onTriggered: book.insertColumns(grid.selection.x, cellMenu.columns) }
        MenuItem { enabled: !cellMenu.wholeColumns; text: cellMenu.rows > 1 ? qsTr("Delete %1 rows").arg(cellMenu.rows) : qsTr("Delete the row"); onTriggered: book.removeRows(grid.selection.y, cellMenu.rows) }
        MenuItem { enabled: !cellMenu.wholeRows; text: cellMenu.columns > 1 ? qsTr("Delete %1 columns").arg(cellMenu.columns) : qsTr("Delete the column"); onTriggered: book.removeColumns(grid.selection.x, cellMenu.columns) }
        MenuSeparator {}
        MenuItem { text: qsTr("Sort, smallest first"); onTriggered: book.sort(grid.selection, grid.current.x, true) }
        MenuItem { text: qsTr("Sort, largest first"); onTriggered: book.sort(grid.selection, grid.current.x, false) }
    }
    Menu {
        id: sheetMenu
        MenuItem { text: qsTr("Rename…"); onTriggered: rename.open() }
        MenuItem { text: qsTr("Delete"); enabled: book.sheets.length > 1; onTriggered: book.removeSheet(book.sheet) }
    }

    DropArea { anchors.fill: parent; onDropped: drop => { if (drop.hasUrls) { const url = drop.urls[0]; root.guarded(() => root.openFile(url)) } } }
    Toast { id: toast }
    Chart { id: chart; onClosed: grid.forceActiveFocus() }

    FileChooser { id: openDialog; title: qsTr("Open"); nameFilters: [qsTr("Tables (*.xlsx *.csv *.tsv)"), qsTr("All files (*)")]; onAccepted: root.openFile(selectedFile) }
    FileChooser { id: saveDialog; title: qsTr("Save as"); saving: true; suggestion: book.name.replace(/\.[^.]+$/, ""); nameFilters: [qsTr("Excel spreadsheet (*.xlsx)"), qsTr("Plain table (*.csv)")]; onAccepted: root.saveTo(selectedFile); onRejected: root.afterSave = null }

    Dialog {
        id: functionList
        title: qsTr("Functions")
        modal: true
        width: 520
        height: Math.min(520, root.height - 80)
        standardButtons: Dialog.Cancel
        contentItem: ListView {
            clip: true
            model: book.functions()
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: entry
                required property var modelData
                width: ListView.view.width - 10
                height: 48
                Accessible.name: modelData.name
                background: Rectangle { radius: Theme.radiusS; color: entry.hovered || entry.visualFocus ? Theme.hover : "transparent" }
                contentItem: Column {
                    Label { text: entry.modelData.name; font { pixelSize: 13; weight: Font.DemiBold } }
                    Label { text: entry.modelData.hint; color: Theme.textSecondary; font.pixelSize: 12; width: parent.width; elide: Text.ElideRight }
                }
                onClicked: { functionList.close(); root.edit((root.draft.startsWith("=") ? root.draft : "=") + modelData.name + "(") }
            }
        }
    }
    Dialog {
        id: rename
        title: qsTr("Rename the sheet")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: TextField { id: renameField; maximumLength: 31; Accessible.name: qsTr("Name"); onAccepted: rename.accept() }
        onOpened: { renameField.text = book.sheets[book.sheet]; renameField.selectAll(); renameField.forceActiveFocus() }
        onAccepted: if (!book.renameSheet(book.sheet, renameField.text)) errorDialog.show(book.error)
        onClosed: grid.forceActiveFocus()
    }
    Dialog {
        id: errorDialog
        function show(text) { errorText.text = text; open() }
        title: qsTr("That did not work")
        modal: true
        width: 420
        standardButtons: Dialog.Ok
        contentItem: Label { id: errorText; wrapMode: Text.Wrap }
    }
    Dialog {
        id: lossDialog
        title: qsTr("Some parts of this file cannot be kept")
        modal: true
        width: 460
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("Sheets does not know: %1. If you save over the original, they will be gone. A copy keeps the original as it is.").arg(book.losses.join(", ")) }
        onRejected: root.afterSave = null
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Save anyway"); DialogButtonBox.buttonRole: DialogButtonBox.ActionRole; onClicked: { lossDialog.close(); root.saveTo(book.url) } }
            Button { text: qsTr("Save a copy…"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: saveDialog.open()
    }
    Dialog {
        id: csvDialog
        property url url
        title: qsTr("Save as a plain table?")
        modal: true
        width: 440
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("A .csv file keeps only the values of this one sheet. Formulas, formats and other sheets will not be in it.") }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Values only"); DialogButtonBox.buttonRole: DialogButtonBox.ActionRole; onClicked: { csvDialog.close(); root.write(csvDialog.url) } }
            Button { text: qsTr("Keep everything (.xlsx)…"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: saveDialog.open()
        onRejected: root.afterSave = null
    }
    Dialog {
        id: unsaved
        title: qsTr("Save “%1”?").arg(book.name)
        modal: true
        width: 420
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("If you do not save, your latest changes will be lost.") }
        onRejected: root.afterSave = null
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Don't save"); DialogButtonBox.buttonRole: DialogButtonBox.ActionRole; onClicked: { unsaved.close(); root.finish() } }
            Button { text: qsTr("Save"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: root.save()
    }
}
