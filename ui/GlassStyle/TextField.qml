import QtQuick
import QtQuick.Templates as T

T.TextField {
    id: control
    implicitWidth: 200
    implicitHeight: 32
    leftPadding: 12
    rightPadding: 12
    verticalAlignment: TextInput.AlignVCenter
    color: Theme.text
    selectionColor: "#662F7CF6"
    selectedTextColor: Theme.text
    placeholderTextColor: Theme.textSecondary
    opacity: enabled ? 1 : 0.4

    Text {
        anchors { fill: parent; leftMargin: control.leftPadding; rightMargin: control.rightPadding }
        visible: !control.length && !control.preeditText
        text: control.placeholderText
        color: control.placeholderTextColor
        font: control.font
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: control.horizontalAlignment
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: Theme.radiusS
        color: Theme.surface
        border { width: control.activeFocus ? 2 : 1; color: control.activeFocus ? Theme.accent : Theme.separator }
    }
}
