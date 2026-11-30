import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A highlighted button whose caption reads on the accent. Material colors
// that caption by its own rule and ignores Material.foreground, so a light
// accent would otherwise carry white text.
Button {
    id: button
    highlighted: true
    Material.roundedScale: theme.radius
    contentItem: Label {
        text: button.text
        font: button.font
        color: theme.accentForeground
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
