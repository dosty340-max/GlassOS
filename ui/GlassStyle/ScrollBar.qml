import QtQuick
import QtQuick.Templates as T

T.ScrollBar {
    id: control
    implicitWidth: 12
    implicitHeight: 12
    padding: 3
    minimumSize: 0.06
    visible: policy !== T.ScrollBar.AlwaysOff && size < 1
    contentItem: Rectangle {
        implicitWidth: 6; implicitHeight: 6
        radius: 3
        color: control.pressed ? Theme.textSecondary : Theme.dark ? "#59FFFFFF" : "#4D000000"
        opacity: control.active || control.policy === T.ScrollBar.AlwaysOn ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    }
}
