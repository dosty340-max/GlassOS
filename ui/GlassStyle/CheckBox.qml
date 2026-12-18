import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T

T.CheckBox {
    id: control
    implicitWidth: 18 + (text ? contentItem.implicitWidth : 0)
    implicitHeight: 28
    opacity: enabled ? 1 : 0.4
    indicator: Rectangle {
        y: (control.height - height) / 2
        width: 18; height: 18; radius: 6
        color: control.checkState !== Qt.Unchecked ? Theme.accent : Theme.surface
        border { width: control.visualFocus ? 2 : control.checked ? 0 : 1; color: control.visualFocus ? Theme.text : Theme.textSecondary }
        Shape {
            anchors.fill: parent
            visible: control.checkState === Qt.Checked
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "#FFFFFF"; strokeWidth: 2; fillColor: "transparent"
                capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                startX: 4.5; startY: 9.5
                PathLine { x: 7.5; y: 12.5 }
                PathLine { x: 13.5; y: 6 }
            }
        }
        Rectangle { anchors.centerIn: parent; visible: control.checkState === Qt.PartiallyChecked; width: 9; height: 2; color: "#FFFFFF" }
    }
    contentItem: Label { text: control.text; leftPadding: 26; verticalAlignment: Text.AlignVCenter }
}
