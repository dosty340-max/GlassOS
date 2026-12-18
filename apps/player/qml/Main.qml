import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import Player
import GlassStyle

ApplicationWindow {
    id: root
    width: 1180; height: 760; minimumWidth: 720; minimumHeight: 480
    visible: true; color: Theme.window; title: root.trackTitle.length ? root.trackTitle : qsTr("Player")
    property real savedVolume: playerPreferences.volume
    property bool controlsVisible: true
    property string statusMessage: ""
    property string coverUrl: ""
    property bool video: mediaPlayer.hasVideo
    readonly property string currentPath: playerQueue.index >= 0 ? playerQueue.files[playerQueue.index] : ""
    readonly property string fallbackTitle: currentPath.length ? currentPath.substring(currentPath.lastIndexOf("/")+1) : qsTr("Nothing playing")
    readonly property string trackTitle: mediaPlayer.metaData.stringValue(MediaMetaData.Title) || fallbackTitle
    readonly property string artistName: mediaPlayer.metaData.stringValue(MediaMetaData.ContributingArtist) || mediaPlayer.metaData.stringValue(MediaMetaData.AlbumArtist) || qsTr("Unknown artist")
    readonly property string albumName: mediaPlayer.metaData.stringValue(MediaMetaData.AlbumTitle) || qsTr("Unknown album")

    function formatTime(ms) {
        var sec=Math.max(0,Math.floor(ms/1000)), hours=Math.floor(sec/3600), mins=Math.floor((sec%3600)/60), rest=sec%60
        function two(n){return n<10?"0"+n:""+n}
        return hours>0?hours+":"+two(mins)+":"+two(rest):mins+":"+two(rest)
    }
    function revealControls() { controlsVisible=true;hideControls.restart() }
    function togglePlay() { if(mediaPlayer.playing)mediaPlayer.pause();else if(playerQueue.source.toString().length)mediaPlayer.play();revealControls() }
    function seekBy(ms) { if(mediaPlayer.seekable)mediaPlayer.position=Math.max(0,Math.min(mediaPlayer.duration,mediaPlayer.position+ms)) }
    function toggleFullScreen() { if(visibility===Window.FullScreen)showNormal();else showFullScreen() }
    function failedFile(message) {
        var failed=trackTitle
        if(playerQueue.skipFailed())statusMessage=qsTr("Couldn’t play “%1”; moving to the next file.").arg(failed)
        else statusMessage=qsTr("Couldn’t play “%1”: %2.").arg(failed).arg(message || qsTr("unsupported file"))
    }
    function playNext() { if(playerQueue.next())statusMessage="";else mediaPlayer.stop() }
    function refreshCover() { coverUrl=coverArt.update(mediaPlayer.metaData.value(MediaMetaData.CoverArtImage)) }

    component Tool: ToolButton {
        property string symbol: ""
        property string hint: ""
        display: AbstractButton.IconOnly
        icon.source: "qrc:/qt/qml/Player/icons/"+symbol+".svg"
        focusPolicy: Qt.TabFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 600
    }

    MediaPlayer {
        id: mediaPlayer
        source: playerQueue.source
        autoPlay: true
        loops: playerQueue.repeatMode===2 ? MediaPlayer.Infinite : 1
        audioOutput: AudioOutput { id: audioOutput; volume: root.savedVolume }
        videoOutput: videoSurface
        onMediaStatusChanged: {
            if(mediaStatus===MediaPlayer.LoadedMedia && duration>600000){
                var remembered=playerPreferences.rememberedPosition(root.currentPath,duration)
                if(remembered>0)position=remembered
            }
            if(mediaStatus===MediaPlayer.EndOfMedia){
                if(playerQueue.repeatMode===2 || (playerQueue.repeatMode===1&&playerQueue.files.length===1)){position=0;play()}
                else root.playNext()
            }
        }
        onErrorOccurred: function(error,errorString) { root.failedFile(errorString) }
        onMetaDataChanged: root.refreshCover()
    }
    Timer {
        id: savePosition
        interval: 5000; repeat: true; running: mediaPlayer.duration>600000 && playerQueue.index>=0
        onTriggered: playerPreferences.savePosition(root.currentPath,mediaPlayer.position,mediaPlayer.duration)
    }
    Timer { id: hideControls; interval: 2000; onTriggered: if(root.video&&mediaPlayer.playing)root.controlsVisible=false }

    Shortcut { sequence:"Space"; onActivated:root.togglePlay() }
    Shortcut { sequence:"Left"; onActivated:root.seekBy(-10000) }
    Shortcut { sequence:"Right"; onActivated:root.seekBy(10000) }
    Shortcut { sequence:"Ctrl+Left"; onActivated:playerQueue.previous() }
    Shortcut { sequence:"Ctrl+Right"; onActivated:playerQueue.next() }
    Shortcut { sequence:"F"; onActivated:root.toggleFullScreen() }
    Shortcut { sequence:"Escape"; enabled:root.visibility===Window.FullScreen; onActivated:root.showNormal() }
    Shortcut { sequence:"M"; onActivated:audioOutput.muted=!audioOutput.muted }

    header: Rectangle { implicitHeight: 48; color: Theme.window; border.color: Theme.separator
        visible: root.visibility!==Window.FullScreen
        RowLayout {
            anchors.fill:parent;anchors.leftMargin:14;anchors.rightMargin:12;spacing:4
            Label { text:qsTr("Player");font.pixelSize:17;font.weight:Font.DemiBold;color:Theme.text;Layout.fillWidth:true }
            Label { visible:playerQueue.index>=0;text:root.trackTitle;color:Theme.textSecondary;elide:Text.ElideRight;Layout.maximumWidth:320 }
            ToolButton { text:qsTr("Open");Accessible.name:qsTr("Open audio or video files");onClicked:openChooser.open() }
        }
    }

    Item {
        id: stage
        anchors.fill:parent
        focus:true
        Rectangle { anchors.fill:parent;color:"#080A0F";visible:root.video }
        VideoOutput { id:videoSurface;anchors.fill:parent;visible:root.video;fillMode:VideoOutput.PreserveAspectFit }
        TapHandler { onDoubleTapped:root.toggleFullScreen() }
        HoverHandler { acceptedDevices:PointerDevice.Mouse;onPointChanged:root.revealControls();cursorShape:root.video&&!root.controlsVisible?Qt.BlankCursor:Qt.ArrowCursor }
        ColumnLayout {
            anchors.centerIn:parent;width:Math.min(parent.width-48,720);spacing:12
            visible:playerQueue.index<0&&!root.video
            Symbol { Layout.alignment:Qt.AlignHCenter;source:"qrc:/qt/qml/Player/icons/note.svg";size:76;color:Theme.accent }
            Label { Layout.fillWidth:true;text:qsTr("Choose something to play");horizontalAlignment:Text.AlignHCenter;font.pixelSize:22;font.weight:Font.DemiBold;color:Theme.text }
            Label { Layout.fillWidth:true;text:qsTr("Open music or video files to begin.");horizontalAlignment:Text.AlignHCenter;color:Theme.textSecondary }
            Button { Layout.alignment:Qt.AlignHCenter;text:qsTr("Open files");highlighted:true;onClicked:openChooser.open() }
        }
        RowLayout {
            anchors.fill:parent;visible:playerQueue.index>=0&&!root.video;spacing:0
            Item { Layout.fillWidth:true;Layout.fillHeight:true
                Rectangle { anchors.centerIn:parent;width:Math.min(parent.width-50,parent.height-100);height:width;radius:Theme.radiusL
                    gradient:Gradient { GradientStop { position:0;color:Theme.dark?"#323957":"#E6EAFE" };GradientStop { position:1;color:Theme.dark?"#252A3D":"#CAD4F7" } }
                    Image { id:coverImage;anchors.fill:parent;anchors.margins:16;visible:root.coverUrl.length>0;source:root.coverUrl;asynchronous:true;cache:false;fillMode:Image.PreserveAspectFit }
                    ColumnLayout { anchors.centerIn:parent;visible:!coverImage.visible;spacing:10
                        Symbol { Layout.alignment:Qt.AlignHCenter;source:"qrc:/qt/qml/Player/icons/note.svg";size:88;color:Theme.accent }
                        Label { Layout.alignment:Qt.AlignHCenter;text:qsTr("Now playing");color:Theme.textSecondary }
                    }
                }
            }
            Rectangle {
                Layout.preferredWidth:Math.min(340,root.width*0.32);Layout.fillHeight:true;color:Theme.surface;border.color:Theme.separator
                ColumnLayout { anchors.fill:parent;anchors.margins:14;spacing:8
                    Label { text:qsTr("Queue");font.pixelSize:16;font.weight:Font.DemiBold;color:Theme.text }
                    ListView { id:queueList;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:playerQueue.files;currentIndex:playerQueue.index;spacing:2
                        delegate:ItemDelegate { required property string modelData;required property int index;width:ListView.view.width;text:modelData.substring(modelData.lastIndexOf("/")+1);highlighted:index===playerQueue.index;Accessible.name:text;onClicked:{playerQueue.select(index);mediaPlayer.play()} }
                    }
                }
            }
        }
        RowLayout {
            anchors.left:parent.left;anchors.right:controls.left;anchors.bottom:controls.top;anchors.leftMargin:32;anchors.rightMargin:20;anchors.bottomMargin:12
            visible:!root.video&&playerQueue.index>=0&&root.controlsVisible
            ColumnLayout { Layout.fillWidth:true;spacing:4
                Label { text:root.trackTitle;color:Theme.text;font.pixelSize:22;font.weight:Font.DemiBold;elide:Text.ElideRight;Layout.fillWidth:true }
                Label { text:root.artistName+"  ·  "+root.albumName;color:Theme.textSecondary;elide:Text.ElideRight;Layout.fillWidth:true }
            }
        }
        Rectangle {
            id:controls
            anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom
            height:root.video?100:156
            color:root.video?(Theme.dark?"#D91D2026":"#D9F3F5F9"):Theme.surface
            opacity:root.video&&!root.controlsVisible?0:1;visible:opacity>0
            Behavior on opacity { NumberAnimation { duration:Theme.normal;easing.type:Easing.OutCubic } }
            ColumnLayout {
                anchors.fill:parent;anchors.leftMargin:24;anchors.rightMargin:24;anchors.topMargin:8;anchors.bottomMargin:8;spacing:4
                RowLayout { Layout.fillWidth:true;spacing:10
                    Label { text:root.formatTime(mediaPlayer.position);color:Theme.textSecondary;font.family:"JetBrains Mono";font.pixelSize:11 }
                    Slider {
                        id:seekSlider;Layout.fillWidth:true;from:0;to:Math.max(1,mediaPlayer.duration);value:mediaPlayer.position;enabled:mediaPlayer.seekable
                        onMoved:mediaPlayer.position=value
                        Accessible.name:qsTr("Playback position")
                        HoverHandler { id:seekHover }
                        ToolTip.visible:seekHover.hovered
                        ToolTip.text:root.formatTime(Math.max(0,Math.min(mediaPlayer.duration,mediaPlayer.duration*(seekHover.point.position.x/Math.max(1,seekSlider.width)))))
                    }
                    Label { text:root.formatTime(mediaPlayer.duration);color:Theme.textSecondary;font.family:"JetBrains Mono";font.pixelSize:11 }
                }
                RowLayout { Layout.fillWidth:true;spacing:8
                    Item { Layout.fillWidth:true }
                    Tool { symbol:"previous";hint:qsTr("Previous track");enabled:playerQueue.canGoPrevious();onClicked:playerQueue.previous() }
                    Tool { symbol:mediaPlayer.playing?"pause":"play";hint:mediaPlayer.playing?qsTr("Pause"):qsTr("Play");onClicked:root.togglePlay() }
                    Tool { symbol:"next";hint:qsTr("Next track");enabled:playerQueue.canGoNext();onClicked:playerQueue.next() }
                    ToolButton { text:playerQueue.shuffle?qsTr("Shuffle on"):qsTr("Shuffle");checkable:true;checked:playerQueue.shuffle;Accessible.name:qsTr("Toggle shuffle");onClicked:playerQueue.shuffle=!playerQueue.shuffle }
                    ToolButton { text:playerQueue.repeatMode===0?qsTr("Repeat off"):playerQueue.repeatMode===1?qsTr("Repeat all"):qsTr("Repeat one");Accessible.name:qsTr("Change repeat mode");onClicked:playerQueue.repeatMode=(playerQueue.repeatMode+1)%3 }
                    Item { Layout.fillWidth:true }
                    Tool { symbol:audioOutput.muted||audioOutput.volume===0?"mute":"volume";hint:audioOutput.muted?qsTr("Unmute"):qsTr("Mute");onClicked:audioOutput.muted=!audioOutput.muted }
                    Slider { id:volumeSlider;Layout.preferredWidth:116;from:0;to:1;value:audioOutput.volume;Accessible.name:qsTr("Volume");onMoved:{audioOutput.volume=value;playerPreferences.saveVolume(value)} }
                    ComboBox { id:speed;Layout.preferredWidth:90;model:["0.5×","0.75×","1×","1.25×","1.5×","1.75×","2×"];currentIndex:2;Accessible.name:qsTr("Playback speed");onActivated:function(index){mediaPlayer.playbackRate=parseFloat(model[index])} }
                }
                Label { Layout.fillWidth:true;visible:root.statusMessage.length>0;text:root.statusMessage;color:Theme.danger;horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight }
            }
        }
        Component.onCompleted:Qt.callLater(function(){playerQueue.openArguments(playerArguments);root.refreshCover();root.revealControls()})
    onClosing:{playerPreferences.saveVolume(audioOutput.volume);playerPreferences.savePosition(root.currentPath,mediaPlayer.position,mediaPlayer.duration)}
    }
    Connections { target:playerQueue;function onCurrentChanged(){root.statusMessage="";root.refreshCover();if(root.video)root.revealControls()} }
    Connections { target:mediaPlayer;function onPlayingChanged(){if(mediaPlayer.playing&&root.video)hideControls.restart();else root.controlsVisible=true} }
    FileChooser { id:openChooser;several:true;nameFilters:[qsTr("Audio and video (*.aac *.aiff *.alac *.flac *.m4a *.mp3 *.ogg *.opus *.wav *.avi *.m4v *.mkv *.mov *.mp4 *.mpeg *.mpg *.webm *.wmv)")];onAccepted:playerQueue.openUrls(selectedFiles) }
}
