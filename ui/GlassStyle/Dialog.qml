import QtQuick
import QtQuick.Templates as T

T.Dialog {
    id: control
    implicitWidth: Math.max(320, implicitContentWidth + 2 * padding, implicitFooterWidth)
    implicitHeight: implicitContentHeight + 2 * padding + implicitHeaderHeight + implicitFooterHeight
    anchors.centerIn: T.Overlay.overlay
    padding: 24
    topPadding: title ? 12 : 24

    header: Label {
        visible: control.title && parent?.parent === T.Overlay.overlay
        text: control.title
        font { pixelSize: 15; weight: Font.DemiBold }
        leftPadding: 24; rightPadding: 24; topPadding: 20
        elide: Text.ElideRight
    }
    footer: DialogButtonBox { visible: count > 0 }
    background: PopupSurface {}
    T.Overlay.modal: Rectangle { color: Theme.dark ? "#80000000" : "#4D000000" }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }
}
