import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Mines
import GlassStyle

ApplicationWindow {
    id:root
    width:1080;height:760;minimumWidth:620;minimumHeight:500
    visible:true;color:Theme.window;title:qsTr("Mines")
    function timeText(value){var m=Math.floor(value/60),s=value%60;return (m<10?"0":"")+m+":"+(s<10?"0":"")+s}
    component Score: Rectangle {
        property string caption
        property string value
        implicitWidth:116;implicitHeight:58;radius:Theme.radiusM;color:Theme.surface;border.color:Theme.separator
        Column { anchors.centerIn:parent;spacing:2;Label { anchors.horizontalCenter:parent.horizontalCenter;text:caption;color:Theme.textSecondary;font.pixelSize:11 };Label { anchors.horizontalCenter:parent.horizontalCenter;text:value;color:Theme.text;font.pixelSize:20;font.weight:Font.DemiBold;font.family:"JetBrains Mono" } }
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:20;spacing:14
        RowLayout {
            Layout.fillWidth:true;spacing:10
            Label { text:qsTr("Mines");font.pixelSize:22;font.weight:Font.DemiBold;color:Theme.text;Layout.fillWidth:true }
            Score { caption:qsTr("Mines left");value:game.flagsLeft }
            Score { caption:qsTr("Time");value:root.timeText(game.elapsedSeconds) }
            Score { caption:qsTr("Best");value:game.bestTime>0?root.timeText(game.bestTime):"—" }
        }
        RowLayout {
            Layout.fillWidth:true
            ComboBox { id:sizeChoice;model:[qsTr("Beginner · 9 × 9 · 10"),qsTr("Intermediate · 16 × 16 · 40"),qsTr("Expert · 30 × 16 · 99")];currentIndex:game.sizeIndex;Accessible.name:qsTr("Board size");onActivated:function(index){game.newGame(index)} }
            Item { Layout.fillWidth:true }
            Label { visible:game.won;text:qsTr("Board cleared");color:Theme.success;font.weight:Font.DemiBold }
            Label { visible:game.lost;text:qsTr("Mine hit · try again");color:Theme.danger;font.weight:Font.DemiBold }
            Button { text:qsTr("New game");highlighted:true;Accessible.name:qsTr("Start a new game");onClicked:game.newGame(sizeChoice.currentIndex) }
        }
        Item {
            id:boardArea;Layout.fillWidth:true;Layout.fillHeight:true
            readonly property real cellSize:Math.floor(Math.max(18,Math.min(52,(width-16)/game.columns,(height-16)/game.rows)))
            Rectangle { anchors.centerIn:parent;width:grid.width+12;height:grid.height+12;radius:Theme.radiusM;color:Theme.surface;border.color:Theme.separator }
            GridView {
                id:grid;anchors.centerIn:parent;width:game.columns*boardArea.cellSize;height:game.rows*boardArea.cellSize
                cellWidth:boardArea.cellSize;cellHeight:boardArea.cellSize;model:game;currentIndex:game.currentCell;interactive:false;clip:true;focus:true;keyNavigationEnabled:false
                Accessible.name:qsTr("Mines board. Use arrow keys, Space to open, and F to flag.")
                Keys.onPressed:function(event){
                    if(event.key===Qt.Key_Left)game.moveFocus(-1,0)
                    else if(event.key===Qt.Key_Right)game.moveFocus(1,0)
                    else if(event.key===Qt.Key_Up)game.moveFocus(0,-1)
                    else if(event.key===Qt.Key_Down)game.moveFocus(0,1)
                    else if(event.key===Qt.Key_Space)game.openCell(game.currentCell)
                    else if(event.key===Qt.Key_F)game.toggleFlag(game.currentCell)
                    else return
                    event.accepted=true
                }
                delegate:Item {
                    id:tile
                    required property int cellIndex
                    required property bool revealed
                    required property bool flagged
                    required property bool mine
                    required property int adjacent
                    width:grid.cellWidth;height:grid.cellHeight
                    readonly property bool focused:GridView.isCurrentItem&&grid.activeFocus
                    Rectangle {
                        id:face;anchors.fill:parent;anchors.margins:1;radius:Theme.radiusS
                        color:tile.revealed?Theme.window:Theme.surface
                        border.width:tile.focused?3:1;border.color:tile.focused?Theme.accent:Theme.separator
                        Symbol { anchors.centerIn:parent;visible:tile.flagged&&!tile.revealed;source:"qrc:/qt/qml/Mines/icons/flag.svg";size:Math.min(parent.width,parent.height)*0.62;color:Theme.danger }
                        Symbol { anchors.centerIn:parent;visible:tile.mine&&(tile.revealed||game.lost);source:"qrc:/qt/qml/Mines/icons/mine.svg";size:Math.min(parent.width,parent.height)*0.58;color:Theme.text }
                        Label {
                            anchors.centerIn:parent
                            visible:tile.revealed&&!tile.mine&&tile.adjacent>0
                            text:tile.adjacent
                            color:["",Theme.accent,"#20815A","#D34A4A","#8456C7","#A34B34","#178C91","#343947","#7A8290"][tile.adjacent]
                            font.pixelSize:Math.min(parent.width*0.52,20);font.weight:Font.Bold
                            Accessible.name:qsTr("%1 neighboring mines").arg(tile.adjacent)
                        }
                        MouseArea {
                            anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;property bool held:false
                            onPressed:held=false
                            onPressAndHold:function(mouse){if(mouse.button===Qt.LeftButton){held=true;game.toggleFlag(tile.cellIndex)}}
                            onClicked:function(mouse){game.currentCell=tile.cellIndex;if(held){held=false;return}if(mouse.button===Qt.RightButton)game.toggleFlag(tile.cellIndex);else if(tile.revealed)game.chord(tile.cellIndex);else game.openCell(tile.cellIndex);grid.forceActiveFocus()}
                        }
                    }
                    Accessible.role:Accessible.Button
                    Accessible.name:tile.flagged?qsTr("Flagged cell"):tile.revealed?(tile.mine?qsTr("Mine"):tile.adjacent?qsTr("%1 neighboring mines").arg(tile.adjacent):qsTr("Empty cell")):qsTr("Hidden cell")
                    Accessible.onPressAction:if(tile.revealed)game.chord(tile.cellIndex);else game.openCell(tile.cellIndex)
                }
            }
        }
        Label { Layout.fillWidth:true;text:qsTr("Left click opens · Right click or hold to flag · Open a number with enough flags to clear its neighbors");horizontalAlignment:Text.AlignHCenter;color:Theme.textSecondary;wrapMode:Text.Wrap }
    }
    Shortcut { sequence:"F2";onActivated:game.newGame(sizeChoice.currentIndex) }
    Connections { target:game;function onGameFinished(didWin){if(didWin)toast.show(qsTr("All clear in %1").arg(root.timeText(game.elapsedSeconds)));else toast.show(qsTr("That was a mine. Try another board."))} }
    Toast { id:toast }
}
