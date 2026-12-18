import QtQuick
import QtQuick.Templates as T

T.SpinBox {
    id: control
    implicitWidth: 116
    implicitHeight: 32
    leftPadding: 34; rightPadding: 34
    validator: IntValidator { bottom: Math.min(control.from, control.to); top: Math.max(control.from, control.to) }
    component Step: Rectangle {
        property bool plus
        property var side
        width: 28; height: 28; y: 2; radius: Theme.radiusS - 2
        color: side.pressed ? Theme.pressed : side.hovered ? Theme.hover : "transparent"
        Rectangle { anchors.centerIn: parent; width: 10; height: 1.75; color: Theme.text }
        Rectangle { visible: parent.plus; anchors.centerIn: parent; width: 1.75; height: 10; color: Theme.text }
    }
    contentItem: TextInput {
        text: control.displayText
        font: control.font
        color: Theme.text
        selectionColor: "#662F7CF6"
        horizontalAlignment: Qt.AlignHCenter
        verticalAlignment: Qt.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
    }
    down.indicator: Step { x: 2; side: control.down }
    up.indicator: Step { x: control.width - width - 2; side: control.up; plus: true }
    background: Rectangle {
        radius: Theme.radiusS
        color: Theme.surface
        border { width: control.activeFocus ? 2 : 1; color: control.activeFocus ? Theme.accent : Theme.separator }
    }
}
