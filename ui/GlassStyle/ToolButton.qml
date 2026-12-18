import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T

T.ToolButton {
    id: control
    implicitWidth: Math.max(32, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: 32
    horizontalPadding: text && display !== T.AbstractButton.IconOnly ? 10 : 6
    spacing: 6
    font.weight: Font.Medium
    opacity: enabled ? 1 : 0.4
    icon { width: 20; height: 20; color: checked ? Theme.accent : Theme.text }

    contentItem: IconLabel {
        spacing: control.spacing
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.checked ? Theme.accent : Theme.text
    }
    background: Rectangle {
        radius: Theme.radiusS
        color: control.down ? Theme.pressed : control.hovered || control.checked ? Theme.hover : "transparent"
        border { width: control.visualFocus ? 2 : 0; color: Theme.accent }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
}
