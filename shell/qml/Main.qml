import QtQuick
import QtQml

QtObject {
    property var start: StartMenu {} // on the main screen
    property var desktops: Instantiator {
        model: Qt.application.screens
        delegate: QtObject {
            id: desktop
            required property var modelData
            property var wallpaper: Wallpaper { screen: desktop.modelData }
            property var menuBar: MenuBar { screen: desktop.modelData }
            property var dock: Dock { screen: desktop.modelData }
        }
    }
}
