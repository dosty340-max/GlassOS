import QtQuick
import QtQuick.Controls.impl
import QtQuick.Shapes
import QtQuick.Templates as T

T.MenuItem {
    id: control
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: visible ? 28 : 0 // a hidden item must not leave a gap
    leftPadding: checkable ? 28 : 10
    rightPadding: subMenu ? 28 : 10
    spacing: 8
    opacity: enabled ? 1 : 0.4
    icon { width: 16; height: 16; color: highlighted ? "#FFFFFF" : Theme.text }

    contentItem: IconLabel {
        spacing: control.spacing
        icon: control.icon
        text: control.text
        font: control.font
        alignment: Qt.AlignLeft
        color: control.highlighted ? "#FFFFFF" : Theme.text
    }
    indicator: Shape {
        visible: control.checkable && control.checked
        x: 9; y: (control.height - height) / 2
        width: 12; height: 12
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: control.highlighted ? "#FFFFFF" : Theme.accent; strokeWidth: 1.9; fillColor: "transparent"
            capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            startX: 1; startY: 6.5
            PathLine { x: 4.5; y: 10 }
            PathLine { x: 11; y: 2.5 }
        }
    }
    arrow: Shape {
        visible: !!control.subMenu
        x: control.width - width - 10; y: (control.height - height) / 2
        width: 8; height: 10
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: control.highlighted ? "#FFFFFF" : Theme.textSecondary; strokeWidth: 1.6; fillColor: "transparent"
            capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            startX: 2; startY: 1
            PathLine { x: 6; y: 5 }
            PathLine { x: 2; y: 9 }
        }
    }
    background: Rectangle { radius: Theme.radiusS; color: control.highlighted ? Theme.accent : "transparent" }
}
