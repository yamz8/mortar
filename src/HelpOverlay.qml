import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Every shortcut, shown with ?.
Rectangle {
    id: overlay
    color: Qt.rgba(0, 0, 0, 0.72)

    readonly property var shortcuts: [
        ["1  2  3  4", qsTr("Estimate, price items, assemblies, allowances and alternates")],
        ["Space", qsTr("Edit the selected row")],
        ["Enter", qsTr("Save and move down")],
        ["Tab", qsTr("Save and move across")],
        ["Esc", qsTr("Put the value back, then deselect")],
        ["↑ ↓  J K", qsTr("Previous or next row")],
        ["A", qsTr("Add a line, item, assembly, or allowance")],
        ["Shift + A", qsTr("Add an alternate")],
        ["X", qsTr("Mark the selected alternate accepted or not")],
        ["P", qsTr("Price the selected line")],
        ["C", qsTr("Add an item to the assembly")],
        ["→", qsTr("Edit the selected assembly's items")],
        ["←", qsTr("Back to the assemblies")],
        ["Alt + ↑ ↓", qsTr("Move the line up or down")],
        ["Delete", qsTr("Delete the selected row")],
        ["I", qsTr("Import a Plumb takeoff")],
        ["U", qsTr("Update prices from the price book")],
        ["Ctrl + E", qsTr("Export the bid")],
        ["Ctrl + Shift + E", qsTr("Export the schedule of values")],
        ["Ctrl + ,", qsTr("Estimate details")],
        ["Ctrl + N", qsTr("New estimate")],
        ["Ctrl + O", qsTr("Open estimate")],
        ["Ctrl + Z", qsTr("Undo")],
        ["Ctrl + Shift + Z", qsTr("Redo")],
        ["?", qsTr("Show or hide this help")],
        ["Q", qsTr("Quit")],
    ]

    MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 600)
        height: Math.min(parent.height - 48, 720)
        color: win.panel
        radius: theme.radius
        border.color: win.line

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 24
            spacing: 14
            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentHeight: grid.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                GridLayout {
                    id: grid
                    width: parent.width
                    columns: 2
                    columnSpacing: 24
                    rowSpacing: 7
                    Repeater {
                        model: overlay.shortcuts.length * 2
                        delegate: Label {
                            required property int index
                            readonly property var entry: overlay.shortcuts[Math.floor(index / 2)]
                            Layout.fillWidth: index % 2 === 1
                            text: entry[index % 2]
                            color: index % 2 === 0 ? theme.accent : Material.foreground
                            font.family: index % 2 === 0 ? "monospace" : Qt.application.font.family
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
