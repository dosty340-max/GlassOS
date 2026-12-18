import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import GlassStyle

ApplicationWindow {
    id: root
    width: 1100
    height: 760
    minimumWidth: 680
    minimumHeight: 520
    visible: true
    title: (document.modified ? "• " : "") + (hasFile ? decodeURIComponent(document.fileUrl.toString().split("/").pop()) : qsTr("Untitled")) + " – Writer"

    readonly property bool hasFile: document.fileUrl.toString().length > 0
    property int zoom: 100
    property var afterSave: null      // what to do once unsaved changes are dealt with
    property bool mayClose: false

    // Runs the action now, or after the user has decided about unsaved changes
    function guarded(action) {
        if (!document.modified) return action()
        afterSave = action
        unsaved.open()
    }
    function finish() {
        const action = afterSave
        afterSave = null
        if (action) action()
    }
    function save() {
        if (!hasFile) saveDialog.open()
        else saveTo(document.fileUrl)
    }
    function saveTo(url) {
        if (document.losesFormatting(url)) { plainWarning.url = url; plainWarning.open() }
        else if (document.saveAs(url)) finish()
        else afterSave = null
    }
    function newFile(template) { guarded(() => { document.newDocument(template); start.close(); editor.forceActiveFocus() }) }
    function openFile(url) { guarded(() => { if (document.open(url)) { start.close(); editor.forceActiveFocus() } }) }
    function setZoom(value) { zoom = Math.max(50, Math.min(200, value)) }
    function showFind(replace) { findBar.replacing = replace; findBar.visible = true; findField.forceActiveFocus(); findField.selectAll() }

    // Called by the editor: the window can be complete before there is a text document to load into
    function begin() {
        document.newDocument()
        if (initialFile.toString().length) openFile(initialFile)
        else start.open()
    }
    onClosing: close => {
        if (document.modified && !mayClose) {
            close.accepted = false
            guarded(() => { mayClose = true; root.close() })
        }
    }

    Shortcut { sequences: [StandardKey.New]; onActivated: root.newFile("") }
    Shortcut { sequences: [StandardKey.Open]; onActivated: openDialog.open() }
    Shortcut { sequences: [StandardKey.Save]; onActivated: root.save() }
    Shortcut { sequence: "Ctrl+Shift+S"; onActivated: saveDialog.open() }
    Shortcut { sequence: "Ctrl+P"; onActivated: pdfDialog.open() }
    Shortcut { sequence: "Ctrl+B"; onActivated: document.toggleBold() }
    Shortcut { sequence: "Ctrl+I"; onActivated: document.toggleItalic() }
    Shortcut { sequence: "Ctrl+U"; onActivated: document.toggleUnderline() }
    Shortcut { sequence: "Ctrl+F"; onActivated: root.showFind(false) }
    Shortcut { sequence: "Ctrl+H"; onActivated: root.showFind(true) }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: root.setZoom(root.zoom + 10) }
    Shortcut { sequence: "Ctrl+-"; onActivated: root.setZoom(root.zoom - 10) }
    Shortcut { sequence: "Ctrl+0"; onActivated: root.zoom = 100 }

    component Tool: ToolButton {
        property string symbol
        property string hint
        display: AbstractButton.IconOnly
        icon.source: "../icons/" + symbol + ".svg"
        focusPolicy: Qt.TabFocus // a click must not take the cursor out of the document
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 600
    }
    component Divider: Rectangle { implicitWidth: 1; implicitHeight: 20; Layout.leftMargin: 4; Layout.rightMargin: 4; color: Theme.separator }

    header: Rectangle {
        implicitHeight: 48
        color: Theme.window
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        RowLayout {
            anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
            spacing: 2
            ToolButton {
                text: qsTr("File")
                focusPolicy: Qt.TabFocus
                onClicked: fileMenu.popup(this, 0, height + 4)
                Menu {
                    id: fileMenu
                    MenuItem { text: qsTr("New"); onTriggered: start.open() }
                    MenuItem { text: qsTr("Open…"); onTriggered: openDialog.open() }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Save"); onTriggered: root.save() }
                    MenuItem { text: qsTr("Save as…"); onTriggered: saveDialog.open() }
                    MenuItem { text: qsTr("Export PDF…"); onTriggered: pdfDialog.open() }
                }
            }
            Divider {}
            Tool { symbol: "undo"; hint: qsTr("Undo"); enabled: editor.canUndo; onClicked: editor.undo() }
            Tool { symbol: "redo"; hint: qsTr("Redo"); enabled: editor.canRedo; onClicked: editor.redo() }
            Divider {}
            ComboBox {
                Layout.preferredWidth: 116
                focusPolicy: Qt.TabFocus
                textRole: "label"
                valueRole: "style"
                model: [{ label: qsTr("Body"), style: "Body" }, { label: qsTr("Title"), style: "Title" },
                        { label: qsTr("Heading 1"), style: "Heading 1" }, { label: qsTr("Heading 2"), style: "Heading 2" },
                        { label: qsTr("Heading 3"), style: "Heading 3" }, { label: qsTr("Quote"), style: "Quote" }]
                currentIndex: Math.max(0, model.findIndex(entry => entry.style === document.paragraphStyle))
                Accessible.name: qsTr("Paragraph style")
                onActivated: index => document.setParagraphStyle(model[index].style)
            }
            ComboBox {
                Layout.preferredWidth: 140
                Layout.leftMargin: 4
                visible: root.width >= 900
                focusPolicy: Qt.TabFocus
                model: Qt.fontFamilies()
                displayText: document.fontFamily
                currentIndex: model.indexOf(document.fontFamily)
                Accessible.name: qsTr("Font")
                onActivated: index => document.setFontFamily(model[index])
            }
            ComboBox {
                Layout.preferredWidth: 68
                Layout.leftMargin: 4
                focusPolicy: Qt.TabFocus
                model: [8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 36, 48, 72]
                displayText: document.fontSize
                currentIndex: model.indexOf(document.fontSize)
                Accessible.name: qsTr("Font size")
                onActivated: index => document.setFontSize(model[index])
            }
            Divider {}
            Tool { symbol: "bold"; hint: qsTr("Bold"); checked: document.bold; onClicked: document.toggleBold() }
            Tool { symbol: "italic"; hint: qsTr("Italic"); checked: document.italic; onClicked: document.toggleItalic() }
            Tool { symbol: "underline"; hint: qsTr("Underline"); checked: document.underline; onClicked: document.toggleUnderline() }
            Tool { symbol: "strike"; hint: qsTr("Strikethrough"); checked: document.strikeout; onClicked: document.toggleStrikeout() }
            Tool {
                symbol: "color"; hint: qsTr("Text colour"); onClicked: textColors.open()
                SwatchPopup {
                    id: textColors
                    colors: ["#16181D", "#5B6270", "#E5484D", "#F0803C", "#B8860B", "#2E9E5B", "#2F7CF6", "#7A5CF0", "#E5559B", "#8B5A2B"]
                    onPicked: value => document.setTextColor(value)
                }
            }
            Tool {
                symbol: "highlight"; hint: qsTr("Highlight"); onClicked: highlights.open()
                SwatchPopup {
                    id: highlights
                    colors: ["#FFF3A3", "#FFD9A8", "#FFC9CC", "#F9CCE3", "#DED3FF", "#CFE2FF", "#C5EEF5", "#CBF0D9", "#E6E9EF", "#E8D9C5"]
                    noneText: qsTr("No highlight")
                    onPicked: value => document.setHighlightColor(value)
                    onCleared: document.clearHighlight()
                }
            }
            Divider { visible: root.width >= 820 }
            Tool { visible: root.width >= 820; symbol: "align-left"; hint: qsTr("Align left"); checked: !(document.alignment & (Qt.AlignHCenter | Qt.AlignRight | Qt.AlignJustify)); onClicked: document.setAlignment(Qt.AlignLeft) }
            Tool { visible: root.width >= 820; symbol: "align-center"; hint: qsTr("Align centre"); checked: document.alignment & Qt.AlignHCenter; onClicked: document.setAlignment(Qt.AlignHCenter) }
            Tool { visible: root.width >= 820; symbol: "align-right"; hint: qsTr("Align right"); checked: document.alignment & Qt.AlignRight; onClicked: document.setAlignment(Qt.AlignRight) }
            Divider { visible: root.width >= 960 }
            Tool { visible: root.width >= 960; symbol: "bullets"; hint: qsTr("Bulleted list"); checked: document.listStyle === 1; onClicked: document.setList(false) }
            Tool { visible: root.width >= 960; symbol: "numbers"; hint: qsTr("Numbered list"); checked: document.listStyle === 2; onClicked: document.setList(true) }
            Item { Layout.fillWidth: true }
            Tool { symbol: "search"; hint: qsTr("Find"); onClicked: root.showFind(false) }
            Tool {
                symbol: "more"; hint: qsTr("More"); onClicked: more.popup(this, width - more.width, height + 4)
                Menu {
                    id: more
                    MenuItem { text: qsTr("Link…"); icon.source: "../icons/link.svg"; onTriggered: linkDialog.open() }
                    MenuItem { text: qsTr("Image…"); icon.source: "../icons/image.svg"; onTriggered: imageDialog.open() }
                    MenuItem { text: qsTr("Table…"); icon.source: "../icons/table.svg"; onTriggered: tableDialog.open() }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Bulleted list"); icon.source: "../icons/bullets.svg"; onTriggered: document.setList(false) }
                    MenuItem { text: qsTr("Numbered list"); icon.source: "../icons/numbers.svg"; onTriggered: document.setList(true) }
                    MenuItem { text: qsTr("Increase indent"); onTriggered: document.changeIndent(1) }
                    MenuItem { text: qsTr("Decrease indent"); onTriggered: document.changeIndent(-1) }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Align left"); icon.source: "../icons/align-left.svg"; onTriggered: document.setAlignment(Qt.AlignLeft) }
                    MenuItem { text: qsTr("Align centre"); icon.source: "../icons/align-center.svg"; onTriggered: document.setAlignment(Qt.AlignHCenter) }
                    MenuItem { text: qsTr("Align right"); icon.source: "../icons/align-right.svg"; onTriggered: document.setAlignment(Qt.AlignRight) }
                    MenuItem { text: qsTr("Justify"); onTriggered: document.setAlignment(Qt.AlignJustify) }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Single line spacing"); onTriggered: document.setLineSpacing(1) }
                    MenuItem { text: qsTr("1.5 line spacing"); onTriggered: document.setLineSpacing(1.5) }
                    MenuItem { text: qsTr("Double line spacing"); onTriggered: document.setLineSpacing(2) }
                    MenuSeparator {}
                    MenuItem { text: qsTr("Find and replace…"); icon.source: "../icons/search.svg"; onTriggered: root.showFind(true) }
                }
            }
        }
    }

    Flickable {
        id: view
        anchors { fill: parent; topMargin: findBar.visible ? findBar.height : 0 }
        readonly property real scaling: root.zoom / 100
        clip: true
        contentWidth: Math.max(width, paper.width * scaling + 64)
        contentHeight: paper.height * scaling + 64
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ScrollBar.horizontal: ScrollBar {}

        function reveal(rect) { // keep the text cursor on screen
            const top = 32 + (editor.y + rect.y) * scaling, bottom = top + rect.height * scaling
            if (top < contentY + 24) contentY = Math.max(0, top - 24)
            else if (bottom > contentY + height - 24) contentY = Math.min(Math.max(0, contentHeight - height), bottom - height + 24)
        }

        Rectangle {
            x: paper.x; y: paper.y
            width: paper.width * view.scaling; height: paper.height * view.scaling
            color: "#FFFFFF"
            layer.enabled: height < 4000 // a very long page would need a huge shadow texture
            layer.effect: MultiEffect { shadowEnabled: true; shadowOpacity: 0.22; shadowVerticalOffset: 4; shadowBlur: 0.7; blurMax: 32 }
        }
        Rectangle {
            id: paper
            x: Math.max(32, (view.contentWidth - width * view.scaling) / 2)
            y: 32
            width: 794                       // A4 at 96 dpi
            height: Math.max(1123, editor.contentHeight + 188)
            scale: view.scaling
            transformOrigin: Item.TopLeft
            color: "#FFFFFF"
            TapHandler { onTapped: editor.forceActiveFocus() }
            TextEdit {
                id: editor
                x: 94; y: 94                 // 2.5 cm margins
                width: 606
                height: Math.max(935, contentHeight)
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.RichText
                selectByMouse: true
                persistentSelection: true
                color: "#16181D"
                selectionColor: "#662F7CF6"
                selectedTextColor: "#16181D"
                font { family: "Inter"; pointSize: 11 }
                Accessible.name: qsTr("Document")
                Component.onCompleted: { document.quickDocument = textDocument; Qt.callLater(root.begin) }
                onSelectionStartChanged: document.select(selectionStart, selectionEnd)
                onSelectionEndChanged: document.select(selectionStart, selectionEnd)
                onCursorPositionChanged: document.select(selectionStart, selectionEnd)
                onCursorRectangleChanged: if (activeFocus) view.reveal(cursorRectangle)
                HoverHandler { cursorShape: Qt.IBeamCursor }
            }
        }
    }

    Rectangle {
        id: findBar
        property bool replacing: false
        property bool missing: false
        function find(backwards) { missing = !document.findText(findField.text, backwards) }
        visible: false
        width: parent.width
        height: 48
        color: Theme.surface
        Keys.onEscapePressed: { visible = false; editor.forceActiveFocus() }
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        RowLayout {
            anchors { fill: parent; leftMargin: 16; rightMargin: 12 }
            spacing: 8
            TextField {
                id: findField
                Layout.preferredWidth: 220
                placeholderText: qsTr("Find")
                Accessible.name: qsTr("Find")
                onTextChanged: findBar.missing = false
                onAccepted: findBar.find(false)
            }
            Button { text: qsTr("Previous"); enabled: findField.length; onClicked: findBar.find(true) }
            Button { text: qsTr("Next"); enabled: findField.length; onClicked: findBar.find(false) }
            TextField { id: replaceField; visible: findBar.replacing; Layout.preferredWidth: 180; placeholderText: qsTr("Replace with"); Accessible.name: qsTr("Replace with") }
            Button { visible: findBar.replacing; text: qsTr("Replace all"); enabled: findField.length; onClicked: findBar.missing = document.replaceAll(findField.text, replaceField.text) === 0 }
            Label { text: findBar.missing ? qsTr("Not found") : ""; color: Theme.danger }
            Item { Layout.fillWidth: true }
            Tool { symbol: "close"; hint: qsTr("Close"); onClicked: { findBar.visible = false; editor.forceActiveFocus() } }
        }
    }

    footer: Rectangle {
        implicitHeight: 34
        color: Theme.window
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        RowLayout {
            anchors { fill: parent; leftMargin: 16; rightMargin: 12 }
            spacing: 4
            Label { text: qsTr("%1 words").arg(document.wordCount) + "   " + qsTr("%1 characters").arg(document.characterCount); color: Theme.textSecondary; font.pixelSize: 12 }
            Item { Layout.fillWidth: true }
            Tool { symbol: "minus"; hint: qsTr("Zoom out"); implicitWidth: 26; implicitHeight: 26; icon.width: 16; icon.height: 16; onClicked: root.setZoom(root.zoom - 10) }
            Slider { from: 50; to: 200; stepSize: 10; value: root.zoom; implicitWidth: 130; Accessible.name: qsTr("Zoom"); onMoved: root.zoom = value }
            Tool { symbol: "plus"; hint: qsTr("Zoom in"); implicitWidth: 26; implicitHeight: 26; icon.width: 16; icon.height: 16; onClicked: root.setZoom(root.zoom + 10) }
            Label { text: root.zoom + " %"; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; color: Theme.textSecondary; font { pixelSize: 12; features: { "tnum": 1 } } }
        }
    }

    Dialog {
        id: start
        title: qsTr("New document")
        modal: true
        width: 620
        onOpened: recent.model = document.recentFiles()
        contentItem: ColumnLayout {
            spacing: 16
            Row {
                spacing: 16
                Repeater {
                    model: [{ id: "", label: qsTr("Blank"), lines: [] },
                            { id: "Letter", label: qsTr("Letter"), lines: [0.4, 0.3, 0, 0.35, 0, 0.9, 0.95, 0.8, 0, 0.3] },
                            { id: "CV", label: qsTr("CV"), lines: [-0.6, 0.8, 0, -0.35, 0.9, 0.7, 0, -0.35, 0.9, 0.6] },
                            { id: "Report", label: qsTr("Report"), lines: [-0.7, 0.4, 0, -0.45, 0.95, 0.9, 0.6, 0, -0.45, 0.9] }]
                    delegate: AbstractButton {
                        id: card
                        required property var modelData
                        width: 131; height: 176
                        Accessible.name: modelData.label
                        onClicked: root.newFile(modelData.id)
                        contentItem: Item {
                            Rectangle {
                                width: 131; height: 148
                                radius: Theme.radiusS
                                color: "#FFFFFF"
                                border { width: card.hovered || card.visualFocus ? 2 : 1; color: card.hovered || card.visualFocus ? Theme.accent : Theme.dark ? "transparent" : "#1A000000" }
                                Column {
                                    anchors { fill: parent; margins: 16 }
                                    spacing: 6
                                    Repeater {
                                        model: card.modelData.lines // negative: a heading
                                        delegate: Rectangle {
                                            required property real modelData
                                            width: parent.width * Math.abs(modelData)
                                            height: modelData < 0 ? 6 : 3
                                            radius: height / 2
                                            color: modelData < 0 ? "#2F7CF6" : "#C9CED8"
                                        }
                                    }
                                }
                            }
                            Label { y: 156; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: card.modelData.label; font.weight: Font.Medium }
                        }
                        scale: down ? 0.97 : 1
                        Behavior on scale { SpringAnimation { spring: Theme.spring; damping: Theme.damping } }
                    }
                }
            }
            Label { visible: recent.count; text: qsTr("Recent"); font.weight: Font.DemiBold }
            Column {
                Layout.fillWidth: true
                visible: recent.count
                Repeater {
                    id: recent
                    delegate: Button {
                        required property string modelData
                        width: parent.width
                        flat: true
                        text: decodeURIComponent(modelData.split("/").pop())
                        onClicked: root.openFile(modelData)
                    }
                }
            }
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Open a file…"); DialogButtonBox.buttonRole: DialogButtonBox.ActionRole; onClicked: openDialog.open() }
            Button { text: qsTr("Close"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
        }
    }
    Dialog {
        id: unsaved
        title: qsTr("Save your changes?")
        modal: true
        width: 420
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("If you do not save, your latest changes to this document will be lost.") }
        onRejected: root.afterSave = null
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Don't save"); DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                     onClicked: { unsaved.close(); const action = root.afterSave; root.afterSave = null; document.discardChanges(); action() } }
            Button { text: qsTr("Save"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: root.save()
    }
    Dialog {
        id: plainWarning
        property url url
        title: qsTr("Save as plain text?")
        modal: true
        width: 420
        contentItem: Label { wrapMode: Text.Wrap; color: Theme.textSecondary; text: qsTr("A plain text file keeps the words only. Formatting, images and tables will not be in the file.") }
        standardButtons: Dialog.Save | Dialog.Cancel
        onAccepted: if (document.saveAs(url)) root.finish(); else root.afterSave = null
        onRejected: root.afterSave = null
    }
    Dialog {
        id: errorDialog
        property string message
        title: qsTr("That did not work")
        modal: true
        width: 420
        standardButtons: Dialog.Ok
        contentItem: Label { text: errorDialog.message; wrapMode: Text.Wrap; color: Theme.textSecondary }
    }
    Dialog {
        id: linkDialog
        title: qsTr("Insert link")
        modal: true
        width: 380
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: { linkUrl.clear(); linkLabel.text = editor.selectedText; linkUrl.forceActiveFocus() }
        onAccepted: if (linkUrl.length) document.insertLink(linkUrl.text, linkLabel.text)
        contentItem: ColumnLayout {
            spacing: 8
            TextField { id: linkUrl; Layout.fillWidth: true; placeholderText: qsTr("Address"); Accessible.name: qsTr("Address") }
            TextField { id: linkLabel; Layout.fillWidth: true; placeholderText: qsTr("Text"); Accessible.name: qsTr("Text"); enabled: !editor.selectedText }
        }
    }
    Dialog {
        id: tableDialog
        title: qsTr("Insert table")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: document.insertTable(rows.value, columns.value)
        contentItem: GridLayout {
            columns: 2
            columnSpacing: 24
            Label { text: qsTr("Rows") }
            SpinBox { id: rows; from: 1; to: 20; value: 3; editable: true; Accessible.name: qsTr("Rows") }
            Label { text: qsTr("Columns") }
            SpinBox { id: columns; from: 1; to: 12; value: 3; editable: true; Accessible.name: qsTr("Columns") }
        }
    }

    Connections {
        target: document
        function onErrorOccurred(message) { errorDialog.message = message; errorDialog.open() }
        function onSelectionRequested(start, end) { editor.select(start, end); view.reveal(editor.positionToRectangle(end)) }
    }

    readonly property string baseName: (hasFile ? decodeURIComponent(document.fileUrl.toString().split("/").pop()) : qsTr("Untitled")).replace(/\.[^.]+$/, "")
    readonly property var wordFilter: document.docxSupported ? [qsTr("Word document (*.docx)")] : []
    FileChooser {
        id: openDialog
        title: qsTr("Open")
        nameFilters: [document.docxSupported ? qsTr("Documents (*.docx *.html *.htm *.txt)") : qsTr("Documents (*.html *.htm *.txt)")]
        onAccepted: root.openFile(selectedFile)
    }
    FileChooser {
        id: saveDialog
        title: qsTr("Save as")
        saving: true
        suggestion: root.baseName
        nameFilters: root.wordFilter.concat([qsTr("Web page (*.html)"), qsTr("OpenDocument (*.odt)"), qsTr("Plain text (*.txt)")])
        onAccepted: root.saveTo(selectedFile)
        onRejected: root.afterSave = null
    }
    FileChooser { id: pdfDialog; suggestion: root.baseName; title: qsTr("Export PDF"); saving: true; nameFilters: [qsTr("PDF (*.pdf)")]; onAccepted: document.exportPdf(selectedFile) }
    FileChooser { id: imageDialog; title: qsTr("Insert image"); nameFilters: [qsTr("Images (*.png *.jpg *.jpeg)")]; onAccepted: document.insertImage(selectedFile) }
}
