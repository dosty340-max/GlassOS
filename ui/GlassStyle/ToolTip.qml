import QtQuick
import QtQuick.Templates as T

T.ToolTip {
    id: control
    x: parent ? (parent.width - implicitWidth) / 2 : 0
    y: parent ? parent.height + 6 : 0
    implicitWidth: implicitContentWidth + 20
    implicitHeight: implicitContentHeight + 11
    margins: 6
    horizontalPadding: 10
    delay: 500
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent | T.Popup.CloseOnReleaseOutsideParent
    contentItem: Label { text: control.text; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
    background: PopupSurface { radius: 9 }
}
