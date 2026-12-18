pragma Singleton
import QtQuick

// Design tokens. Documented in design/DESIGN.md, change both together.
QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.Dark
    property color accent: "#2F7CF6"

    readonly property bool reduced: Compositor.reduced
    readonly property color text: dark ? "#F5F6F8" : "#16181D"
    readonly property color textSecondary: dark ? "#A6F5F6F8" : "#A616181D"
    readonly property color glass: reduced ? (dark ? "#F7202329" : "#F7F3F5F9")
                                           : (dark ? "#8C1A1D23" : "#80F4F7FC")
    readonly property color glassThin: reduced ? glass : (dark ? "#661A1D23" : "#59F4F7FC")
    readonly property color rim: dark ? "#59FFFFFF" : "#D9FFFFFF"
    readonly property real shadow: dark ? 0.42 : 0.24

    readonly property int radiusS: 10
    readonly property int radiusM: 16
    readonly property int radiusL: 26

    readonly property int fast: 140
    readonly property int normal: 240
    readonly property real spring: 4.5
    readonly property real damping: 0.42
}
