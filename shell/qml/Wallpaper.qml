import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell

Window {
    id: root
    visible: true
    color: "#1B2A49"
    LayerShell.Window.layer: LayerShell.Window.LayerBackground
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                             | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.scope: "wallpaper"

    // Only seen when no wallpaper.jpg was built into the ISO
    Rectangle {
        anchors.fill: parent
        visible: image.status !== Image.Ready
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#20315C" }
            GradientStop { position: 0.55; color: "#5A7FB8" }
            GradientStop { position: 1.0; color: "#E7B79A" }
        }
    }
    Image {
        id: image
        anchors.fill: parent
        source: "file:///usr/share/glassos/wallpaper.jpg"
        fillMode: Image.PreserveAspectCrop
        // Decode once at the exact physical size, so every screen pixel is one image pixel
        sourceSize: Qt.size(Math.round(root.width * Screen.devicePixelRatio), Math.round(root.height * Screen.devicePixelRatio))
        asynchronous: true
    }
}
