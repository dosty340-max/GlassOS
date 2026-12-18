import QtQuick
import QtQuick.Controls.impl

// A one-colour SVG, recoloured to fit the theme
ColorImage {
    property real size: 20
    width: size
    height: size
    sourceSize: Qt.size(size * Screen.devicePixelRatio, size * Screen.devicePixelRatio)
    color: Theme.text
}
