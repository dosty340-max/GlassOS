import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FilesModel
import GlassStyle

ApplicationWindow {
    id: root
    width: 1080
    height: 700
    minimumWidth: 640
    minimumHeight: 420
    visible: true
    title: nameOf(files.path)

    readonly property bool inTrash: files.path === operations.trash
    property bool grid: true
    property int sortRole: FileModel.NameRole
    property bool ascending: true
    readonly property Item view: grid ? icons : table

    // Selection: a set of paths, so that it survives sorting and changes on disk
    property var selected: ({})
    readonly property var selection: Object.keys(selected)
    property int anchorRow: -1
    property string comingUp: ""   // select (and rename) this path as soon as it shows up
    property bool renameComing: false

    property var tabs: [{ path: files.path, back: [], forward: [] }]
    property int tab: 0

    function nameOf(path) { return path === "/" ? "GlassOS" : path === operations.trash ? qsTr("Trash") : path === operations.home ? qsTr("Home") : path.split("/").pop() }

    // Going places
    function go(path) {
        if (path === files.path) return
        const now = tabs[tab]
        showTab(tab, { path: path, back: [...now.back, now.path], forward: [] })
    }
    function back() { const t = tabs[tab]; if (t.back.length) showTab(tab, { path: t.back[t.back.length - 1], back: t.back.slice(0, -1), forward: [...t.forward, t.path] }) }
    function forward() { const t = tabs[tab]; if (t.forward.length) showTab(tab, { path: t.forward[t.forward.length - 1], back: [...t.back, t.path], forward: t.forward.slice(0, -1) }) }
    function up() { const from = files.path; if (from === "/") return; go(operations.parentOf(from)); comingUp = from }
    function showTab(index, state) {
        rename.close()
        clear()
        comingUp = ""
        tabs = tabs.map((t, i) => i === index ? state : t)
        tab = index
        files.path = state.path
        searchField.clear()
        view.forceActiveFocus()
    }
    function newTab(path) { tabs = [...tabs, { path: path, back: [], forward: [] }]; showTab(tabs.length - 1, tabs[tabs.length - 1]) }
    function closeTab(index) {
        if (tabs.length === 1) return root.close()
        const next = index < tab || tab === tabs.length - 1 ? tab - 1 : tab
        tabs = tabs.filter((t, i) => i !== index)
        showTab(next, tabs[next])
    }

    // Selecting
    function clear() { selected = {}; anchorRow = -1 }
    function select(row, modifiers = Qt.NoModifier) {
        const path = files.pathAt(row)
        if (!path) return
        if (modifiers & Qt.ShiftModifier && anchorRow >= 0) {
            const next = {}
            for (let i = Math.min(anchorRow, row); i <= Math.max(anchorRow, row); ++i) next[files.pathAt(i)] = true
            selected = next
        } else if (modifiers & Qt.ControlModifier) {
            const next = Object.assign({}, selected)
            if (next[path]) delete next[path]; else next[path] = true
            selected = next
            anchorRow = row
        } else {
            selected = { [path]: true }
            anchorRow = row
        }
        view.currentIndex = row
        view.positionViewAtIndex(row, ListView.Contain)
    }
    function selectAll() { const all = {}; for (let i = 0; i < files.count; ++i) all[files.pathAt(i)] = true; selected = all }

    // Doing things
    function open(path) {
        const row = files.indexOf(path)
        if (root.inTrash) showProperties(path)
        else if (files.isDirectoryAt(row)) go(path)
        else operations.openFile(path)
    }
    function openSelection() { if (selection.length === 1) open(selection[0]); else for (const path of selection) if (!files.isDirectoryAt(files.indexOf(path))) operations.openFile(path) }
    function newFolder() { const path = operations.newFolder(files.path); if (path) { comingUp = path; renameComing = true; files.refresh() } }
    function trash() {
        if (!selection.length) return
        if (inTrash) return deleteDialog.ask(selection)
        toast.pending = selection.length === 1 ? qsTr("“%1” moved to Trash").arg(nameOf(selection[0])) : qsTr("%1 items moved to Trash").arg(selection.length)
        operations.moveToTrash(selection)
    }
    function showProperties(path) { propertiesDialog.rows = operations.properties(path); propertiesDialog.open() }
    function showPreview() {
        if (selection.length !== 1) return
        previewDialog.path = selection[0]
        previewDialog.content = operations.preview(selection[0])
        previewDialog.open()
    }
    function sortBy(role) {
        ascending = sortRole === role ? !ascending : role === FileModel.NameRole || role === FileModel.TypeRole
        sortRole = role
        files.sortBy(role, ascending)
    }
    function startRename(path = selection[0]) {
        if (inTrash || !path) return
        const row = files.indexOf(path)
        view.positionViewAtIndex(row, ListView.Contain)
        const item = view.itemAtIndex(row)
        if (item) rename.begin(path, item.nameItem, files.isDirectoryAt(row))
    }

    Connections {
        target: files
        function onLoaded() {
            // what disappeared is no longer selected
            const left = root.selection.filter(path => files.indexOf(path) >= 0)
            if (left.length !== root.selection.length) { const next = {}; for (const path of left) next[path] = true; root.selected = next }
            const row = root.comingUp ? files.indexOf(root.comingUp) : -1
            if (row < 0) return
            const path = root.comingUp
            root.comingUp = ""
            root.select(row)
            if (root.renameComing) Qt.callLater(root.startRename, path)
            root.renameComing = false
        }
    }
    Connections {
        target: operations
        function onFinished(error) {
            files.refresh()
            if (error) errorDialog.show(error)
            else if (toast.pending) toast.show(toast.pending)
            toast.pending = ""
        }
        function onFailed(error) { errorDialog.show(error) }
        function onConflict(source, target) { conflictDialog.name = root.nameOf(target); conflictDialog.open() }
    }

    Shortcut { sequence: "Ctrl+T"; onActivated: root.newTab(files.path) }
    Shortcut { sequence: "Ctrl+W"; onActivated: root.closeTab(root.tab) }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: root.showTab((root.tab + 1) % root.tabs.length, root.tabs[(root.tab + 1) % root.tabs.length]) }
    Shortcut { sequence: "Alt+Left"; onActivated: root.back() }
    Shortcut { sequence: "Alt+Right"; onActivated: root.forward() }
    Shortcut { sequence: "Alt+Up"; onActivated: root.up() }
    Shortcut { sequence: "Ctrl+H"; onActivated: files.showHidden = !files.showHidden }
    Shortcut { sequence: "Ctrl+Shift+N"; enabled: !root.inTrash; onActivated: root.newFolder() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "F5"; onActivated: files.refresh() }

    component Tool: ToolButton {
        property string symbol
        property string hint
        display: AbstractButton.IconOnly
        icon.source: "../icons/" + symbol + ".svg"
        focusPolicy: Qt.TabFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 600
    }
    // A picture for an item: the folder, the thumbnail, or a sheet with a sign
    component Glyph: Item {
        id: glyph
        property string kind
        property string path
        property bool link
        readonly property var looks: ({ image: ["image", "#1F9E8F"], audio: ["music", "#E0457B"], video: ["videos", "#8A5CF0"], sheet: ["sheet", "#2E9E5B"],
                                        document: ["documents", "#2F7CF6"], archive: ["archive", "#B7791F"], code: ["code", "#0E9AA7"], text: ["text", "#5B6472"], file: ["file", "#5B6472"] })
        Image {
            anchors.centerIn: parent
            width: Math.min(parent.width, parent.height * 1.2); height: width / 1.2
            visible: thumbnail.status !== Image.Ready
            source: glyph.kind ? "../icons/" + (glyph.kind === "folder" ? "big-folder" : "big-file") + ".svg" : ""
            sourceSize: Qt.size(width, height)
            Symbol {
                visible: glyph.kind !== "folder" && parent.width > 30
                x: (parent.width - width) / 2; y: parent.height * 0.4
                size: parent.height * 0.36
                source: "../icons/" + (glyph.looks[glyph.kind] ?? glyph.looks.file)[0] + ".svg"
                color: (glyph.looks[glyph.kind] ?? glyph.looks.file)[1]
            }
        }
        Image {
            id: thumbnail
            anchors.fill: parent
            source: glyph.kind === "image" ? operations.url(glyph.path) : ""
            sourceSize: Qt.size(256, 256)
            asynchronous: true
            autoTransform: true
            fillMode: Image.PreserveAspectFit
        }
        Rectangle {
            visible: glyph.link
            anchors { left: parent.left; bottom: parent.bottom }
            width: 18; height: 18; radius: 9
            color: Theme.surface
            Symbol { anchors.centerIn: parent; size: 12; source: "../icons/forward.svg" }
        }
    }

    header: Rectangle {
        implicitHeight: 48 + (root.tabs.length > 1 ? 38 : 0)
        color: Theme.window
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        RowLayout {
            id: bar
            anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 12; rightMargin: 12 }
            height: 48
            spacing: 2
            Tool { symbol: "back"; hint: qsTr("Back"); enabled: root.tabs[root.tab].back.length > 0; onClicked: root.back() }
            Tool { symbol: "forward"; hint: qsTr("Forward"); enabled: root.tabs[root.tab].forward.length > 0; onClicked: root.forward() }
            Tool { symbol: "up"; hint: qsTr("Up to the folder above"); enabled: files.path !== "/" && !root.inTrash; onClicked: root.up() }
            ListView { // the path, each folder is a button; a long one shows its end
                id: crumbs
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.preferredHeight: 32
                orientation: ListView.Horizontal
                clip: true
                interactive: contentWidth > width
                model: {
                    if (root.inTrash) return [{ name: qsTr("Trash"), path: files.path }]
                    const home = operations.home, inside = files.path === home || files.path.startsWith(home + "/")
                    const list = [inside ? { name: qsTr("Home"), path: home } : { name: "GlassOS", path: "/" }]
                    let path = inside ? home : ""
                    for (const part of files.path.slice(path.length).split("/").filter(p => p)) { path += "/" + part; list.push({ name: part, path: path }) }
                    return list
                }
                onCountChanged: Qt.callLater(positionViewAtEnd)
                delegate: Row {
                    required property var modelData
                    required property int index
                    Symbol { visible: index > 0; anchors.verticalCenter: parent.verticalCenter; size: 14; source: "../icons/forward.svg"; color: Theme.textSecondary }
                    ToolButton { text: modelData.name; focusPolicy: Qt.TabFocus; font.weight: index === crumbs.count - 1 ? Font.DemiBold : Font.Normal; onClicked: root.go(modelData.path) }
                }
            }
            TextField {
                id: searchField
                Layout.preferredWidth: Math.min(220, root.width * 0.24)
                Layout.rightMargin: 6
                placeholderText: qsTr("Search this folder")
                leftPadding: 32
                Accessible.name: placeholderText
                onTextChanged: files.search = text
                Keys.onEscapePressed: { clear(); root.view.forceActiveFocus() }
                Keys.onDownPressed: { root.view.forceActiveFocus(); root.select(0) }
                onAccepted: { root.view.forceActiveFocus(); root.select(0) }
                Symbol { x: 10; anchors.verticalCenter: parent.verticalCenter; size: 16; source: "../icons/search.svg"; color: Theme.textSecondary }
            }
            Tool { symbol: root.grid ? "list" : "grid"; hint: root.grid ? qsTr("Show as a list") : qsTr("Show as icons"); onClicked: { rename.close(); root.grid = !root.grid; root.view.forceActiveFocus() } }
            Tool { symbol: "new-folder"; hint: qsTr("New folder"); enabled: !root.inTrash; onClicked: root.newFolder() }
            Tool {
                symbol: "more"; hint: qsTr("More")
                onClicked: moreMenu.popup(this, width - moreMenu.width, height + 4)
                Menu {
                    id: moreMenu
                    MenuItem { text: qsTr("New tab"); onTriggered: root.newTab(files.path) }
                    MenuItem { text: qsTr("Show hidden files"); checkable: true; checked: files.showHidden; onTriggered: files.showHidden = !files.showHidden }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Sort by name"); checkable: true; checked: root.sortRole === FileModel.NameRole; onTriggered: root.sortBy(FileModel.NameRole) }
                    MenuItem { text: qsTr("Sort by date"); checkable: true; checked: root.sortRole === FileModel.ModifiedRole; onTriggered: root.sortBy(FileModel.ModifiedRole) }
                    MenuItem { text: qsTr("Sort by size"); checkable: true; checked: root.sortRole === FileModel.SizeRole; onTriggered: root.sortBy(FileModel.SizeRole) }
                    MenuItem { text: qsTr("Sort by kind"); checkable: true; checked: root.sortRole === FileModel.TypeRole; onTriggered: root.sortBy(FileModel.TypeRole) }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Properties"); onTriggered: root.showProperties(root.selection.length === 1 ? root.selection[0] : files.path) }
                }
            }
        }
        Row {
            visible: root.tabs.length > 1
            anchors { left: parent.left; right: parent.right; top: bar.bottom; leftMargin: 12; rightMargin: 12 }
            spacing: 4
            Repeater {
                model: root.tabs.length
                delegate: ToolButton {
                    id: tabButton
                    required property int index
                    width: Math.min(200, (root.width - 24) / root.tabs.length - 4)
                    text: root.nameOf(root.tabs[index]?.path ?? "")
                    checked: index === root.tab
                    focusPolicy: Qt.TabFocus
                    rightPadding: 30
                    onClicked: root.showTab(index, root.tabs[index])
                    ToolButton {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter; rightMargin: 4 }
                        implicitWidth: 22; implicitHeight: 22; horizontalPadding: 0
                        text: "×"
                        focusPolicy: Qt.NoFocus
                        Accessible.name: qsTr("Close tab")
                        onClicked: root.closeTab(tabButton.index)
                    }
                }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 200
            color: Theme.hover
            ListView {
                id: sidebar
                anchors { fill: parent; margins: 10 }
                clip: true
                interactive: contentHeight > height
                spacing: 2
                model: [...operations.places(), ...files.drives.map(drive => ({ name: drive.name, icon: "drive", path: drive.path, drive: true }))]
                delegate: Column {
                    id: place
                    required property var modelData
                    required property int index
                    readonly property bool first: !!modelData.drive && !sidebar.model[index - 1]?.drive
                    width: sidebar.width
                    Label { visible: place.first; text: qsTr("Locations"); color: Theme.textSecondary; font { pixelSize: 11; weight: Font.DemiBold } leftPadding: 10; topPadding: 14; bottomPadding: 6 }
                    ToolButton {
                        width: parent.width
                        focusPolicy: Qt.TabFocus
                        checked: files.path === place.modelData.path
                        text: place.modelData.name
                        onClicked: root.go(place.modelData.path)
                        contentItem: Row {
                            spacing: 10
                            Symbol { anchors.verticalCenter: parent.verticalCenter; size: 18; source: "../icons/" + place.modelData.icon + ".svg"; color: Theme.accent }
                            Label { anchors.verticalCenter: parent.verticalCenter; width: parent.width - 28; text: place.modelData.name; elide: Text.ElideRight }
                        }
                        background: Rectangle {
                            radius: Theme.radiusS
                            color: placeDrop.containsDrag ? Theme.accent : parent.down || parent.checked ? Theme.pressed : parent.hovered ? Theme.hover : "transparent"
                            border { width: parent.visualFocus ? 2 : 0; color: Theme.accent }
                        }
                        DropArea { id: placeDrop; anchors.fill: parent; onDropped: drop => content.take(drop, place.modelData.path) }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            RowLayout {
                visible: root.inTrash && files.count > 0
                Layout.margins: 10
                Layout.leftMargin: 18
                Label { Layout.fillWidth: true; text: qsTr("Items stay here until you empty the Trash."); color: Theme.textSecondary; elide: Text.ElideRight }
                Button { text: qsTr("Put back"); enabled: root.selection.length > 0; onClicked: operations.restore(root.selection) }
                Button { text: qsTr("Empty Trash…"); onClicked: deleteDialog.ask([]) }
            }
            Row { // column titles
                id: titles
                visible: !root.grid
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                leftPadding: 46
                readonly property real nameWidth: width - leftPadding - 16 - 100 - sizeWidth - typeWidth - 10
                readonly property real sizeWidth: 90
                readonly property real typeWidth: width > 620 ? 170 : 0
                component Title: ToolButton {
                    property int role
                    visible: width > 0
                    implicitHeight: 28
                    horizontalPadding: 4
                    focusPolicy: Qt.TabFocus
                    contentItem: Label { text: parent.text + (root.sortRole === parent.role ? root.ascending ? "  ↑" : "  ↓" : ""); color: Theme.textSecondary; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                    onClicked: root.sortBy(role)
                }
                Title { text: qsTr("Name"); role: FileModel.NameRole; width: titles.nameWidth }
                Title { text: qsTr("Size"); role: FileModel.SizeRole; width: titles.sizeWidth }
                Title { text: qsTr("Kind"); role: FileModel.TypeRole; width: titles.typeWidth }
                Title { text: qsTr("Changed"); role: FileModel.ModifiedRole; width: 126 }
            }

            Item {
                id: content
                Layout.fillWidth: true
                Layout.fillHeight: true

                function take(drop, folder) {
                    const paths = operations.localPaths(drop.urls)
                    if (folder === operations.trash) operations.moveToTrash(paths)
                    else if (paths.length) operations.transfer(paths, folder, drop.proposedAction === Qt.MoveAction)
                    drop.accept()
                }
                function key(event) {
                    const columns = root.grid ? icons.columns : 1, page = Math.max(1, Math.floor(root.view.height / (root.grid ? icons.cellHeight : 32))) * columns
                    const step = { [Qt.Key_Left]: root.grid ? -1 : 0, [Qt.Key_Right]: root.grid ? 1 : 0, [Qt.Key_Up]: -columns, [Qt.Key_Down]: columns,
                                   [Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page, [Qt.Key_Home]: -files.count, [Qt.Key_End]: files.count }[event.key]
                    const control = event.modifiers & Qt.ControlModifier
                    event.accepted = true
                    if (event.modifiers & (Qt.AltModifier | Qt.MetaModifier)) event.accepted = false
                    else if (step !== undefined) {
                        const from = root.view.currentIndex
                        const to = root.selection.length ? from + step : Math.max(0, from)
                        if (files.count && (to >= 0 && to < files.count || Math.abs(step) > columns)) root.select(Math.max(0, Math.min(files.count - 1, to)), event.modifiers & Qt.ShiftModifier)
                    }
                    else if (event.matches(StandardKey.SelectAll)) root.selectAll()
                    else if (event.matches(StandardKey.Copy)) { if (root.selection.length) operations.setClipboard(root.selection, false) }
                    else if (event.matches(StandardKey.Cut)) { if (root.selection.length && !root.inTrash) operations.setClipboard(root.selection, true) }
                    else if (event.matches(StandardKey.Paste)) { if (!root.inTrash) operations.paste(files.path) }
                    else if (event.key === Qt.Key_Delete) event.modifiers & Qt.ShiftModifier && root.selection.length ? deleteDialog.ask(root.selection) : root.trash()
                    else if (event.key === Qt.Key_F2) root.startRename()
                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) root.openSelection()
                    else if (event.key === Qt.Key_Backspace) root.up()
                    else if (event.key === Qt.Key_Escape) root.clear()
                    else if (event.key === Qt.Key_Space && !typed.text) root.showPreview()
                    else if (!control && event.text >= " ") typed.add(event.text)
                    else event.accepted = false
                }
                Timer { // type the first letters of a name
                    id: typed
                    property string text
                    interval: 900
                    onTriggered: text = ""
                    function add(letter) {
                        const again = text === letter
                        if (!again) text += letter
                        const row = files.findName(text, root.view.currentIndex - (text.length > 1 ? 1 : 0))
                        if (row >= 0) root.select(row)
                        restart()
                    }
                }

                GridView {
                    id: icons
                    visible: root.grid
                    anchors { fill: parent; leftMargin: 10; topMargin: 8 }
                    readonly property int columns: Math.max(1, Math.floor(width / 124))
                    cellWidth: Math.floor((width - 10) / columns)
                    cellHeight: 124
                    clip: true
                    focus: visible
                    keyNavigationEnabled: false
                    highlight: null
                    model: root.grid ? files : null
                    ScrollBar.vertical: ScrollBar { z: 3 }
                    Keys.onPressed: event => content.key(event)
                    delegate: Item {
                        id: cell
                        required property string name
                        required property string path
                        required property string kind
                        required property bool link
                        required property int index
                        readonly property bool chosen: !!root.selected[path]
                        property alias nameItem: cellName
                        width: icons.cellWidth
                        height: icons.cellHeight
                        Accessible.role: Accessible.ListItem
                        Accessible.name: name
                        Accessible.selected: chosen
                        Rectangle {
                            anchors { fill: parent; margins: 3 }
                            radius: Theme.radiusM
                            color: cell.chosen ? Theme.pressed : pad.over === cell.index ? Theme.hover : "transparent"
                            border { width: pad.dropRow === cell.index ? 2 : 0; color: Theme.accent }
                        }
                        Glyph { x: 14; y: 12; width: parent.width - 28; height: 66; kind: cell.kind; path: cell.path; link: cell.link }
                        Rectangle { anchors { fill: cellName; margins: -2; leftMargin: (cellName.width - cellName.contentWidth) / 2 - 6; rightMargin: anchors.leftMargin } radius: 6; color: cell.chosen ? Theme.accent : "transparent" }
                        Label {
                            id: cellName
                            x: 8; y: 84; width: parent.width - 16
                            text: cell.name
                            color: cell.chosen ? "white" : Theme.text
                            horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 12
                            maximumLineCount: 2
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            elide: Text.ElideRight
                        }
                    }
                }
                ListView {
                    id: table
                    visible: !root.grid
                    anchors { fill: parent; leftMargin: 10 }
                    clip: true
                    keyNavigationEnabled: false
                    highlight: null
                    model: root.grid ? null : files
                    ScrollBar.vertical: ScrollBar { z: 3 }
                    Keys.onPressed: event => content.key(event)
                    delegate: Item {
                        id: row
                        required property string name
                        required property string path
                        required property string kind
                        required property string type
                        required property string size
                        required property string modified
                        required property bool link
                        required property int index
                        readonly property bool chosen: !!root.selected[path]
                        property alias nameItem: rowName
                        width: table.width - 10
                        height: 32
                        Accessible.role: Accessible.ListItem
                        Accessible.name: name
                        Accessible.selected: chosen
                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusS
                            color: row.chosen ? Theme.accent : pad.over === row.index ? Theme.hover : row.index % 2 ? "transparent" : Qt.alpha(Theme.hover, 0.03)
                            border { width: pad.dropRow === row.index ? 2 : 0; color: Theme.accent }
                        }
                        component Cell: Label { anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; elide: Text.ElideRight; color: row.chosen ? "#CCFFFFFF" : Theme.textSecondary }
                        Glyph { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 22; height: 20; kind: row.kind; path: row.path }
                        Cell { id: rowName; x: 36; width: titles.nameWidth; text: row.name; elide: Text.ElideMiddle; color: row.chosen ? "white" : Theme.text }
                        Cell { id: rowSize; x: rowName.x + rowName.width; width: titles.sizeWidth; text: row.size }
                        Cell { id: rowType; visible: width > 0; x: rowSize.x + rowSize.width; width: titles.typeWidth; text: row.type }
                        Cell { x: rowType.x + rowType.width; width: 126; text: row.modified }
                    }
                }

                // One area handles the mouse for both views: click, double click, rubber band, dragging
                MouseArea {
                    id: pad
                    anchors { fill: parent; leftMargin: 10; rightMargin: 10; topMargin: root.grid ? 8 : 0 }
                    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.BackButton | Qt.ForwardButton
                    hoverEnabled: true
                    preventStealing: true
                    readonly property int over: containsMouse && !band.visible ? at(mouseX, mouseY) : -1
                    property int dropRow: -1
                    property int pressedRow: -1
                    property point start
                    property real startY // in the contents, which can scroll away
                    property var before: ({})
                    function at(x, y) { return root.view.indexAt(x + root.view.contentX, y + root.view.contentY) }

                    onPressed: mouse => {
                        rename.finish()
                        root.view.forceActiveFocus()
                        if (mouse.button === Qt.BackButton) return root.back()
                        if (mouse.button === Qt.ForwardButton) return root.forward()
                        start = Qt.point(mouse.x, mouse.y)
                        startY = mouse.y + root.view.contentY
                        pressedRow = at(mouse.x, mouse.y)
                        const chosen = !!root.selected[files.pathAt(pressedRow)]
                        if (pressedRow < 0) { if (!(mouse.modifiers & Qt.ControlModifier)) root.clear(); before = root.selected }
                        else if (!chosen || mouse.modifiers) root.select(pressedRow, mouse.modifiers)
                        if (mouse.button === Qt.RightButton) (pressedRow < 0 ? folderMenu : itemMenu).popup()
                        else if (pressedRow >= 0) root.view.itemAtIndex(pressedRow)?.grabToImage(result => { carrier.Drag.imageSource = result.url })
                    }
                    onPositionChanged: mouse => {
                        if (!(pressedButtons & Qt.LeftButton) || Math.abs(mouse.x - start.x) + Math.abs(mouse.y - start.y) < 8 && !band.visible) return
                        if (pressedRow >= 0) {
                            carrier.Drag.mimeData = { "text/uri-list": root.selection.map(path => operations.url(path).toString()).join("\r\n") }
                            carrier.Drag.active = true
                            return
                        }
                        band.visible = true
                        const top = startY - root.view.contentY, y = Math.max(0, Math.min(height, mouse.y)), x = Math.max(0, Math.min(width, mouse.x))
                        band.x = Math.min(start.x, x); band.width = Math.abs(x - start.x)
                        band.y = Math.min(top, y); band.height = Math.abs(y - top)
                        const next = Object.assign({}, before)
                        const cw = root.grid ? icons.cellWidth : width, ch = root.grid ? icons.cellHeight : 32, columns = root.grid ? icons.columns : 1
                        const firstRow = Math.floor((band.y + root.view.contentY) / ch), lastRow = Math.floor((band.y + band.height + root.view.contentY) / ch)
                        const left = Math.floor(band.x / cw), right = Math.min(columns - 1, Math.floor((band.x + band.width) / cw))
                        for (let r = Math.max(0, firstRow); r <= lastRow; ++r)
                            for (let c = left; c <= right; ++c) { const path = files.pathAt(r * columns + c); if (path) next[path] = true }
                        root.selected = next
                    }
                    onReleased: mouse => {
                        if (pressedRow >= 0 && mouse.button === Qt.LeftButton && !mouse.modifiers && root.selection.length > 1) root.select(pressedRow)
                        band.visible = false
                    }
                    onCanceled: band.visible = false
                    onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton && pressedRow >= 0) root.open(files.pathAt(pressedRow)) }

                    Timer { // dragging the rubber band past the edge scrolls
                        running: band.visible && (pad.mouseY < 12 || pad.mouseY > pad.height - 12)
                        interval: 16; repeat: true
                        onTriggered: {
                            const view = root.view, most = Math.max(0, view.contentHeight - view.height)
                            view.contentY = Math.max(0, Math.min(most, view.contentY + (pad.mouseY < 12 ? -10 : 10)))
                            pad.positionChanged({ x: pad.mouseX, y: pad.mouseY })
                        }
                    }
                    Rectangle { id: band; visible: false; radius: 4; color: "#332F7CF6"; border { width: 1; color: Theme.accent } }
                    Item {
                        id: carrier
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                        Drag.proposedAction: Qt.MoveAction
                        Drag.onDragFinished: { Drag.active = false; pad.pressedRow = -1 }
                    }
                    DropArea {
                        anchors.fill: parent
                        onPositionChanged: drag => { const r = pad.at(drag.x, drag.y); pad.dropRow = r >= 0 && files.isDirectoryAt(r) && !root.selected[files.pathAt(r)] ? r : -1 }
                        onExited: pad.dropRow = -1
                        onDropped: drop => {
                            content.take(drop, pad.dropRow >= 0 ? files.pathAt(pad.dropRow) : files.path)
                            pad.dropRow = -1
                        }
                    }
                }
                TextField {
                    id: rename
                    property string path
                    visible: false
                    font.pixelSize: 12
                    Accessible.name: qsTr("New name")
                    function begin(target, over, directory) {
                        path = target
                        text = root.nameOf(target)
                        const at = over.mapToItem(content, 0, 0)
                        x = at.x - 4; y = at.y - 6; width = Math.max(110, over.width + 8)
                        horizontalAlignment = root.grid ? Text.AlignHCenter : Text.AlignLeft
                        visible = true
                        forceActiveFocus()
                        const dot = text.lastIndexOf(".")
                        select(0, directory || dot < 1 ? length : dot)
                    }
                    function close() { if (visible) { visible = false; root.view.forceActiveFocus() } }
                    function finish() {
                        if (!visible) return
                        const result = operations.rename(path, text)
                        if (result && result !== path) { root.comingUp = result; files.refresh() }
                        close()
                    }
                    onAccepted: finish()
                    onActiveFocusChanged: if (!activeFocus) finish()
                    Keys.onEscapePressed: close()
                }
                Column {
                    anchors.centerIn: parent
                    visible: !files.count
                    spacing: 6
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: files.problem || (files.search ? qsTr("Nothing found") : root.inTrash ? qsTr("Trash is empty") : qsTr("This folder is empty")); font { pixelSize: 18; weight: Font.DemiBold } }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; visible: !files.problem && !files.search && !root.inTrash; text: qsTr("Drag files here to add them."); color: Theme.textSecondary }
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                leftPadding: 18
                verticalAlignment: Text.AlignVCenter
                color: Theme.textSecondary
                font { pixelSize: 12; features: { "tnum": 1 } }
                text: (files.count === 1 ? qsTr("1 item") : qsTr("%1 items").arg(files.count)) + (root.selection.length ? qsTr(", %1 selected").arg(root.selection.length) : "")
            }
        }
    }

    Menu {
        id: itemMenu
        MenuItem { text: qsTr("Open"); visible: !root.inTrash; onTriggered: root.openSelection() }
        MenuItem { text: qsTr("Open in a new tab"); visible: !root.inTrash && root.selection.length === 1 && files.isDirectoryAt(files.indexOf(root.selection[0])); onTriggered: root.newTab(root.selection[0]) }
        MenuItem { text: qsTr("Quick look"); enabled: root.selection.length === 1; onTriggered: root.showPreview() }
        MenuSeparator {}
        MenuItem { text: qsTr("Put back"); visible: root.inTrash; onTriggered: operations.restore(root.selection) }
        MenuItem { text: qsTr("Cut"); visible: !root.inTrash; onTriggered: operations.setClipboard(root.selection, true) }
        MenuItem { text: qsTr("Copy"); onTriggered: operations.setClipboard(root.selection, false) }
        MenuItem { text: qsTr("Rename"); visible: !root.inTrash; enabled: root.selection.length === 1; onTriggered: root.startRename() }
        MenuSeparator {}
        MenuItem { text: root.inTrash ? qsTr("Delete for good…") : qsTr("Move to Trash"); onTriggered: root.trash() }
        MenuSeparator {}
        MenuItem { text: qsTr("Properties"); enabled: root.selection.length === 1; onTriggered: root.showProperties(root.selection[0]) }
    }
    Menu {
        id: folderMenu
        onAboutToShow: pasteItem.enabled = !root.inTrash && operations.canPaste()
        MenuItem { text: qsTr("New folder"); enabled: !root.inTrash; onTriggered: root.newFolder() }
        MenuItem { id: pasteItem; text: qsTr("Paste"); onTriggered: operations.paste(files.path) }
        MenuItem { text: qsTr("Select all"); enabled: files.count > 0; onTriggered: root.selectAll() }
        MenuSeparator {}
        MenuItem { text: qsTr("Show hidden files"); checkable: true; checked: files.showHidden; onTriggered: files.showHidden = !files.showHidden }
        MenuItem { text: qsTr("Properties"); onTriggered: root.showProperties(files.path) }
    }

    component Message: Label { width: 360; wrapMode: Text.Wrap }
    Dialog {
        id: errorDialog
        function show(text) { errorText.text = text; open() }
        title: qsTr("That did not work")
        modal: true
        standardButtons: Dialog.Ok
        contentItem: Message { id: errorText }
    }
    Dialog {
        id: deleteDialog
        property var paths: []
        function ask(list) { paths = list; open() }
        title: paths.length ? qsTr("Delete for good?") : qsTr("Empty the Trash?")
        modal: true
        contentItem: Message {
            text: (deleteDialog.paths.length === 1 ? qsTr("“%1” will be deleted.").arg(root.nameOf(deleteDialog.paths[0]))
                 : deleteDialog.paths.length ? qsTr("%1 items will be deleted.").arg(deleteDialog.paths.length)
                 : qsTr("Everything in the Trash will be deleted.")) + " " + qsTr("You cannot undo this.")
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Delete"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: paths.length ? operations.remove(paths) : operations.emptyTrash()
    }
    Dialog {
        id: conflictDialog
        property string name
        function reply(choice) { operations.answer(choice, sameForAll.checked); close() }
        title: qsTr("“%1” already exists here").arg(name)
        modal: true
        closePolicy: Popup.NoAutoClose
        contentItem: Column {
            spacing: 14
            Message { text: qsTr("Replace it with the new one, or keep both?") }
            CheckBox { id: sameForAll; text: qsTr("Do the same for all others") }
        }
        onAboutToShow: sameForAll.checked = false
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            Button { Layout.bottomMargin: 20; text: qsTr("Cancel"); onClicked: { operations.cancel(); conflictDialog.close() } }
            Button { Layout.bottomMargin: 20; text: qsTr("Skip"); onClicked: conflictDialog.reply(2) }
            Button { Layout.bottomMargin: 20; text: qsTr("Replace"); onClicked: conflictDialog.reply(0) }
            Button { Layout.bottomMargin: 20; Layout.rightMargin: 24; text: qsTr("Keep both"); highlighted: true; onClicked: conflictDialog.reply(1) }
        }
    }
    Dialog {
        id: propertiesDialog
        property var rows: []
        title: qsTr("Properties")
        modal: true
        standardButtons: Dialog.Close
        contentItem: GridLayout {
            columns: 2; columnSpacing: 16; rowSpacing: 10
            Repeater {
                model: [].concat(...propertiesDialog.rows)
                delegate: Label {
                    required property string modelData
                    required property int index
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: index % 2 ? 280 : -1
                    text: modelData
                    color: index % 2 ? Theme.text : Theme.textSecondary
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }
            }
        }
    }
    Dialog {
        id: previewDialog
        property string path
        property var content: ({})
        title: root.nameOf(path)
        modal: true
        width: Math.min(760, root.width - 80)
        height: Math.min(560, root.height - 60)
        onClosed: content = {}
        contentItem: Item {
            focus: true
            Keys.onSpacePressed: previewDialog.close()
            Image { anchors.fill: parent; source: previewDialog.content.image ?? ""; sourceSize: Qt.size(1600, 1600); fillMode: Image.PreserveAspectFit; asynchronous: true; autoTransform: true }
            Flickable {
                anchors.fill: parent
                clip: true
                contentHeight: sheet.height
                ScrollBar.vertical: ScrollBar {}
                Label { id: sheet; width: parent.width - 14; text: previewDialog.content.text ?? ""; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere; font { family: "JetBrains Mono"; pixelSize: 12 } }
            }
            Label { anchors.centerIn: parent; text: previewDialog.content.message ?? ""; color: Theme.textSecondary }
        }
    }
    Dialog {
        id: progressDialog
        title: qsTr("Working…")
        modal: true
        closePolicy: Popup.NoAutoClose
        contentItem: ColumnLayout {
            spacing: 12
            Label { Layout.preferredWidth: 340; text: operations.current || qsTr("Getting ready"); elide: Text.ElideMiddle }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 6; radius: 3
                color: Theme.hover
                Rectangle { width: Math.max(height, parent.width * operations.progress / 100); height: parent.height; radius: 3; color: Theme.accent }
            }
        }
        footer: DialogButtonBox { Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole } }
        onRejected: operations.cancel()
    }
    Timer { // quick operations show no progress window
        running: operations.busy && !conflictDialog.visible
        interval: 500
        onTriggered: progressDialog.open()
    }
    Connections { target: operations; function onBusyChanged() { if (!operations.busy) { progressDialog.close(); conflictDialog.close() } } }
    Toast { id: toast; property string pending }
    Component.onCompleted: view.forceActiveFocus()
}
