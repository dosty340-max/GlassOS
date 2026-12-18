import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import GlassStyle

// Bars or lines of the selected cells
Dialog {
    id: chart
    property var content: ({ labels: [], series: [] })
    property bool lines: false
    readonly property var series: content.series ?? []
    readonly property var labels: content.labels ?? []
    readonly property var colors: ["#2F7CF6", "#F0803C", "#2E9E5B", "#8A6DF5", "#E5559B", "#1A9BB0"]
    readonly property var scaling: { // round numbers on the axis, zero always there
        let low = 0, high = 0
        for (const s of series) for (const v of s.values) { low = Math.min(low, v); high = Math.max(high, v) }
        if (low === high) high = 1
        const raw = (high - low) / 4, power = Math.pow(10, Math.floor(Math.log10(raw)))
        const step = [1, 2, 2.5, 5, 10].find(n => n * power >= raw * 0.999) * power
        const from = Math.floor(low / step + 1e-9) * step, to = Math.ceil(high / step - 1e-9) * step, ticks = []
        for (let t = from; t <= to + step / 2; t += step) ticks.push(Math.abs(t) < step / 1e6 ? 0 : t)
        return { from, to, ticks }
    }
    function show(area) { content = book.chart(area); lines = labels.length > 12; open() }

    modal: true
    width: Math.min(760, parent.width - 80)
    height: Math.min(520, parent.height - 80)
    title: qsTr("Chart")
    footer: DialogButtonBox { Button { text: qsTr("Close"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole } }
    contentItem: ColumnLayout {
        spacing: 14
        RowLayout {
            spacing: 4
            visible: chart.series.length > 0
            ToolButton { text: qsTr("Bars"); checked: !chart.lines; onClicked: chart.lines = false }
            ToolButton { text: qsTr("Line"); checked: chart.lines; onClicked: chart.lines = true }
            Item { Layout.fillWidth: true }
            Repeater {
                model: chart.series.length > 1 ? chart.series : []
                delegate: Row {
                    required property var modelData
                    required property int index
                    spacing: 6
                    Layout.leftMargin: 10
                    Rectangle { width: 10; height: 10; radius: 3; color: chart.colors[index]; anchors.verticalCenter: parent.verticalCenter }
                    Label { text: modelData.name; color: Theme.textSecondary; font.pixelSize: 12; width: Math.min(implicitWidth, 110); elide: Text.ElideRight }
                }
            }
            Label { visible: chart.series.length === 1; text: chart.series[0]?.name ?? ""; color: Theme.textSecondary }
        }
        Label {
            visible: !chart.series.length
            Layout.fillWidth: true; Layout.fillHeight: true
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            color: Theme.textSecondary; wrapMode: Text.Wrap
            text: qsTr("Select cells with numbers first. Names can be in the first column and the first row.")
        }
        Item {
            id: plot
            visible: chart.series.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property real leftSpace: 64
            readonly property real inner: height - 30
            readonly property real slot: (width - leftSpace) / Math.max(1, chart.labels.length)
            readonly property int hovered: pointer.hovered && pointer.point.position.x > leftSpace ? Math.min(chart.labels.length - 1, Math.floor((pointer.point.position.x - leftSpace) / slot)) : -1
            function at(value) { const s = chart.scaling; return 6 + (inner - 6) * (s.to - value) / (s.to - s.from) }
            HoverHandler { id: pointer }

            Repeater {
                model: chart.scaling.ticks
                delegate: Item {
                    required property real modelData
                    y: plot.at(modelData); width: plot.width
                    Rectangle { x: plot.leftSpace; width: parent.width - x; height: 1; color: Theme.separator; opacity: modelData === 0 ? 2 : 1 }
                    Label { width: plot.leftSpace - 10; y: -height / 2; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight; font.pixelSize: 11; color: Theme.textSecondary; text: Number(modelData.toPrecision(10)).toLocaleString(Qt.locale(), "f", Number.isInteger(Number(modelData.toPrecision(10))) ? 0 : Math.min(4, (String(Number(modelData.toPrecision(10))).split(".")[1] ?? "").length)) }
                }
            }
            Rectangle { visible: plot.hovered >= 0; x: plot.leftSpace + plot.hovered * plot.slot; width: plot.slot; height: plot.inner; color: Theme.hover; radius: Math.min(6, width / 3) }
            Repeater {
                model: chart.labels
                delegate: Item {
                    id: group
                    required property string modelData
                    required property int index
                    readonly property int every: Math.ceil(56 / plot.slot)
                    x: plot.leftSpace + index * plot.slot
                    width: plot.slot; height: plot.height
                    Label { visible: group.index % group.every === 0; y: plot.inner + 8; width: plot.slot * group.every - 6; x: (plot.slot - width) / 2; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; font.pixelSize: 11; color: Theme.textSecondary; text: group.modelData }
                    Row {
                        visible: !chart.lines
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Math.min(2, plot.slot / 20)
                        Repeater {
                            model: chart.lines ? [] : chart.series
                            delegate: Item {
                                required property var modelData
                                required property int index
                                readonly property real value: modelData.values[group.index]
                                width: Math.min(46, plot.slot * 0.72 / chart.series.length); height: plot.inner
                                Rectangle {
                                    width: parent.width
                                    y: Math.min(plot.at(0), plot.at(parent.value))
                                    height: Math.abs(plot.at(0) - plot.at(parent.value))
                                    radius: Math.min(5, width / 3, height / 2)
                                    color: chart.colors[parent.index]
                                }
                            }
                        }
                    }
                }
            }
            Repeater {
                model: chart.lines ? chart.series : []
                delegate: Shape {
                    required property var modelData
                    required property int index
                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: chart.colors[index]; strokeWidth: 2.5; fillColor: "transparent"
                        joinStyle: ShapePath.RoundJoin; capStyle: ShapePath.RoundCap
                        PathPolyline { path: modelData.values.map((v, i) => Qt.point(plot.leftSpace + (i + 0.5) * plot.slot, plot.at(v))) }
                    }
                    Rectangle {
                        visible: plot.hovered >= 0 || modelData.values.length === 1
                        readonly property int at: Math.max(0, plot.hovered)
                        x: plot.leftSpace + (at + 0.5) * plot.slot - 5; y: plot.at(modelData.values[at] ?? 0) - 5
                        width: 10; height: 10; radius: 5; color: chart.colors[index]
                        border { width: 2; color: Theme.surface }
                    }
                }
            }
            ToolTip {
                visible: plot.hovered >= 0
                x: Math.max(0, Math.min(plot.width - width, plot.leftSpace + (plot.hovered + 0.5) * plot.slot - width / 2))
                y: 0
                text: plot.hovered < 0 ? "" : [chart.labels[plot.hovered]].concat(chart.series.map(s => (chart.series.length > 1 ? s.name + ": " : "") + (s.shown[plot.hovered] || "–"))).join("\n")
            }
        }
    }
}
