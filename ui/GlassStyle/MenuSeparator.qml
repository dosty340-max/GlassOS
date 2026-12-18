import QtQuick
import QtQuick.Templates as T

T.MenuSeparator {
    implicitWidth: 120
    implicitHeight: visible ? 9 : 0
    padding: 4
    contentItem: Rectangle { implicitHeight: 1; color: Theme.separator }
}
