import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T

T.Button {
    id: control
    implicitWidth: Math.max(72, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: 32
    horizontalPadding: 16
    spacing: 8
    font.weight: Font.Medium
    opacity: enabled ? 1 : 0.4
    icon { width: 18; height: 18; color: highlighted ? "#FFFFFF" : Theme.text }

    contentItem: IconLabel {
        spacing: control.spacing
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.highlighted ? "#FFFFFF" : Theme.text
    }
    background: Rectangle {
        radius: Theme.radiusS
        color: control.highlighted ? Theme.accent : control.flat ? "transparent" : Theme.surface
        border { width: control.visualFocus ? 2 : control.flat || control.highlighted ? 0 : 1
                 color: control.visualFocus ? (control.highlighted ? Theme.text : Theme.accent) : Theme.separator }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: control.down || control.checked ? Theme.pressed : control.hovered ? Theme.hover : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
    }
}
