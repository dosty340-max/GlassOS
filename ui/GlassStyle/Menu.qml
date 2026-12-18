import QtQuick
import QtQuick.Templates as T

T.Menu {
    id: control
    implicitWidth: Math.max(200, contentItem.contentItem ? contentItem.contentItem.childrenRect.width + 2 * padding : 0)
    implicitHeight: Math.min(contentHeight + 2 * padding, (T.Overlay.overlay?.height ?? 900) - 16)
    margins: 8
    padding: 6
    overlap: 4
    delegate: MenuItem {}
    contentItem: ListView {
        implicitHeight: contentHeight
        model: control.contentModel
        interactive: contentHeight > height
        clip: true
        currentIndex: control.currentIndex
        T.ScrollBar.vertical: ScrollBar {}
    }
    background: PopupSurface {}
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: Theme.fast; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }
}
