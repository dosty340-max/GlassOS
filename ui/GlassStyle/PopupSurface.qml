import QtQuick
import QtQuick.Effects

// Background shared by menus, dialogs and drop-downs
Rectangle {
    radius: Theme.radiusM
    color: Theme.dark ? "#2A2E36" : "#FFFFFF"
    border { width: 1; color: Theme.separator }
    layer.enabled: true
    layer.effect: MultiEffect {
        shadowEnabled: true
        shadowColor: "#000000"
        shadowOpacity: Theme.dark ? 0.45 : 0.2
        shadowVerticalOffset: 8
        shadowBlur: 0.9
        blurMax: 32
        autoPaddingEnabled: true
    }
}
