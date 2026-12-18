import QtQuick
import QtQuick.Controls
import GlassStyle

// A small palette for text colour and highlight
Popup {
    id: root
    property var colors: []
    property string noneText: ""
    signal picked(color value)
    signal cleared()

    y: parent.height + 4
    padding: 12
    background: PopupSurface {}
    contentItem: Column {
        spacing: 10
        Grid {
            columns: 5
            spacing: 8
            Repeater {
                model: root.colors
                delegate: AbstractButton {
                    id: swatch
                    required property string modelData
                    width: 26; height: 26
                    Accessible.name: modelData
                    background: Rectangle {
                        radius: 8
                        color: swatch.modelData
                        border { width: swatch.visualFocus || swatch.hovered ? 2 : 1; color: swatch.visualFocus || swatch.hovered ? Theme.accent : Theme.separator }
                    }
                    onClicked: { root.picked(modelData); root.close() }
                }
            }
        }
        Button { visible: root.noneText; width: parent.width; text: root.noneText; onClicked: { root.cleared(); root.close() } }
    }
}
