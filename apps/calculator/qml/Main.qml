import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GlassStyle

ApplicationWindow {
    id: root
    width: 328 + (scientific ? 222 : 0) + (historyOpen ? 232 : 0)
    height: 520
    minimumWidth: width; maximumWidth: width
    minimumHeight: height; maximumHeight: height
    visible: true
    title: qsTr("Calculator")

    property bool scientific: false
    property bool historyOpen: false
    property bool degrees: true
    property bool finished: false   // "=" was pressed: the next digit starts a new calculation
    property string result: "0"
    property string error: ""
    property var history: []

    // Shows the result while typing. An unfinished expression is not an error yet.
    function update() {
        error = ""
        if (!field.length) { result = "0"; return }
        const answer = calculator.calculate(field.text, degrees)
        if (answer.ok) result = answer.text
    }
    function commit() {
        if (!field.length) return
        const answer = calculator.calculate(field.text, degrees)
        if (!answer.ok) { error = answer.error; return }
        error = ""
        result = answer.text
        if (!finished) history = [{ expression: field.text, value: answer.text }, ...history].slice(0, 100)
        finished = true
    }
    function clear() { finished = false; field.clear(); update() }
    function erase() {
        if (finished) return clear()
        if (field.selectedText) field.remove(field.selectionStart, field.selectionEnd)
        else field.remove(field.cursorPosition - 1, field.cursorPosition)
        update()
    }
    // After "=": an operator goes on with the result, anything else starts again
    function prepare(text) {
        if (!finished) return
        finished = false
        field.text = /^[+\-−*×/÷%^]/.test(text) ? result : ""
        field.cursorPosition = field.length
    }
    function put(text) {
        prepare(text)
        if (field.selectedText) field.remove(field.selectionStart, field.selectionEnd)
        field.insert(field.cursorPosition, text)
        update()
    }

    component Key: Button {
        id: key
        property string put: text
        property bool soft: false
        property var run: () => root.put(put)
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        focusPolicy: Qt.NoFocus // typing always goes into the expression
        font { pixelSize: soft && text.length > 1 ? 15 : 21; weight: Font.Medium }
        onClicked: run()
        scale: down ? 0.92 : 1
        Behavior on scale { SpringAnimation { spring: Theme.spring; damping: Theme.damping; epsilon: 0.001 } }
        background: Rectangle {
            radius: Theme.radiusM
            color: key.highlighted ? Theme.accent : key.soft ? Theme.hover : Theme.surface
            border { width: key.highlighted || key.soft ? 0 : 1; color: Theme.separator }
            Rectangle { anchors.fill: parent; radius: parent.radius; color: key.down ? Theme.pressed : key.hovered ? Theme.hover : "transparent" }
        }
    }

    RowLayout {
        anchors { fill: parent; margins: 16 }
        spacing: 16

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 12

            RowLayout {
                spacing: 4
                ToolButton { text: qsTr("Scientific"); checkable: true; focusPolicy: Qt.TabFocus; onToggled: root.scientific = checked }
                ToolButton {
                    visible: root.scientific
                    text: root.degrees ? qsTr("Degrees") : qsTr("Radians")
                    focusPolicy: Qt.TabFocus
                    onClicked: { root.degrees = !root.degrees; root.update() }
                }
                Item { Layout.fillWidth: true }
                ToolButton { text: qsTr("History"); checkable: true; focusPolicy: Qt.TabFocus; onToggled: root.historyOpen = checked }
            }
            TextField {
                id: field
                Layout.fillWidth: true
                focus: true
                leftPadding: 4; rightPadding: 4
                horizontalAlignment: Text.AlignRight
                font.pixelSize: 17
                color: Theme.textSecondary
                maximumLength: 1000
                background: null
                Accessible.name: qsTr("Expression")
                onTextEdited: {
                    const at = cursorPosition
                    text = text.replace(/\*/g, "×").replace(/\//g, "÷").replace(/-/g, "−")
                    cursorPosition = at
                    root.update()
                }
                onAccepted: root.commit()
                Keys.onEscapePressed: root.clear()
                Keys.onPressed: event => {
                    if (event.text === "=") { root.commit(); event.accepted = true }
                    else if (event.matches(StandardKey.Copy) && !selectedText) { calculator.copy(root.result); event.accepted = true }
                    else if (event.matches(StandardKey.Paste)) root.prepare("0")
                    else if (event.text >= " " && event.key !== Qt.Key_Delete) root.prepare(event.text)
                    else if ([Qt.Key_Left, Qt.Key_Right, Qt.Key_Home, Qt.Key_End, Qt.Key_Backspace, Qt.Key_Delete].includes(event.key)) root.finished = false
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                rightPadding: 4
                text: root.error || root.result
                color: root.error ? Theme.danger : Theme.text
                horizontalAlignment: Text.AlignRight
                verticalAlignment: Text.AlignVCenter
                font { pixelSize: root.error ? 16 : 46; weight: root.error ? Font.Medium : Font.DemiBold; features: { "tnum": 1 } }
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 12
                wrapMode: root.error ? Text.Wrap : Text.NoWrap
                Accessible.name: root.error || qsTr("Result %1").arg(root.result)
            }
            RowLayout {
                Layout.fillHeight: true
                spacing: 12
                GridLayout {
                    visible: root.scientific
                    Layout.preferredWidth: 210
                    Layout.fillHeight: true
                    columns: 3; rowSpacing: 8; columnSpacing: 8; uniformCellWidths: true; uniformCellHeights: true
                    Repeater {
                        model: [["sin", "sin("], ["cos", "cos("], ["tan", "tan("], ["sin⁻¹", "asin("], ["cos⁻¹", "acos("], ["tan⁻¹", "atan("],
                                ["ln", "ln("], ["log", "log("], ["|x|", "abs("], ["√", "√("], ["x²", "^2"], ["xʸ", "^"], ["π", "π"], ["e", "e"], ["eˣ", "exp("]]
                        delegate: Key { required property var modelData; text: modelData[0]; put: modelData[1]; soft: true }
                    }
                }
                GridLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: 4; rowSpacing: 8; columnSpacing: 8; uniformCellWidths: true; uniformCellHeights: true
                    Key { text: field.length ? "⌫" : "AC"; soft: true; Accessible.name: qsTr("Delete"); run: root.erase; onPressAndHold: root.clear() }
                    Key { text: "("; soft: true }
                    Key { text: ")"; soft: true }
                    Key { text: "÷"; soft: true; Accessible.name: qsTr("Divide") }
                    Key { text: "7" } Key { text: "8" } Key { text: "9" }
                    Key { text: "×"; soft: true; Accessible.name: qsTr("Multiply") }
                    Key { text: "4" } Key { text: "5" } Key { text: "6" }
                    Key { text: "−"; soft: true; Accessible.name: qsTr("Subtract") }
                    Key { text: "1" } Key { text: "2" } Key { text: "3" }
                    Key { text: "+"; soft: true; Accessible.name: qsTr("Add") }
                    Key { text: "0" }
                    Key { text: Qt.locale().decimalPoint }
                    Key { text: "%"; soft: true }
                    Key { text: "="; highlighted: true; Accessible.name: qsTr("Equals"); run: root.commit }
                }
            }
        }
        ColumnLayout {
            visible: root.historyOpen
            Layout.preferredWidth: 216
            Layout.maximumWidth: 216
            spacing: 8
            RowLayout {
                Label { text: qsTr("History"); font { pixelSize: 15; weight: Font.DemiBold } Layout.fillWidth: true }
                ToolButton { text: qsTr("Clear"); enabled: root.history.length > 0; focusPolicy: Qt.TabFocus; onClicked: root.history = [] }
            }
            ListView {
                id: past
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.history
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    id: entry
                    required property var modelData
                    width: past.width
                    focusPolicy: Qt.TabFocus
                    text: modelData.expression + " = " + modelData.value
                    padding: 8
                    onClicked: root.put(modelData.value)
                    contentItem: Column {
                        Label { width: parent.width; text: entry.modelData.expression; color: Theme.textSecondary; font.pixelSize: 12; elide: Text.ElideLeft; horizontalAlignment: Text.AlignRight }
                        Label { width: parent.width; text: entry.modelData.value; font { pixelSize: 17; weight: Font.DemiBold } elide: Text.ElideRight; horizontalAlignment: Text.AlignRight }
                    }
                    background: Rectangle { radius: Theme.radiusS; color: entry.down ? Theme.pressed : entry.hovered || entry.visualFocus ? Theme.hover : "transparent" }
                }
                Label { anchors.centerIn: parent; visible: !past.count; text: qsTr("Nothing here yet"); color: Theme.textSecondary }
            }
        }
    }
}
