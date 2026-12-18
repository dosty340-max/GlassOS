import QtQuick
import QtQuick.Templates as T

T.ApplicationWindow {
    color: Theme.window
    font { family: "Inter"; pixelSize: 13 }
    // Controls without a GlassStyle version fall back to Basic and follow this palette
    palette {
        window: Theme.window; windowText: Theme.text
        base: Theme.surface; text: Theme.text
        button: Theme.surface; buttonText: Theme.text
        highlight: Theme.accent; highlightedText: "#FFFFFF"
        mid: Theme.separator; dark: Theme.textSecondary; light: Theme.hover; midlight: Theme.pressed
        placeholderText: Theme.textSecondary
    }
}
