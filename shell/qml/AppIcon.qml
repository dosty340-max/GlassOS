import QtQuick

// App icon, or a glass tile with the app's initial when it ships no icon.
Item {
    id: root
    property string appId
    readonly property var info: Apps.info(appId)

    Image {
        anchors.fill: parent
        visible: root.info.hasIcon
        source: root.info.hasIcon ? "image://icon/" + root.info.icon : ""
        sourceSize: Qt.size(256, 256)
        mipmap: true
        asynchronous: true
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: parent.width * 0.06
        visible: !root.info.hasIcon
        radius: width * 0.24
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.35) }
            GradientStop { position: 1; color: Theme.accent }
        }
        border { width: 1; color: "#66FFFFFF" }
        Text {
            anchors.centerIn: parent
            text: root.info.name.charAt(0).toUpperCase()
            color: "white"
            font { pixelSize: parent.height * 0.5; weight: Font.DemiBold }
        }
    }
}
