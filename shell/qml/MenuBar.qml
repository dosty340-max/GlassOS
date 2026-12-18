import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell

Window {
    id: root
    visible: true
    color: "transparent"
    height: 32
    // Thin glass: the text colour follows the wallpaper behind it, not only the theme
    readonly property bool lightText: Theme.reduced ? Theme.dark : Compositor.backdropIsDark(0, 0.04)
    readonly property color textColor: lightText ? "#F5F6F8" : "#16181D"
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: 32
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    LayerShell.Window.scope: "menubar"

    GlassPanel {
        anchors { fill: parent; margins: -2 } // push the soft edge off screen
        radius: 0
        margin: 0
        shadow: 0
        rim: "transparent"
        tint: Theme.reduced ? Theme.glass : root.lightText ? "#4D1A1D23" : "#59F4F7FC"
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: root.lightText ? "#1FFFFFFF" : "#1A000000"
    }
    Row {
        anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 14
        Image {
            anchors.verticalCenter: parent.verticalCenter
            width: 17; height: 17
            sourceSize: Qt.size(17 * Screen.devicePixelRatio, 17 * Screen.devicePixelRatio)
            source: root.lightText ? "file:///usr/share/glassos/logo-mono-dark.svg" : "file:///usr/share/glassos/logo-mono-light.svg"
            TapHandler { margin: 10; onTapped: Apps.toggleStart() }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Apps.activeName || "Desktop"
            color: root.textColor
            font { pixelSize: 13; weight: Font.DemiBold }
        }
    }
    Text {
        id: clock
        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
        color: root.textColor
        font { pixelSize: 13; weight: Font.Medium; features: { "tnum": 1 } }
        function tick() {
            const now = new Date()
            text = now.toLocaleString(Qt.locale(), "ddd d MMM   HH:mm")
            timer.interval = 60000 - now.getTime() % 60000 + 20
            timer.restart()
        }
        Component.onCompleted: tick()
        Timer { id: timer; onTriggered: clock.tick() }
    }
}
