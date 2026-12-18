import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Monitor
import GlassStyle

ApplicationWindow {
    id:root
    width:1240;height:820;minimumWidth:780;minimumHeight:580
    visible:true;color:Theme.window;title:qsTr("Monitor")
    property real savedScroll:0
    property double selectedPid:-1
    property double selectedStart:0
    property double pendingPid:-1
    property double pendingStart:0
    property string pendingName:""
    function bytesText(bytes){if(bytes<1024)return bytes+" B";if(bytes<1048576)return (bytes/1024).toFixed(1)+" KB";if(bytes<1073741824)return (bytes/1048576).toFixed(1)+" MB";return (bytes/1073741824).toFixed(1)+" GB"}
    function rateText(value){return value.toFixed(value<10?2:1)+" MB/s"}

    component MetricCard: Rectangle {
        property string caption
        property string valueText
        property var history
        implicitHeight:132;Layout.fillWidth:true;radius:Theme.radiusM;color:Theme.surface;border.color:Theme.separator
        ColumnLayout { anchors.fill:parent;anchors.margins:14;spacing:6
            Label { text:caption;color:Theme.textSecondary;font.pixelSize:12 }
            Label { text:valueText;color:Theme.text;font.pixelSize:21;font.weight:Font.DemiBold }
            Canvas {
                id:chart;Layout.fillWidth:true;Layout.fillHeight:true
                onPaint:function(){
                    var ctx=getContext("2d");ctx.clearRect(0,0,width,height)
                    var samples=parent.parent.history||[];if(samples.length<2)return
                    var max=1;for(var i=0;i<samples.length;i++)max=Math.max(max,samples[i])
                    ctx.beginPath();ctx.lineWidth=2;ctx.strokeStyle=Theme.accent
                    for(var j=0;j<samples.length;j++){var x=j*(width-2)/(samples.length-1)+1;var y=height-2-(samples[j]/max)*(height-4);if(j===0)ctx.moveTo(x,y);else ctx.lineTo(x,y)}
                    ctx.stroke()
                }
                Component.onCompleted:requestPaint()
            }
        }
        onHistoryChanged:chart.requestPaint()
    }

    header:Rectangle {
        implicitHeight:52;color:Theme.window;border.color:Theme.separator
        RowLayout { anchors.fill:parent;anchors.leftMargin:18;anchors.rightMargin:18
            Label { text:qsTr("Monitor");color:Theme.text;font.pixelSize:18;font.weight:Font.DemiBold;Layout.fillWidth:true }
            Label { text:qsTr("Updates every 2 seconds");color:Theme.textSecondary }
        }
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:18;spacing:14
        RowLayout { Layout.fillWidth:true;spacing:12
            MetricCard { caption:qsTr("Processor");valueText:systemMonitor.cpuPercent.toFixed(1)+" %";history:systemMonitor.cpuHistory }
            MetricCard { caption:qsTr("Memory");valueText:root.bytesText(systemMonitor.memoryUsed)+" / "+root.bytesText(systemMonitor.memoryTotal);history:systemMonitor.memoryHistory }
            MetricCard { caption:qsTr("Disk activity");valueText:root.rateText(systemMonitor.diskRate);history:systemMonitor.diskHistory }
            MetricCard { caption:qsTr("Network activity");valueText:root.rateText(systemMonitor.networkRate);history:systemMonitor.networkHistory }
        }
        RowLayout { Layout.fillWidth:true
            Label { text:qsTr("Apps and processes");font.pixelSize:16;font.weight:Font.DemiBold;color:Theme.text;Layout.fillWidth:true }
            TextField { id:searchField;Layout.preferredWidth:260;placeholderText:qsTr("Search name, PID or user");Accessible.name:qsTr("Search processes");onTextEdited:processes.search=text }
            Button { text:qsTr("End process");enabled:root.selectedPid>0;Accessible.name:qsTr("End selected process");onClicked:confirmDialog.open() }
        }
        Rectangle {
            Layout.fillWidth:true;Layout.fillHeight:true;color:Theme.surface;radius:Theme.radiusM;border.color:Theme.separator;clip:true
            ColumnLayout { anchors.fill:parent;spacing:0
                RowLayout {
                    Layout.fillWidth:true;Layout.leftMargin:14;Layout.rightMargin:14;Layout.topMargin:6;Layout.bottomMargin:6;spacing:6
                    Button { text:qsTr("PID");Layout.preferredWidth:88;Accessible.name:qsTr("Sort by process ID");onClicked:processes.sortBy(0) }
                    Button { text:qsTr("Process");Layout.fillWidth:true;Accessible.name:qsTr("Sort by process name");onClicked:processes.sortBy(1) }
                    Button { text:qsTr("CPU");Layout.preferredWidth:100;Accessible.name:qsTr("Sort by processor use");onClicked:processes.sortBy(2) }
                    Button { text:qsTr("Memory");Layout.preferredWidth:118;Accessible.name:qsTr("Sort by memory use");onClicked:processes.sortBy(3) }
                    Button { text:qsTr("User");Layout.preferredWidth:100;Accessible.name:qsTr("Sort by user");onClicked:processes.sortBy(4) }
                }
                Rectangle { Layout.fillWidth:true;height:1;color:Theme.separator }
                ListView {
                    id:processList;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:processes;spacing:0
                    delegate:Item {
                        id:row
                        required property double pid
                        required property double startTime
                        required property double cpu
                        required property double memoryBytes
                        required property string user
                        required property string name
                        required property int index
                        width:ListView.view.width;height:42
                        Rectangle { anchors.fill:parent;color:Number(row.pid)===root.selectedPid?Theme.hover:"transparent" }
                        RowLayout { anchors.fill:parent;anchors.leftMargin:18;anchors.rightMargin:18;spacing:8
                            Label { text:row.pid;Layout.preferredWidth:88;color:Theme.textSecondary;font.family:"JetBrains Mono";font.pixelSize:12 }
                            Label { text:row.name;Layout.fillWidth:true;color:Theme.text;elide:Text.ElideRight }
                            Label { text:row.cpu.toFixed(1)+" %";Layout.preferredWidth:100;color:Theme.textSecondary;font.family:"JetBrains Mono";font.pixelSize:12 }
                            Label { text:root.bytesText(row.memoryBytes);Layout.preferredWidth:118;color:Theme.textSecondary;font.family:"JetBrains Mono";font.pixelSize:12 }
                            Label { text:row.user;Layout.preferredWidth:100;color:Theme.textSecondary;font.family:"JetBrains Mono";font.pixelSize:12 }
                        }
                        MouseArea { anchors.fill:parent;onClicked:{root.selectedPid=row.pid;root.selectedStart=row.startTime;processList.forceActiveFocus()} }
                        Accessible.role:Accessible.ListItem
                        Accessible.name:qsTr("%1, process %2, CPU %3 percent, memory %4, user %5").arg(row.name).arg(row.pid).arg(row.cpu.toFixed(1)).arg(root.bytesText(row.memoryBytes)).arg(row.user)
                    }
                    ScrollBar.vertical:ScrollBar { }
                }
                Label { visible:processes.count===0;Layout.fillWidth:true;Layout.preferredHeight:48;text:searchField.text.length?qsTr("No matching processes"):qsTr("No processes found");horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;color:Theme.textSecondary }
            }
        }
    }
    Connections {
        target:processes
        function onAboutToRefresh(){root.savedScroll=processList.contentY}
        function onRefreshed(){Qt.callLater(function(){processList.contentY=root.savedScroll})}
    }
    Connections { target:systemMonitor;function onNotice(message){toast.show(message)}function onForceKillAvailable(pid,startTime,name){root.pendingPid=pid;root.pendingStart=startTime;root.pendingName=name;forceDialog.open()} }
    Binding { target:systemMonitor;property:"active";value:root.visible&&root.visibility!==Window.Minimized }
    Dialog {
        id:confirmDialog;title:qsTr("End process?");modal:true;standardButtons:Dialog.Yes|Dialog.Cancel
        contentItem:Label { text:qsTr("Send a stop request to process %1? It may not finish immediately.").arg(root.selectedPid);padding:20;wrapMode:Text.Wrap;color:Theme.text }
        onAccepted:if(root.selectedPid>0)systemMonitor.terminateProcess(root.selectedPid,root.selectedStart)
    }
    Dialog {
        id:forceDialog;title:qsTr("Process is still running");modal:true
        contentItem:Label { text:qsTr("%1 has not stopped after 5 seconds. Force stop it?").arg(root.pendingName);padding:20;wrapMode:Text.Wrap;color:Theme.text }
        footer:DialogButtonBox {
            Button { text:qsTr("Force stop");DialogButtonBox.buttonRole:DialogButtonBox.DestructiveRole;onClicked:{forceDialog.close();systemMonitor.forceKill(root.pendingPid,root.pendingStart)} }
            Button { text:qsTr("Keep waiting");DialogButtonBox.buttonRole:DialogButtonBox.RejectRole;onClicked:{forceDialog.close();systemMonitor.cancelEscalation()} }
        }
    }
    Toast { id:toast }
}
