import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import Qt.labs.folderlistmodel

// Open and save inside the window: used like FileDialog, with `saving` and `several` in place of fileMode.
// FileChooser { saving: true; suggestion: "Letter"; nameFilters: ["Word document (*.docx)"]; onAccepted: save(selectedFile) }
Dialog {
    id: chooser
    property bool saving: false
    property bool several: false
    property var nameFilters: []
    property string suggestion: ""
    property url folder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
    property url selectedFile
    property var selectedFiles: []

    property var marked: []             // names
    property int mark: 0                // where Shift starts
    readonly property var patterns: (nameFilters[filter.currentIndex] ?? "").match(/\*[^\s)]*/g) ?? ["*"]
    readonly property string suffix: patterns[0].startsWith("*.") ? patterns[0].slice(1) : ""

    function urlOf(name) { return folder.toString().replace(/\/+$/, "") + "/" + encodeURIComponent(name) }
    function browse(where) { folder = where; marked = []; mark = 0; list.currentIndex = -1; list.positionViewAtBeginning() }
    function activate(index) {
        if (entries.get(index, "fileIsDir")) return browse(entries.get(index, "fileUrl"))
        choose(index, 0)
        finish()
    }
    function choose(index, modifiers) {
        const name = entries.get(index, "fileName")
        list.currentIndex = index
        if (entries.get(index, "fileIsDir")) { marked = [name]; return }
        if (several && modifiers & Qt.ControlModifier) marked = marked.includes(name) ? marked.filter(n => n !== name) : marked.concat([name])
        else if (several && modifiers & Qt.ShiftModifier) {
            const names = []
            for (let i = Math.min(mark, index); i <= Math.max(mark, index); ++i) if (!entries.get(i, "fileIsDir")) names.push(entries.get(i, "fileName"))
            marked = names
        } else { marked = [name]; mark = index }
        if (saving) nameField.text = name
    }
    function finish() {
        if (!saving) {
            if (marked.length === 1 && everything.holds(marked[0]) && list.currentIndex >= 0 && entries.get(list.currentIndex, "fileIsDir")) return browse(urlOf(marked[0]))
            if (!marked.length) return
            selectedFiles = marked.map(urlOf)
            selectedFile = selectedFiles[0]
            return accept()
        }
        let name = nameField.text.trim()
        if (!name || name === "." || name === ".." || name.includes("/")) return
        if (suffix && !patterns.some(p => name.toLowerCase().endsWith(p.slice(1).toLowerCase()))) name += suffix
        selectedFile = urlOf(name)
        if (everything.holds(name)) { replace.name = name; return replace.open() }
        accept()
    }

    title: saving ? qsTr("Save as") : qsTr("Open")
    modal: true
    width: Math.min(740, (parent?.width ?? 800) - 48)
    height: Math.min(520, (parent?.height ?? 560) - 48)
    onAboutToShow: {
        browse(folder)
        nameField.text = suggestion
        Qt.callLater(() => { if (saving) { nameField.forceActiveFocus(); nameField.selectAll() } else list.forceActiveFocus() })
    }

    FolderListModel {
        id: entries
        folder: chooser.folder
        showDirsFirst: true
        caseSensitive: false
        sortCaseSensitive: false
        nameFilters: chooser.patterns
    }
    FolderListModel { // also what the filter hides, so that nothing is replaced without a question
        id: everything
        folder: chooser.folder
        showHidden: true
        function holds(name) {
            for (let i = 0; i < count; ++i) if (get(i, "fileName") === name) return true
            return false
        }
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            visible: chooser.saving
            spacing: 12
            Label { text: qsTr("Name"); color: Theme.textSecondary }
            TextField {
                id: nameField
                Layout.fillWidth: true
                Accessible.name: qsTr("Name")
                maximumLength: 200
                onAccepted: chooser.finish()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14
            Column {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 150
                spacing: 2
                Repeater {
                    model: [["home", qsTr("Home"), StandardPaths.HomeLocation], ["desktop", qsTr("Desktop"), StandardPaths.DesktopLocation], ["documents", qsTr("Documents"), StandardPaths.DocumentsLocation],
                        ["downloads", qsTr("Downloads"), StandardPaths.DownloadLocation], ["pictures", qsTr("Pictures"), StandardPaths.PicturesLocation], ["drive", qsTr("GlassOS"), -1]]
                    delegate: AbstractButton {
                        id: place
                        required property var modelData
                        readonly property url where: modelData[2] < 0 ? "file:///" : StandardPaths.writableLocation(modelData[2])
                        readonly property bool here: where.toString() === chooser.folder.toString()
                        width: 150; height: 34
                        text: modelData[1]
                        onClicked: chooser.browse(where)
                        background: Rectangle { radius: Theme.radiusS; color: place.here ? Theme.pressed : place.hovered || place.visualFocus ? Theme.hover : "transparent" }
                        contentItem: Row {
                            leftPadding: 10
                            spacing: 10
                            Symbol { anchors.verticalCenter: parent.verticalCenter; source: "icons/" + place.modelData[0] + ".svg"; size: 18; color: Theme.accent }
                            Label { anchors.verticalCenter: parent.verticalCenter; text: place.text }
                        }
                    }
                }
            }
            ColumnLayout {
                spacing: 8
                RowLayout {
                    spacing: 4
                    ToolButton {
                        display: AbstractButton.IconOnly
                        icon.source: Qt.resolvedUrl("icons/up.svg")
                        Accessible.name: qsTr("Up")
                        enabled: entries.parentFolder.toString() !== ""
                        onClicked: chooser.browse(entries.parentFolder)
                    }
                    Label { Layout.fillWidth: true; elide: Text.ElideLeft; font.weight: Font.DemiBold; text: decodeURIComponent(chooser.folder.toString().replace(/^file:\/\//, "").replace(/\/+$/, "").split("/").pop()) || "GlassOS" }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusS
                    color: Theme.window
                    border { width: 1; color: Theme.separator }
                    ListView {
                        id: list
                        anchors { fill: parent; margins: 6 }
                        clip: true
                        model: entries
                        currentIndex: -1
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        Keys.onPressed: event => {
                            event.accepted = true
                            if (event.key === Qt.Key_Down || event.key === Qt.Key_Up) {
                                const next = Math.max(0, Math.min(count - 1, currentIndex + (event.key === Qt.Key_Down ? 1 : -1)))
                                if (count) { chooser.choose(next, event.modifiers & Qt.ShiftModifier); positionViewAtIndex(next, ListView.Contain) }
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { if (currentIndex >= 0) chooser.activate(currentIndex) }
                            else if (event.key === Qt.Key_Backspace && chooser.folder.toString() !== "file:///") chooser.browse(entries.parentFolder)
                            else event.accepted = false
                        }
                        delegate: Rectangle {
                            id: row
                            required property int index
                            required property string fileName
                            required property bool fileIsDir
                            required property date fileModified
                            readonly property bool chosen: chooser.marked.includes(fileName)
                            readonly property string kind: /\.(png|jpe?g|webp|gif|svg)$/i.test(fileName) ? "image" : /\.(xlsx|csv|tsv)$/i.test(fileName) ? "sheet" : /\.(docx|pdf)$/i.test(fileName) ? "documents"
                                : /\.(zip|gz|xz|zst|deb)$/i.test(fileName) ? "archive" : /\.(cpp|h|py|js|json|html|css|sh|qml)$/i.test(fileName) ? "code" : /\.(txt|md|log)$/i.test(fileName) ? "text" : "file"
                            width: list.width - 8
                            height: 32
                            radius: 8
                            color: chosen ? Theme.accent : area.containsMouse ? Theme.hover : "transparent"
                            Image { visible: row.fileIsDir; anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter } source: "icons/big-folder.svg"; sourceSize: Qt.size(40, 40); width: 20; height: 20 }
                            Symbol { visible: !row.fileIsDir; anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter } source: "icons/" + row.kind + ".svg"; size: 18; color: row.chosen ? "#FFFFFF" : Theme.textSecondary }
                            Label { anchors { left: parent.left; leftMargin: 38; right: when.left; rightMargin: 10; verticalCenter: parent.verticalCenter } text: row.fileName; elide: Text.ElideMiddle; color: row.chosen ? "#FFFFFF" : Theme.text }
                            Label { id: when; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: row.fileModified.toLocaleDateString(Qt.locale(), "d MMM yyyy"); font.pixelSize: 12; color: row.chosen ? "#FFFFFF" : Theme.textSecondary }
                            MouseArea {
                                id: area
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: mouse => { if (!chooser.saving) list.forceActiveFocus(); chooser.choose(row.index, mouse.modifiers) }
                                onDoubleClicked: chooser.activate(row.index)
                            }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: fileName
                        }
                    }
                    Label { anchors.centerIn: parent; visible: entries.status === FolderListModel.Ready && !entries.count; color: Theme.textSecondary; text: chooser.saving ? qsTr("Nothing here yet") : qsTr("Nothing to open in this folder") }
                }
            }
        }
    }
    footer: Item {
        implicitHeight: 64
        RowLayout {
            anchors { fill: parent; leftMargin: 24; rightMargin: 24; bottomMargin: 16 }
            spacing: 8
            ComboBox {
                id: filter
                visible: count > 1
                Layout.preferredWidth: 230
                model: chooser.nameFilters.map(f => f.replace(/\s*\([^)]*\)$/, ""))
                Accessible.name: qsTr("Kind of file")
                onActivated: if (chooser.saving && chooser.suffix) nameField.text = nameField.text.replace(/\.[A-Za-z0-9]{1,5}$/, "") + chooser.suffix
            }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Cancel"); onClicked: chooser.reject() }
            Button { text: chooser.saving ? qsTr("Save") : qsTr("Open"); highlighted: true; enabled: chooser.saving ? nameField.text.trim().length > 0 : chooser.marked.length > 0; onClicked: chooser.finish() }
        }
    }

    Dialog {
        id: replace
        property string name
        title: qsTr("Replace “%1”?").arg(name)
        modal: true
        width: 400
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("A file with this name is already here. Replacing it cannot be undone.") }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Replace"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: chooser.accept()
    }
}
