pragma Singleton
import QtQuick

// Design tokens for apps. Documented in design/DESIGN.md, change both together.
QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.Dark
    readonly property color text: dark ? "#F5F6F8" : "#16181D"
    readonly property color textSecondary: dark ? "#A6F5F6F8" : "#A616181D"
    readonly property color window: dark ? "#202329" : "#F3F5F9"
    readonly property color surface: dark ? "#2A2E36" : "#FFFFFF"
    readonly property color separator: dark ? "#1FFFFFFF" : "#1A000000"
    readonly property color hover: dark ? "#14FFFFFF" : "#0F000000"
    readonly property color pressed: dark ? "#29FFFFFF" : "#1F000000"
    readonly property color danger: dark ? "#FF6369" : "#E5484D"
    readonly property color success: dark ? "#4CC38A" : "#2E9E5B"
    readonly property color accent: "#2F7CF6"
    readonly property int radiusS: 10
    readonly property int radiusM: 16
    readonly property int radiusL: 26
    readonly property int fast: 140
    readonly property int normal: 240
    readonly property real spring: 4.5
    readonly property real damping: 0.42
}
