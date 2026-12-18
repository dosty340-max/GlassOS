import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T

T.ComboBox {
    id: control
    implicitWidth: 140
    implicitHeight: 32
    leftPadding: 12
    rightPadding: 30
    opacity: enabled ? 1 : 0.4

    delegate: MenuItem {
        required property var model
        required property int index
        width: ListView.view.width
        text: control.textRole ? model[control.textRole] : model.modelData
        checkable: true
        checked: control.currentIndex === index
        highlighted: control.highlightedIndex === index
    }
    contentItem: T.TextField {
        text: control.editable ? control.editText : control.displayText
        enabled: control.editable
        readOnly: control.down
        inputMethodHints: control.inputMethodHints
        validator: control.validator
        font: control.font
        color: Theme.text
        selectionColor: "#662F7CF6"
        selectedTextColor: Theme.text
        verticalAlignment: Text.AlignVCenter
        selectByMouse: control.selectTextByMouse
        clip: true
    }
    indicator: Shape {
        x: control.width - width - 10
        y: (control.height - height) / 2
        width: 10; height: 12
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.textSecondary; strokeWidth: 1.6; fillColor: "transparent"
            capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            startX: 1; startY: 4
            PathLine { x: 5; y: 8 }
            PathLine { x: 9; y: 4 }
        }
    }
    background: Rectangle {
        radius: Theme.radiusS
        color: control.down ? Theme.pressed : control.hovered ? Theme.hover : Theme.surface
        border { width: control.visualFocus || control.activeFocus && control.editable ? 2 : 1
                 color: control.visualFocus || control.activeFocus && control.editable ? Theme.accent : Theme.separator }
    }
    popup: T.Popup {
        y: control.height + 4
        width: Math.max(control.width, 160)
        height: Math.min(contentItem.implicitHeight + 12, 340)
        padding: 6
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: ScrollBar {}
        }
        background: PopupSurface {}
    }
}
