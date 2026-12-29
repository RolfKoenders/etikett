pragma Singleton
import QtQuick

// The theme as Etikett uses it. Only the background, foreground and accent are
// sure to go together, so the shades in between are mixed from those.
QtObject {
    readonly property color bg: theme.background
    readonly property color text: theme.foreground
    readonly property color dim: mix(theme.background, theme.foreground, 0.66)
    readonly property color line: mix(theme.background, theme.foreground, 0.17)
    readonly property color strong: mix(theme.background, theme.foreground, 0.38)
    readonly property color panel: mix(theme.background, theme.foreground, 0.035)
    readonly property color field: mix(theme.background, theme.foreground, 0.075)
    readonly property color hover: mix(theme.background, theme.foreground, 0.13)
    readonly property color accent: theme.accent
    readonly property color accentInk: theme.accentForeground
    readonly property color soft: mix(theme.background, theme.accent, 0.2)
    readonly property color good: theme.colors.green || "#9ece6a"
    readonly property color warn: theme.colors.yellow || "#e0af68"
    readonly property color bad: theme.colors.red || "#f7768e"

    readonly property int radius: theme.radius
    readonly property int corner: Math.min(4, theme.radius)
    readonly property string mono: "monospace"
    readonly property int small: 11
    readonly property int size: 13
    readonly property int control: 32

    function mix(a, b, t) {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1)
    }
    function hex(c) {
        return ("" + Qt.rgba(c.r, c.g, c.b, 1)).replace("#", "").slice(-6)
    }
    function mm(dots) {
        return (dots / 8).toLocaleString(Qt.locale(), "f", 1)
    }
}
