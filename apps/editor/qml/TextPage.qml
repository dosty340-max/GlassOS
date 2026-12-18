import QtQuick
import QtQuick.Controls
import EditorDocument
import GlassStyle

// One tab: the text, the line numbers and the file behind them
Item {
    id: page
    property alias file: file
    property alias edit: edit
    property bool wrap: true
    property int size: 14
    readonly property real gutter: digits.advanceWidth + 34

    function reveal(position) {
        const r = edit.positionToRectangle(position)
        if (r.y < flick.contentY || r.y + r.height > flick.contentY + flick.height)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, r.y - flick.height / 3))
        follow(r)
    }
    function follow(r) {
        const margin = r.height
        if (r.y < flick.contentY) flick.contentY = Math.max(0, r.y - 4)
        else if (r.y + r.height + margin > flick.contentY + flick.height) flick.contentY = r.y + r.height + margin - flick.height
        if (wrap) flick.contentX = 0
        else if (r.x < flick.contentX + 20) flick.contentX = Math.max(0, r.x - 60)
        else if (r.x > flick.contentX + flick.width - 40) flick.contentX = r.x - flick.width + 80
    }

    Document {
        id: file
        target: edit.textDocument
        dark: Theme.dark
    }
    TextMetrics { id: digits; font: edit.font; text: "0".repeat(Math.max(3, String(edit.lineCount).length)) }
    TextMetrics { id: one; font: edit.font; text: " " }

    Item { // line numbers
        id: numbers
        width: page.gutter
        height: parent.height
        clip: true
        property var lines: []
        function update() { lines = file.lines(flick.contentY - 8, flick.contentY + height) }
        Repeater {
            model: numbers.lines
            delegate: Label {
                required property var modelData
                readonly property bool current: modelData.number === edit.line
                x: 0; y: modelData.y + edit.y - flick.contentY
                width: numbers.width - 18
                horizontalAlignment: Text.AlignRight
                text: modelData.number
                font: edit.font
                color: current ? Theme.text : Theme.textSecondary
                opacity: current ? 1 : 0.7
            }
        }
    }
    Flickable {
        id: flick
        anchors { fill: parent; leftMargin: page.gutter }
        clip: true
        contentWidth: edit.width
        contentHeight: edit.height + 8
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ScrollBar.horizontal: ScrollBar { policy: page.wrap ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }
        onContentYChanged: numbers.update()
        onHeightChanged: numbers.update()

        Rectangle {
            x: flick.contentX; y: edit.y + edit.cursorRectangle.y
            width: flick.width; height: edit.cursorRectangle.height
            color: Theme.hover
            visible: edit.selectionStart === edit.selectionEnd
        }
        TextEdit {
            id: edit
            property int line: 1
            property int column: 1
            function whereAmI() { line = file.lineAt(cursorPosition); column = file.columnAt(cursorPosition) }
            y: 8
            width: page.wrap ? flick.width - 16 : Math.max(flick.width - 16, contentWidth + 40)
            height: Math.max(flick.height - 8, contentHeight)
            focus: true
            textFormat: TextEdit.PlainText
            wrapMode: page.wrap ? TextEdit.Wrap : TextEdit.NoWrap
            selectByMouse: true
            persistentSelection: true
            color: Theme.text
            selectionColor: "#662F7CF6"
            selectedTextColor: Theme.text
            font { family: "JetBrains Mono"; pixelSize: page.size; features: { "calt": 0 } }
            tabStopDistance: one.advanceWidth * 4
            Accessible.name: qsTr("Text")
            onCursorPositionChanged: whereAmI()
            onCursorRectangleChanged: if (activeFocus) page.follow(cursorRectangle)
            onContentHeightChanged: Qt.callLater(numbers.update)
            onTextChanged: { whereAmI(); Qt.callLater(numbers.update) }
            Keys.onReturnPressed: event => {
                // the new line starts where this one did
                const indent = file.indentAt(selectionStart)
                if (!indent) { event.accepted = false; return }
                remove(selectionStart, selectionEnd)
                insert(cursorPosition, "\n" + indent)
            }
            HoverHandler { cursorShape: Qt.IBeamCursor }
        }
    }
    Component.onCompleted: numbers.update()
}
