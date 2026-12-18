import QtQuick
import QtQuick.Templates as T

T.DialogButtonBox {
    id: control
    implicitWidth: contentItem.contentWidth + leftPadding + rightPadding
    implicitHeight: 32 + topPadding + bottomPadding
    spacing: 8
    leftPadding: 24; rightPadding: 24; topPadding: 4; bottomPadding: 20
    alignment: Qt.AlignRight
    delegate: Button {
        width: implicitWidth
        highlighted: T.DialogButtonBox.buttonRole === T.DialogButtonBox.AcceptRole
                     || T.DialogButtonBox.buttonRole === T.DialogButtonBox.YesRole
    }
    contentItem: ListView {
        implicitWidth: contentWidth
        model: control.contentModel
        spacing: control.spacing
        orientation: ListView.Horizontal
        interactive: false
    }
}
