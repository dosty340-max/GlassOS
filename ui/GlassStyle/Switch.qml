import QtQuick
import QtQuick.Templates as T

T.Switch {
    id: control
    implicitWidth: indicator.width + (text ? contentItem.implicitWidth : 0)
    implicitHeight: 32
    opacity: enabled ? 1 : 0.4
    indicator: Rectangle {
        y: (control.height - height) / 2
        width: 42; height: 24; radius: 12
        color: control.checked ? Theme.accent : Theme.pressed
        border { width: control.visualFocus ? 2 : 0; color: Theme.text }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Rectangle {
            x: control.checked ? parent.width - width - 3 : 3
            y: 3; width: 18; height: 18; radius: 9
            color: "#FFFFFF"
            Behavior on x { SpringAnimation { spring: Theme.spring; damping: Theme.damping } }
        }
    }
    contentItem: Label { text: control.text; leftPadding: 52; verticalAlignment: Text.AlignVCenter }
}
