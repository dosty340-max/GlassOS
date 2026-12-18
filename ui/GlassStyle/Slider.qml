import QtQuick
import QtQuick.Templates as T

T.Slider {
    id: control
    implicitWidth: horizontal ? 160 : 24
    implicitHeight: horizontal ? 24 : 160
    padding: 2
    handle: Rectangle {
        x: control.leftPadding + (control.horizontal ? control.visualPosition * (control.availableWidth - width) : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : control.visualPosition * (control.availableHeight - height))
        width: 18; height: 18; radius: 9
        color: "#FFFFFF"
        border { width: control.visualFocus ? 2 : 1; color: control.visualFocus ? Theme.accent : "#33000000" }
        scale: control.pressed ? 1.12 : 1
        Behavior on scale { SpringAnimation { spring: Theme.spring; damping: Theme.damping } }
    }
    background: Rectangle {
        x: control.horizontal ? control.leftPadding : (control.width - width) / 2
        y: control.horizontal ? (control.height - height) / 2 : control.topPadding
        width: control.horizontal ? control.availableWidth : 4
        height: control.horizontal ? 4 : control.availableHeight
        radius: 2
        color: Theme.pressed
        Rectangle {
            y: control.horizontal ? 0 : control.visualPosition * parent.height
            width: control.horizontal ? control.position * parent.width : 4
            height: control.horizontal ? 4 : control.position * parent.height
            radius: 2
            color: Theme.accent
        }
    }
}
