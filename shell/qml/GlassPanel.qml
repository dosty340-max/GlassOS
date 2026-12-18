import QtQuick
import QtQuick.Window

// The glass material. Must sit in a transparent window, one panel per window.
Item {
    id: root
    property real radius: Theme.radiusL
    property color tint: Theme.glass
    property color rim: Theme.rim
    property real shadow: Theme.shadow
    property real margin: 28
    property rect inputArea: Qt.rect(x, y, width, height) // what reacts to the mouse

    function sync() { Compositor.apply(Window.window, Qt.rect(x, y, width, height), radius, inputArea) }
    onXChanged: sync()
    onYChanged: sync()
    onWidthChanged: sync()
    onHeightChanged: sync()
    onInputAreaChanged: sync()
    Window.onWindowChanged: sync()
    Component.onCompleted: sync()

    ShaderEffect {
        anchors.fill: parent
        anchors.margins: -root.margin
        property real margin: root.margin
        property real radius: root.radius
        property real shadow: root.shadow
        property vector2d size: Qt.vector2d(width, height)
        property color tint: root.tint
        property color rim: root.rim
        fragmentShader: "qrc:/shaders/glass.frag.qsb"
    }
}
