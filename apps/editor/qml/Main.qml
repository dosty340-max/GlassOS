import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import GlassStyle

ApplicationWindow {
    id: root
    width: 980
    height: 680
    minimumWidth: 560
    minimumHeight: 400
    visible: true
    title: page ? (page.file.modified ? "• " : "") + page.file.name : ""

    property int current: 0
    property TextPage page: null
    property bool mayClose: false
    property var afterSave: null

    Settings { id: look; property bool wrap: true; property int size: 14 }

    ListModel { id: tabs }
    function pageAt(index) { return pages.itemAt(index) }
    function show(index) {
        current = Math.max(0, Math.min(tabs.count - 1, index))
        page = pageAt(current)
        page.edit.forceActiveFocus()
    }
    function newTab() { tabs.append({}); show(tabs.count - 1) }
    function openFile(url) {
        for (let i = 0; i < tabs.count; ++i)
            if (pageAt(i).file.url.toString() === url.toString()) return show(i)
        const unused = page && !page.file.url.toString() && !page.file.modified && !page.edit.length
        if (!unused) newTab()
        if (!page.file.load(url)) {
            errorDialog.show(page.file.error)
            if (!unused) remove(current)
        }
        page.edit.cursorPosition = 0
    }
    function remove(index) {
        tabs.remove(index)
        if (!tabs.count) { mayClose = true; return root.close() }
        show(index < current || current >= tabs.count ? current - 1 : current)
    }
    function closeTab(index, then = null) {
        const done = () => { remove(index); if (then) then() }
        if (!pageAt(index).file.modified) return done()
        show(index)
        afterSave = done
        unsaved.open()
    }
    function save(then = null) {
        afterSave = then
        if (page.file.url.toString()) saveTo(page.file.url)
        else saveDialog.open()
    }
    function saveTo(url) {
        const then = afterSave
        afterSave = null
        if (!page.file.save(url)) errorDialog.show(page.file.error)
        else if (then) then()
    }
    function closeAll() {
        for (let i = 0; i < tabs.count; ++i)
            if (pageAt(i).file.modified) return closeTab(i, closeAll)
        mayClose = true
        root.close()
    }
    function setSize(value) { look.size = Math.max(9, Math.min(32, value)) }
    function showFind(replace) {
        findBar.replacing = replace
        findBar.visible = true
        const chosen = page.edit.selectedText
        if (chosen && !chosen.includes(" ")) findField.text = chosen
        findField.forceActiveFocus()
        findField.selectAll()
    }
    function find(backwards, from) {
        const edit = page.edit
        const hit = page.file.find(findField.text, from ?? (backwards ? edit.selectionStart : edit.selectionEnd), backwards, matchCase.checked)
        findBar.missing = findField.length > 0 && hit.x < 0
        if (hit.x < 0) return false
        edit.select(hit.x, hit.y)
        page.reveal(hit.x)
        return true
    }
    function replaceOne() {
        const edit = page.edit, hit = page.file.find(findField.text, edit.selectionStart, false, matchCase.checked)
        if (hit.x === edit.selectionStart && hit.y === edit.selectionEnd) {
            edit.remove(hit.x, hit.y)
            edit.insert(hit.x, replaceField.text)
            edit.cursorPosition = hit.x + replaceField.length
        }
        find(false)
    }

    Component.onCompleted: {
        newTab()
        for (const url of initialFiles) openFile(url)
    }
    onClosing: close => {
        if (mayClose) return
        close.accepted = false
        closeAll()
    }

    Shortcut { sequences: [StandardKey.New, "Ctrl+T"]; onActivated: root.newTab() }
    Shortcut { sequences: [StandardKey.Open]; onActivated: openDialog.open() }
    Shortcut { sequences: [StandardKey.Save]; onActivated: root.save() }
    Shortcut { sequence: "Ctrl+Shift+S"; onActivated: saveDialog.open() }
    Shortcut { sequence: "Ctrl+W"; onActivated: root.closeTab(root.current) }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: root.show((root.current + 1) % tabs.count) }
    Shortcut { sequence: "Ctrl+F"; onActivated: root.showFind(false) }
    Shortcut { sequence: "Ctrl+H"; onActivated: root.showFind(true) }
    Shortcut { sequence: "F3"; onActivated: root.find(false) }
    Shortcut { sequence: "Shift+F3"; onActivated: root.find(true) }
    Shortcut { sequence: "Ctrl+G"; onActivated: goDialog.open() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: root.setSize(look.size + 1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: root.setSize(look.size - 1) }
    Shortcut { sequence: "Ctrl+0"; onActivated: root.setSize(14) }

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
    component Divider: Rectangle { implicitWidth: 1; implicitHeight: 20; Layout.leftMargin: 4; Layout.rightMargin: 4; color: Theme.separator }

    header: Rectangle {
        implicitHeight: 48
        color: Theme.window
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        RowLayout {
            anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
            spacing: 2
            ToolButton {
                text: qsTr("File")
                focusPolicy: Qt.TabFocus
                onClicked: fileMenu.popup(this, 0, height + 4)
                Menu {
                    id: fileMenu
                    MenuItem { text: qsTr("New"); onTriggered: root.newTab() }
                    MenuItem { text: qsTr("Open…"); onTriggered: openDialog.open() }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Save"); onTriggered: root.save() }
                    MenuItem { text: qsTr("Save as…"); onTriggered: saveDialog.open() }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Wrap long lines"); checkable: true; checked: look.wrap; onTriggered: look.wrap = !look.wrap }
                    MenuItem { text: qsTr("Go to line…"); onTriggered: goDialog.open() }
                }
            }
            Divider {}
            ListView {
                id: strip
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                orientation: ListView.Horizontal
                spacing: 4
                clip: true
                interactive: contentWidth > width
                model: tabs
                currentIndex: root.current
                highlightMoveDuration: Theme.normal
                delegate: ToolButton {
                    id: tabButton
                    required property int index
                    Connections { target: pages; function onItemAdded(i, item) { if (i === tabButton.index) tabButton.owner = item } }
                    property TextPage owner: root.pageAt(index)
                    width: Math.min(190, implicitContentWidth + 46)
                    leftPadding: 12; rightPadding: 34
                    text: owner ? owner.file.name : ""
                    checked: index === root.current
                    focusPolicy: Qt.TabFocus
                    onClicked: root.show(index)
                    contentItem: Label { text: tabButton.text; elide: Text.ElideMiddle; verticalAlignment: Text.AlignVCenter; color: tabButton.checked ? Theme.text : Theme.textSecondary; font.weight: tabButton.checked ? Font.DemiBold : Font.Normal }
                    ToolButton {
                        anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
                        implicitWidth: 22; implicitHeight: 22; horizontalPadding: 4
                        focusPolicy: Qt.NoFocus
                        display: AbstractButton.IconOnly
                        icon { source: tabButton.owner?.file.modified && !hovered ? "" : "../icons/close.svg"; width: 14; height: 14; color: Theme.textSecondary }
                        Accessible.name: qsTr("Close “%1”").arg(tabButton.text)
                        onClicked: root.closeTab(tabButton.index)
                        Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: Theme.accent; visible: !!tabButton.owner?.file.modified && !parent.hovered } // unsaved
                    }
                }
            }
            Tool { symbol: "plus"; hint: qsTr("New"); onClicked: root.newTab() }
            Divider {}
            Tool { symbol: "undo"; hint: qsTr("Undo"); enabled: !!root.page?.edit.canUndo; onClicked: root.page.edit.undo() }
            Tool { symbol: "redo"; hint: qsTr("Redo"); enabled: !!root.page?.edit.canRedo; onClicked: root.page.edit.redo() }
            Tool { symbol: "search"; hint: qsTr("Find"); onClicked: findBar.visible ? findBar.close() : root.showFind(false) }
            Button { Layout.leftMargin: 6; text: qsTr("Save"); highlighted: true; focusPolicy: Qt.TabFocus; enabled: !!root.page && (root.page.file.modified || !root.page.file.url.toString()); onClicked: root.save() }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            id: findBar
            property bool replacing: false
            property bool missing: false
            function close() { visible = false; root.page.edit.forceActiveFocus() }
            visible: false
            Layout.fillWidth: true
            implicitHeight: 48
            color: Theme.surface
            RowLayout {
                anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
                spacing: 8
                TextField {
                    id: findField
                    Layout.fillWidth: true
                    Layout.maximumWidth: 260
                    placeholderText: qsTr("Find")
                    Accessible.name: placeholderText
                    color: findBar.missing ? Theme.danger : Theme.text
                    onTextEdited: root.find(false, root.page.edit.selectionStart)
                    onAccepted: root.find(false)
                    Keys.onEscapePressed: findBar.close()
                }
                TextField {
                    id: replaceField
                    visible: findBar.replacing
                    Layout.fillWidth: true
                    Layout.maximumWidth: 220
                    placeholderText: qsTr("Replace with")
                    Accessible.name: placeholderText
                    onAccepted: root.replaceOne()
                    Keys.onEscapePressed: findBar.close()
                }
                Button { visible: findBar.replacing; text: qsTr("Replace"); focusPolicy: Qt.TabFocus; onClicked: root.replaceOne() }
                Button {
                    visible: findBar.replacing; text: qsTr("All"); focusPolicy: Qt.TabFocus
                    onClicked: { const n = root.page.file.replaceAll(findField.text, replaceField.text, matchCase.checked); toast.show(n === 1 ? qsTr("1 replacement") : qsTr("%1 replacements").arg(n)) }
                }
                ToolButton { text: "↑"; focusPolicy: Qt.TabFocus; Accessible.name: qsTr("Previous"); onClicked: root.find(true) }
                ToolButton { text: "↓"; focusPolicy: Qt.TabFocus; Accessible.name: qsTr("Next"); onClicked: root.find(false) }
                ToolButton { id: matchCase; text: "Aa"; checkable: true; focusPolicy: Qt.TabFocus; Accessible.name: qsTr("Match capital letters"); onToggled: root.find(false, root.page.edit.selectionStart) }
                Item { Layout.fillWidth: true }
                ToolButton { visible: !findBar.replacing; text: qsTr("Replace…"); focusPolicy: Qt.TabFocus; onClicked: findBar.replacing = true }
                Tool { symbol: "close"; hint: qsTr("Close"); onClicked: findBar.close() }
            }
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        }
        Rectangle {
            visible: !!root.page?.file.changedOutside
            Layout.fillWidth: true
            implicitHeight: 48
            color: Theme.surface
            RowLayout {
                anchors { fill: parent; leftMargin: 18; rightMargin: 12 }
                spacing: 8
                Label { Layout.fillWidth: true; text: qsTr("Another app changed this file."); elide: Text.ElideRight }
                Button { text: qsTr("Keep my version"); onClicked: root.page.file.keepMine() }
                Button { text: qsTr("Load the new one"); onClicked: if (!root.page.file.load(root.page.file.url)) errorDialog.show(root.page.file.error) }
            }
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Repeater {
                id: pages
                model: tabs
                delegate: TextPage {
                    required property int index
                    anchors.fill: parent
                    visible: index === root.current
                    wrap: look.wrap
                    size: look.size
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 32
            color: Theme.window
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            component Choice: ToolButton { implicitHeight: 26; font { pixelSize: 12; weight: Font.Normal } focusPolicy: Qt.TabFocus }
            RowLayout {
                anchors { fill: parent; leftMargin: 10; rightMargin: 10; topMargin: 1 }
                spacing: 2
                Choice { text: root.page ? qsTr("Line %1, column %2").arg(root.page.edit.line).arg(root.page.edit.column) : ""; onClicked: goDialog.open() }
                Item { Layout.fillWidth: true }
                Label { text: root.page?.file.language ?? ""; color: Theme.textSecondary; font.pixelSize: 12; rightPadding: 8 }
                Choice {
                    text: ({ LF: "Unix", CRLF: "Windows", CR: "Classic" })[root.page?.file.lineEnding] ?? ""
                    Accessible.name: qsTr("Line endings: %1").arg(text)
                    onClicked: endings.popup(this, 0, -endings.height - 4)
                    Menu {
                        id: endings
                        MenuItem { text: qsTr("Unix line endings"); onTriggered: root.page.file.lineEnding = "LF" }
                        MenuItem { text: qsTr("Windows line endings"); onTriggered: root.page.file.lineEnding = "CRLF" }
                    }
                }
                Choice {
                    text: root.page?.file.encoding ?? ""
                    Accessible.name: qsTr("Encoding: %1").arg(text)
                    onClicked: codings.popup(this, 0, -codings.height - 4)
                    Menu {
                        id: codings
                        Instantiator {
                            model: encodings
                            delegate: MenuItem { required property string modelData; text: modelData; onTriggered: root.page.file.encoding = modelData }
                            onObjectAdded: (index, item) => codings.insertItem(index, item)
                        }
                    }
                }
            }
        }
    }

    DropArea { anchors.fill: parent; onDropped: drop => { if (drop.hasUrls) for (const url of drop.urls) root.openFile(url) } }
    Toast { id: toast }

    FileChooser { id: openDialog; title: qsTr("Open"); several: true; onAccepted: { for (const url of selectedFiles) root.openFile(url) } }
    FileChooser { id: saveDialog; title: qsTr("Save as"); saving: true; suggestion: root.page?.file.name ?? ""; onAccepted: root.saveTo(selectedFile); onRejected: root.afterSave = null }

    Dialog {
        id: goDialog
        title: qsTr("Go to line")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: TextField { id: lineField; validator: IntValidator { bottom: 1 } placeholderText: qsTr("Line number"); Accessible.name: placeholderText; onAccepted: goDialog.accept() }
        onOpened: { lineField.text = root.page.edit.line; lineField.selectAll(); lineField.forceActiveFocus() }
        onAccepted: { const at = root.page.file.positionOfLine(parseInt(lineField.text) || 1); root.page.edit.cursorPosition = at; root.page.reveal(at) }
        onClosed: root.page.edit.forceActiveFocus()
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
        id: unsaved
        title: root.page ? qsTr("Save “%1”?").arg(root.page.file.name) : ""
        modal: true
        width: 420
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("If you do not save, your latest changes will be lost.") }
        onRejected: root.afterSave = null
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Don't save"); DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                     onClicked: { unsaved.close(); const action = root.afterSave; root.afterSave = null; action() } }
            Button { text: qsTr("Save"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: root.save(root.afterSave)
    }
}
