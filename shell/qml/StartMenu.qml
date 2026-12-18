import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell

// Opens with the Super key or the Start tile: type to find an app, Enter to open it.
Window {
    id: root
    color: "transparent"
    visible: false
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive
    LayerShell.Window.scope: "start"

    property var all: []
    readonly property var found: {
        const words = search.text.trim().toLowerCase().split(/\s+/).filter(w => w)
        if (!words.length) return all
        const hits = all.filter(a => words.every(w => a.search.includes(w)))
        // names that start with what was typed come first, the rest keeps its order
        const rank = a => a.name.toLowerCase().startsWith(words[0]) ? 0 : 1
        return hits.map((a, i) => [rank(a), i, a]).sort((a, b) => a[0] - b[0] || a[1] - b[1]).map(e => e[2])
    }

    function toggle() {
        if (visible) return close()
        all = Apps.all()
        search.clear()
        grid.currentIndex = 0
        grid.positionViewAtBeginning()
        power.open = false
        visible = true
        search.forceActiveFocus()
        appear.restart()
    }
    function close() { visible = false }
    function launch(index) {
        if (index < 0 || index >= found.length) return
        const id = found[index].id
        close()
        Apps.activate(id)
    }
    onActiveChanged: if (!active && visible) close()

    Connections { target: Apps; function onStartToggled() { root.toggle() } }
    MouseArea { anchors.fill: parent; onClicked: root.close() }

    GlassPanel {
        id: panel
        width: Math.min(root.width - 48, 680)
        height: Math.min(root.height - 180, 600)
        x: Math.round((root.width - width) / 2)
        y: root.height - height - 104
        inputArea: Qt.rect(0, 0, root.width, root.height) // a click outside closes the menu
        MouseArea { anchors.fill: parent }

        Item {
            id: content
            anchors { fill: parent; margins: 24 }
            NumberAnimation { id: appear; target: content; property: "opacity"; from: 0; to: 1; duration: Theme.fast; easing.type: Easing.OutCubic }

            Rectangle {
                id: field
                width: parent.width
                height: 44
                radius: 14
                color: Theme.dark ? "#1AFFFFFF" : "#8CFFFFFF"
                border { width: 1; color: Theme.dark ? "#29FFFFFF" : "#1F000000" }
                Image {
                    id: lens
                    anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                    width: 18; height: 18
                    sourceSize: Qt.size(36, 36)
                    source: "file:///usr/share/glassos/search-" + (Theme.dark ? "dark" : "light") + ".svg"
                }
                TextInput {
                    id: search
                    anchors { left: lens.right; leftMargin: 10; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    color: Theme.text
                    selectionColor: Theme.accent
                    selectByMouse: true
                    clip: true
                    font.pixelSize: 15
                    Accessible.name: qsTr("Search apps")
                    onTextChanged: grid.currentIndex = 0
                    Keys.onPressed: event => {
                        const step = { [Qt.Key_Down]: grid.columns, [Qt.Key_Up]: -grid.columns, [Qt.Key_Tab]: 1, [Qt.Key_Backtab]: -1,
                                       [Qt.Key_Right]: cursorPosition === length ? 1 : 0, [Qt.Key_Left]: length ? 0 : -1 }[event.key]
                        if (event.key === Qt.Key_Escape) { if (length) clear(); else root.close() }
                        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) root.launch(grid.currentIndex)
                        else if (step) grid.currentIndex = Math.max(0, Math.min(grid.count - 1, grid.currentIndex + step))
                        else return
                        event.accepted = true
                    }
                    Text { visible: !search.length; text: qsTr("Search apps"); color: Theme.textSecondary; font: search.font }
                }
            }

            Text {
                anchors.centerIn: grid
                visible: !root.found.length
                text: qsTr("No app matches “%1”").arg(search.text.trim())
                color: Theme.textSecondary
                font.pixelSize: 15
            }
            GridView {
                id: grid
                readonly property int columns: Math.floor(width / cellWidth)
                anchors { top: field.bottom; topMargin: 20; left: parent.left; right: parent.right; bottom: footer.top; bottomMargin: 12 }
                cellWidth: Math.floor(width / Math.floor(width / 104))
                cellHeight: 112
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.found
                delegate: Item {
                    id: cell
                    required property var modelData
                    required property int index
                    width: grid.cellWidth
                    height: grid.cellHeight
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.name
                    Rectangle {
                        anchors { fill: parent; margins: 3 }
                        radius: Theme.radiusM
                        color: Theme.dark ? "#1FFFFFFF" : "#66FFFFFF"
                        opacity: cell.GridView.isCurrentItem || over.hovered ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                    }
                    AppIcon {
                        id: icon
                        appId: cell.modelData.id
                        width: 56; height: 56
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 14 }
                        scale: press.pressed ? 0.92 : 1
                        Behavior on scale { SpringAnimation { spring: Theme.spring; damping: Theme.damping } }
                    }
                    Text {
                        anchors { top: icon.bottom; topMargin: 8; left: parent.left; right: parent.right; margins: 8 }
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: cell.modelData.name
                        color: Theme.text
                        font { pixelSize: 12; weight: Font.Medium }
                    }
                    HoverHandler { id: over }
                    TapHandler { id: press; onTapped: root.launch(cell.index) }
                }
            }

            Item {
                id: footer
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 36
                Rectangle { width: parent.width; height: 1; y: -6; color: Theme.dark ? "#1FFFFFFF" : "#1A000000" }
                component FooterButton: Rectangle {
                    id: button
                    property string text
                    signal clicked
                    width: caption.implicitWidth + 28
                    height: 32
                    radius: Theme.radiusS
                    color: tap.pressed ? (Theme.dark ? "#33FFFFFF" : "#29000000") : over.hovered ? (Theme.dark ? "#1FFFFFFF" : "#14000000") : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    Text { id: caption; anchors.centerIn: parent; text: button.text; color: Theme.text; font { pixelSize: 13; weight: Font.Medium } }
                    HoverHandler { id: over }
                    TapHandler { id: tap; onTapped: button.clicked() }
                }
                Row {
                    id: power
                    property bool open: false // two steps, so one stray click never ends the session
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter; verticalCenterOffset: 4 }
                    spacing: 4
                    FooterButton { visible: power.open; text: qsTr("Restart"); onClicked: Apps.power("reboot") }
                    FooterButton { visible: power.open; text: qsTr("Shut down"); onClicked: Apps.power("poweroff") }
                    FooterButton { text: power.open ? qsTr("Cancel") : qsTr("Power"); onClicked: power.open = !power.open }
                }
            }
        }
    }
}
