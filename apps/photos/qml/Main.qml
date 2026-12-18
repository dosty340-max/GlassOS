import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GlassStyle

ApplicationWindow {
    id: root
    width: 1080
    height: 740
    minimumWidth: 560
    minimumHeight: 420
    visible: true
    title: viewing ? details.name : qsTr("Photos")

    readonly property bool viewing: photos.index >= 0
    readonly property bool fullScreen: visibility === Window.FullScreen
    property bool infoOpen: false
    property var details: photos.details()

    function toggleFullScreen() { fullScreen ? showNormal() : showFullScreen() }
    function leave() { if (fullScreen) showNormal(); else photos.index = -1 }
    function step(by) { if (viewing) photos.index = Math.max(0, photos.index + by) }
    function trash() {
        if (!viewing) return
        const name = details.name
        toast.show(photos.trash() ? qsTr("“%1” moved to Trash").arg(name) : qsTr("“%1” could not be moved to Trash").arg(name))
    }

    Connections {
        target: photos
        function onIndexChanged() { root.details = photos.details(); stage.reset() }
    }
    Shortcut { sequence: "Left"; enabled: root.viewing; onActivated: root.step(-1) }
    Shortcut { sequence: "Right"; enabled: root.viewing; onActivated: root.step(1) }
    Shortcut { sequence: "Escape"; enabled: root.viewing; onActivated: root.leave() }
    Shortcut { sequence: "Delete"; enabled: root.viewing; onActivated: root.trash() }
    Shortcut { sequence: "F11"; onActivated: root.toggleFullScreen() }
    Shortcut { sequence: "Ctrl+0"; enabled: root.viewing; onActivated: stage.glideTo(0) }
    Shortcut { sequence: "Ctrl+1"; enabled: root.viewing; onActivated: stage.glideTo(stage.actualSize) }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; enabled: root.viewing; onActivated: stage.glideTo(stage.shown * 1.5) }
    Shortcut { sequence: "Ctrl+-"; enabled: root.viewing; onActivated: stage.glideTo(stage.shown / 1.5) }
    Shortcut { sequence: "Ctrl+R"; enabled: root.viewing; onActivated: stage.turns++ }
    Shortcut { sequence: "Ctrl+I"; enabled: root.viewing; onActivated: root.infoOpen = !root.infoOpen }
    Shortcut { sequences: [StandardKey.Copy]; enabled: root.viewing; onActivated: { photos.copy(); toast.show(qsTr("Picture copied")) } }

    component Tool: ToolButton {
        property string symbol
        property string hint
        display: AbstractButton.IconOnly
        icon.source: "../icons/" + symbol + ".svg"
        focusPolicy: Qt.TabFocus
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 600
    }

    header: Rectangle {
        visible: !root.fullScreen
        implicitHeight: 48
        color: Theme.window
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.separator }
        RowLayout {
            anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
            spacing: 2
            Tool { visible: root.viewing; symbol: "grid"; hint: qsTr("All pictures"); onClicked: photos.index = -1 }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                text: root.viewing ? qsTr("%1 of %2").arg(photos.index + 1).arg(photos.files.length) : photos.folder
                color: root.viewing ? Theme.textSecondary : Theme.text
                font { weight: root.viewing ? Font.Normal : Font.DemiBold; features: { "tnum": 1 } }
            }
            RowLayout {
                visible: root.viewing
                spacing: 2
                Tool { symbol: "zoom-out"; hint: qsTr("Zoom out"); onClicked: stage.glideTo(stage.shown / 1.5) }
                ToolButton {
                    Layout.preferredWidth: 60
                    text: Math.round(stage.shown / stage.actualSize * 100) + " %"
                    focusPolicy: Qt.TabFocus
                    Accessible.name: qsTr("Switch between actual size and fit to window")
                    onClicked: stage.toggle(stage.width / 2, stage.height / 2)
                }
                Tool { symbol: "zoom-in"; hint: qsTr("Zoom in"); onClicked: stage.glideTo(stage.shown * 1.5) }
                Tool { symbol: "rotate"; hint: qsTr("Turn the view"); onClicked: stage.turns++ }
                Tool { symbol: "copy"; hint: qsTr("Copy"); onClicked: { photos.copy(); toast.show(qsTr("Picture copied")) } }
                Tool { symbol: "info"; hint: qsTr("Information"); checked: root.infoOpen; onClicked: root.infoOpen = !root.infoOpen }
                Tool { symbol: "fullscreen"; hint: qsTr("Full screen"); onClicked: root.toggleFullScreen() }
                Tool { symbol: "trash"; hint: qsTr("Move to Trash"); onClicked: root.trash() }
            }
        }
    }

    GridView {
        id: overview
        visible: !root.viewing
        anchors { fill: parent; margins: 16; rightMargin: 4 }
        focus: visible
        activeFocusOnTab: true
        clip: true
        readonly property int columns: Math.max(2, Math.floor(width / 190))
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth * 0.78
        model: photos.files
        currentIndex: 0
        ScrollBar.vertical: ScrollBar {}
        Keys.onReturnPressed: photos.index = currentIndex
        Keys.onSpacePressed: photos.index = currentIndex
        delegate: Item {
            id: cell
            required property url modelData
            required property int index
            width: overview.cellWidth
            height: overview.cellHeight
            Accessible.role: Accessible.Button
            Accessible.name: thumbnail.name
            Accessible.onPressAction: photos.index = index
            Rectangle {
                anchors { fill: parent; margins: 6 }
                radius: Theme.radiusS
                color: Theme.hover
                border { width: cell.GridView.isCurrentItem && overview.activeFocus ? 3 : 0; color: Theme.accent }
                Image {
                    id: thumbnail
                    readonly property string name: decodeURIComponent(cell.modelData.toString().split("/").pop())
                    anchors { fill: parent; margins: 3 }
                    source: cell.modelData
                    sourceSize: Qt.size(480, 480)
                    asynchronous: true
                    autoTransform: true
                    fillMode: Image.PreserveAspectCrop
                    opacity: status === Image.Ready ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: Theme.normal } }
                }
                Label {
                    anchors { fill: parent; margins: 12 }
                    visible: thumbnail.status === Image.Error
                    text: thumbnail.name
                    color: Theme.textSecondary
                    wrapMode: Text.WrapAnywhere
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                Rectangle { anchors.fill: parent; radius: parent.radius; color: pointer.hovered ? Theme.hover : "transparent" }
            }
            HoverHandler { id: pointer }
            TapHandler { onTapped: photos.index = cell.index }
        }
    }
    Column {
        anchors.centerIn: parent
        visible: !root.viewing && !photos.files.length
        spacing: 8
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("No pictures yet"); font { pixelSize: 20; weight: Font.DemiBold } }
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Save pictures to your Pictures folder, or drop one here."); color: Theme.textSecondary }
    }

    ColumnLayout {
        visible: root.viewing
        anchors.fill: parent
        spacing: 0
        RowLayout {
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: root.fullScreen ? "black" : "transparent"
                Item {
                    id: stage
                    // Screen pixels per picture pixel. 0 fits the window.
                    property real zoom: 0
                    property real panX: 0
                    property real panY: 0
                    property int turns: 0
                    readonly property real actualSize: 1 / Screen.devicePixelRatio
                    readonly property bool sideways: turns % 2 === 1
                    readonly property real pictureWidth: sideways ? picture.implicitHeight : picture.implicitWidth
                    readonly property real pictureHeight: sideways ? picture.implicitWidth : picture.implicitHeight
                    readonly property real fit: pictureWidth && pictureHeight
                        ? Math.min(width / pictureWidth, height / pictureHeight, actualSize) : actualSize
                    readonly property real shown: zoom || fit

                    function reset() { glide.stop(); zoom = panX = panY = turns = 0 }
                    // The spot under the pointer stays where it is
                    function zoomAt(value, x, y) {
                        const next = Math.max(Math.min(fit, actualSize / 10), Math.min(16 * actualSize, value))
                        const ratio = next / shown
                        panX = x - width / 2 - (x - width / 2 - panX) * ratio
                        panY = y - height / 2 - (y - height / 2 - panY) * ratio
                        zoom = Math.abs(next - fit) < 1e-6 ? 0 : next
                        keepInside()
                    }
                    function keepInside() {
                        const x = Math.max(0, (pictureWidth * shown - width) / 2), y = Math.max(0, (pictureHeight * shown - height) / 2)
                        panX = Math.max(-x, Math.min(x, panX))
                        panY = Math.max(-y, Math.min(y, panY))
                    }
                    function glideTo(value, x = width / 2, y = height / 2) {
                        glide.stop()
                        glide.from = shown; glide.to = value || fit
                        glide.centre = Qt.point(x, y)
                        glide.start()
                    }
                    function toggle(x, y) { glideTo(zoom || fit === actualSize ? (fit === actualSize && !zoom ? 2 * actualSize : 0) : actualSize, x, y) }

                    anchors { fill: parent; margins: root.fullScreen ? 0 : 16 }
                    onWidthChanged: keepInside()
                    onHeightChanged: keepInside()
                    onTurnsChanged: keepInside()

                    NumberAnimation {
                        id: glide
                        property point centre
                        target: stage; property: "gliding"
                        duration: Theme.normal; easing.type: Easing.OutCubic
                    }
                    property real gliding: 0
                    onGlidingChanged: if (glide.running) zoomAt(gliding, glide.centre.x, glide.centre.y)

                    Image {
                        id: picture
                        readonly property real pixels: stage.shown * Screen.devicePixelRatio
                        source: photos.current
                        asynchronous: true
                        autoTransform: true
                        cache: false
                        // exactly 100 %: no filtering, so nothing can look soft
                        smooth: Math.abs(pixels - 1) > 0.001
                        mipmap: pixels < 0.999
                        width: implicitWidth * stage.shown
                        height: implicitHeight * stage.shown
                        x: (stage.width - width) / 2 + stage.panX
                        y: (stage.height - height) / 2 + stage.panY
                        rotation: stage.turns * 90
                        Behavior on rotation { enabled: stage.turns > 0; NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                        Accessible.role: Accessible.Graphic
                        Accessible.name: root.details.name
                    }
                }
                DragHandler {
                    target: null
                    property point from
                    onActiveChanged: if (active) from = Qt.point(stage.panX, stage.panY)
                    onActiveTranslationChanged: if (active) {
                        stage.panX = from.x + activeTranslation.x
                        stage.panY = from.y + activeTranslation.y
                        stage.keepInside()
                    }
                }
                PinchHandler {
                    target: null
                    onScaleChanged: delta => stage.zoomAt(stage.shown * delta, centroid.position.x - stage.x, centroid.position.y - stage.y)
                }
                WheelHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: event => {
                        glide.stop()
                        stage.zoomAt(stage.shown * Math.pow(1.0015, event.angleDelta.y), event.x - stage.x, event.y - stage.y)
                    }
                }
                TapHandler { onDoubleTapped: event => stage.toggle(event.position.x - stage.x, event.position.y - stage.y) }
                Label { anchors.centerIn: parent; visible: picture.status === Image.Loading; text: qsTr("Opening…"); color: Theme.textSecondary }
                Column {
                    anchors.centerIn: parent
                    visible: picture.status === Image.Error
                    spacing: 8
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("This picture cannot be shown"); font { pixelSize: 18; weight: Font.DemiBold } color: root.fullScreen ? "white" : Theme.text }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: picture.status === Image.Error ? photos.problem() : ""; color: root.fullScreen ? "#A6FFFFFF" : Theme.textSecondary }
                }
                clip: true
            }
            Rectangle {
                visible: root.infoOpen && !root.fullScreen
                Layout.preferredWidth: 248
                Layout.fillHeight: true
                color: Theme.surface
                Rectangle { width: 1; height: parent.height; color: Theme.separator }
                Column {
                    anchors { fill: parent; margins: 20 }
                    spacing: 16
                    Repeater {
                        model: [[qsTr("Name"), root.details.name],
                                [qsTr("Dimensions"), picture.status === Image.Ready ? qsTr("%1 × %2 pixels").arg(picture.implicitWidth).arg(picture.implicitHeight) : "–"],
                                [qsTr("Size"), root.details.size], [qsTr("Changed"), root.details.date], [qsTr("Folder"), root.details.folder]]
                        delegate: Column {
                            required property var modelData
                            width: parent.width
                            spacing: 2
                            Label { text: modelData[0]; color: Theme.textSecondary; font.pixelSize: 12 }
                            Label { width: parent.width; text: modelData[1]; wrapMode: Text.WrapAtWordBoundaryOrAnywhere }
                        }
                    }
                }
            }
        }
        Rectangle {
            visible: !root.fullScreen && photos.files.length > 1
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            color: Theme.window
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            ListView {
                id: strip
                anchors { fill: parent; margins: 10 }
                orientation: ListView.Horizontal
                spacing: 6
                clip: true
                model: root.viewing ? photos.files : []
                currentIndex: photos.index
                highlightMoveDuration: Theme.normal
                preferredHighlightBegin: width / 2 - 28
                preferredHighlightEnd: width / 2 + 28
                highlightRangeMode: ListView.ApplyRange
                delegate: Rectangle {
                    id: frame
                    required property url modelData
                    required property int index
                    width: 56; height: 56
                    radius: Theme.radiusS
                    color: ListView.isCurrentItem ? Theme.accent : Theme.hover
                    Image {
                        anchors { fill: parent; margins: 3 }
                        source: frame.modelData
                        sourceSize: Qt.size(160, 160)
                        asynchronous: true
                        autoTransform: true
                        fillMode: Image.PreserveAspectCrop
                    }
                    TapHandler { onTapped: photos.index = frame.index }
                }
            }
        }
    }

    DropArea {
        anchors.fill: parent
        onDropped: drop => { if (drop.hasUrls) photos.open(drop.urls[0]) }
    }
    Toast { id: toast }
}
