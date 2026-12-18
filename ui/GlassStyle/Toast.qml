import QtQuick

// A short message at the bottom of a window: toast.show(qsTr("Moved to Trash"))
PopupSurface {
    id: toast
    function show(message) { label.text = message; opacity = 1; hide.restart() }
    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 32 }
    z: 100
    width: Math.min(parent.width - 48, label.implicitWidth + 40)
    height: label.implicitHeight + 22
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    Accessible.role: Accessible.AlertMessage
    Accessible.name: label.text
    Label { id: label; anchors.centerIn: parent; width: Math.min(implicitWidth, toast.parent.width - 88); wrapMode: Text.Wrap }
    Timer { id: hide; interval: 3500; onTriggered: toast.opacity = 0 }
}
