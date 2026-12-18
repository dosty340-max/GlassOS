import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GlassStyle

ApplicationWindow {
    id: root
    width: 520
    height: 680
    minimumWidth: 360
    minimumHeight: 500
    visible: true
    title: "Blocks"

    property bool keepPlaying: false
    function play(direction) { if (!(game.won && !keepPlaying)) game.move(direction) }
    function restart() { keepPlaying = false; game.restart() }

    // Cool to warm: the bigger the number, the hotter the glass
    readonly property var colors: ["#5B8DEF", "#3E7BFA", "#5B5FEF", "#7A5CF0", "#A24FE8", "#D04FC4",
                                   "#EE5396", "#F4606C", "#F5793B", "#F2A021", "#1FB08A"]
    function tileColor(value) { return colors[Math.min(colors.length, Math.round(Math.log2(value))) - 1] }

    component Score: Rectangle {
        property string label
        property int value
        implicitWidth: Math.max(88, number.implicitWidth + 32)
        implicitHeight: 54
        radius: Theme.radiusM
        color: Theme.surface
        border { width: 1; color: Theme.separator }
        Column {
            anchors.centerIn: parent
            spacing: 1
            Label { anchors.horizontalCenter: parent.horizontalCenter; text: label; color: Theme.textSecondary; font.pixelSize: 11 }
            Label { id: number; anchors.horizontalCenter: parent.horizontalCenter; text: value; font { pixelSize: 18; weight: Font.DemiBold; features: { "tnum": 1 } } }
        }
    }

    Item {
        id: stage
        anchors { fill: parent; margins: 24 }
        focus: true
        Accessible.name: qsTr("Game board. Use the arrow keys.")
        Keys.onPressed: event => {
            const way = { [Qt.Key_Left]: 0, [Qt.Key_A]: 0, [Qt.Key_Right]: 1, [Qt.Key_D]: 1,
                          [Qt.Key_Up]: 2, [Qt.Key_W]: 2, [Qt.Key_Down]: 3, [Qt.Key_S]: 3 }[event.key]
            if (way === undefined || event.modifiers & Qt.ControlModifier) return
            root.play(way)
            event.accepted = true
        }

        RowLayout {
            id: top
            anchors { left: parent.left; right: parent.right }
            spacing: 8
            Score { label: qsTr("Score"); value: game.score }
            Score { label: qsTr("Best"); value: game.best }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Undo"); enabled: game.canUndo; focusPolicy: Qt.TabFocus; onClicked: game.undo() }
            Button { text: qsTr("New game"); highlighted: true; focusPolicy: Qt.TabFocus; onClicked: root.restart() }
        }

        Rectangle {
            id: board
            readonly property real gap: width * 0.025
            readonly property real cellSize: (width - 5 * gap) / 4
            width: Math.min(parent.width, parent.height - top.height - hint.height - 40)
            height: width
            anchors { horizontalCenter: parent.horizontalCenter; top: top.bottom; topMargin: 20 }
            radius: Theme.radiusL
            color: Theme.surface
            border { width: 1; color: Theme.separator }

            Repeater {
                model: 16
                delegate: Rectangle {
                    required property int index
                    x: board.gap + index % 4 * (board.cellSize + board.gap)
                    y: board.gap + Math.floor(index / 4) * (board.cellSize + board.gap)
                    width: board.cellSize; height: width
                    radius: Theme.radiusL - board.gap
                    color: Theme.hover
                }
            }
            Repeater {
                model: game
                delegate: Rectangle {
                    id: tile
                    required property int value
                    required property int cell
                    property bool ready: false
                    x: board.gap + cell % 4 * (board.cellSize + board.gap)
                    y: board.gap + Math.floor(cell / 4) * (board.cellSize + board.gap)
                    width: board.cellSize; height: width
                    radius: Theme.radiusL - board.gap
                    readonly property color base: root.tileColor(value)
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.lighter(tile.base, 1.22) }
                        GradientStop { position: 1; color: Qt.darker(tile.base, 1.08) }
                    }
                    border { width: 1; color: "#59FFFFFF" }
                    Text {
                        anchors.centerIn: parent
                        text: tile.value
                        color: "white"
                        font { family: "Inter"; weight: Font.Bold; pixelSize: tile.width * (tile.value < 100 ? 0.42 : tile.value < 1000 ? 0.34 : tile.value < 10000 ? 0.27 : 0.21) }
                    }
                    Component.onCompleted: { appear.start(); ready = true }
                    onValueChanged: if (ready) pop.start()
                    // only while playing: resizing the window must not make tiles lag behind
                    Behavior on x { enabled: tile.ready && !root.resizing; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: tile.ready && !root.resizing; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                    NumberAnimation { id: appear; target: tile; property: "scale"; from: 0; to: 1; duration: 180; easing.type: Easing.OutBack }
                    SequentialAnimation {
                        id: pop
                        NumberAnimation { target: tile; property: "scale"; to: 1.12; duration: 70; easing.type: Easing.OutCubic }
                        NumberAnimation { target: tile; property: "scale"; to: 1; duration: 130; easing.type: Easing.OutCubic }
                    }
                }
            }
            DragHandler {
                target: null
                property bool used: false
                onActiveChanged: used = false
                onActiveTranslationChanged: {
                    const t = activeTranslation
                    if (!active || used || Math.max(Math.abs(t.x), Math.abs(t.y)) < 40) return
                    used = true
                    root.play(Math.abs(t.x) > Math.abs(t.y) ? (t.x < 0 ? 0 : 1) : (t.y < 0 ? 2 : 3))
                }
            }
            Rectangle {
                readonly property bool finished: game.won && !root.keepPlaying
                anchors.fill: parent
                radius: parent.radius
                color: Theme.dark ? "#D9202329" : "#D9F3F5F9"
                opacity: finished || game.over ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                Column {
                    anchors.centerIn: parent
                    spacing: 16
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: parent.parent.finished ? qsTr("You made 2048") : qsTr("No moves left"); font { pixelSize: 28; weight: Font.DemiBold } }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Score %1").arg(game.score); color: Theme.textSecondary }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 8
                        Button { visible: game.won && !game.over; text: qsTr("Keep playing"); onClicked: { root.keepPlaying = true; stage.forceActiveFocus() } }
                        Button { text: qsTr("New game"); highlighted: true; onClicked: { root.restart(); stage.forceActiveFocus() } }
                    }
                }
            }
        }
        Label {
            id: hint
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
            text: qsTr("Slide with the arrow keys or the mouse. Equal tiles join.")
            color: Theme.textSecondary
            font.pixelSize: 12
        }
    }
    property bool resizing: false
    onWidthChanged: { resizing = true; settle.restart() }
    onHeightChanged: { resizing = true; settle.restart() }
    Timer { id: settle; interval: 100; onTriggered: root.resizing = false }
    Shortcut { sequences: [StandardKey.New]; onActivated: root.restart() }
    Shortcut { sequences: [StandardKey.Undo]; onActivated: game.undo() }
}
