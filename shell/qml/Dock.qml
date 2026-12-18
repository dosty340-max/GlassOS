import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell

Window {
    id: root
    readonly property int iconSize: 54
    readonly property int pad: 10
    readonly property int gap: 8
    readonly property int panelHeight: iconSize + 2 * pad + 4

    visible: true
    color: "transparent"
    height: 170 // room for magnified icons, labels and the shadow
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: panelHeight + 14
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    LayerShell.Window.scope: "dock"

    // Watches the whole window; the input area set by the panel limits it to the dock
    HoverHandler { id: hover; target: null }

    GlassPanel {
        id: panel
        width: icons.width + 2 * root.pad
        height: root.panelHeight
        x: Math.round((root.width - width) / 2)
        y: root.height - height - 10
        // magnified icons stick out of the panel and must stay clickable
        inputArea: hover.hovered ? Qt.rect(x, y - root.iconSize * 0.6, width, height + root.iconSize * 0.6 + 10)
                                 : Qt.rect(x, y, width, height + 10)
    }

    Row {
        id: icons
        anchors { horizontalCenter: panel.horizontalCenter; bottom: panel.bottom; bottomMargin: root.pad + 4 }
        spacing: root.gap
        // Distances use the resting layout, so growing icons never chase the cursor
        readonly property real restWidth: repeater.count * (root.iconSize + root.gap) - root.gap
        readonly property real cursor: hover.point.position.x - (root.width - restWidth) / 2

        Repeater {
            id: repeater
            model: ["start", ...Apps.dock]
            delegate: Item {
                id: item
                required property string modelData
                required property int index
                readonly property var open: Apps.windows[modelData]
                readonly property real distance: icons.cursor - (index * (root.iconSize + root.gap) + root.iconSize / 2)
                property real zoom: hover.hovered ? 1 + 0.5 * Math.exp(-Math.pow(distance / 72, 2)) : 1
                Behavior on zoom { SmoothedAnimation { duration: Theme.fast; velocity: -1 } }

                width: root.iconSize * zoom
                height: root.iconSize
                anchors.bottom: parent?.bottom

                AppIcon {
                    id: icon
                    appId: item.modelData
                    width: parent.width
                    height: width
                    anchors.bottom: parent.bottom
                    scale: tap.pressed ? 0.92 : 1
                    Behavior on scale { SpringAnimation { spring: Theme.spring; damping: Theme.damping } }
                }
                Rectangle {
                    visible: !!item.open
                    width: item.open?.active ? 14 : 5
                    height: 4
                    radius: 2
                    color: item.open?.active ? Theme.accent : Theme.textSecondary
                    anchors { horizontalCenter: parent.horizontalCenter; top: parent.bottom; topMargin: 4 }
                    Behavior on width { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                }
                Rectangle {
                    visible: itemHover.hovered
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: icon.top; bottomMargin: 8 }
                    width: label.implicitWidth + 20
                    height: 26
                    radius: 9
                    color: Theme.dark ? "#F0202329" : "#F0F3F5F9"
                    border { width: 1; color: Theme.dark ? "#33FFFFFF" : "#22000000" }
                    Text { id: label; anchors.centerIn: parent; text: icon.info.name; color: Theme.text; font { pixelSize: 12; weight: Font.Medium } }
                }
                HoverHandler { id: itemHover }
                TapHandler { id: tap; onTapped: Apps.activate(item.modelData) }
            }
        }
    }
}
