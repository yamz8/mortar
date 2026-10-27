import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Picks an item or assembly from the price book: type to narrow the list,
// ↑ ↓ to move, Enter to choose.
Popup {
    id: popup
    objectName: "sourcePopup"
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    padding: 20
    width: Math.min(parent.width - 48, 640)
    height: Math.min(parent.height - 48, 560)
    background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.line }

    property string heading
    property bool itemsOnly: false
    property bool clearable: false
    property var onChosen: null
    readonly property var entries: { backend.items; backend.assemblies; return backend.sources(filter.text, itemsOnly) }

    function choose(headingText, onlyItems, canClear, callback) {
        heading = headingText
        itemsOnly = onlyItems
        clearable = canClear
        onChosen = callback
        filter.text = ""
        list.currentIndex = 0
        open()
        filter.forceActiveFocus()
    }
    function pick(source) {
        const callback = onChosen
        close()
        if (callback) callback(source)
    }

    contentItem: ColumnLayout {
        spacing: 12
        Label {
            Layout.fillWidth: true
            text: popup.heading
            font.pixelSize: 18
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        TextField {
            id: filter
            objectName: "sourceFilter"
            Layout.fillWidth: true
            placeholderText: win.label(filter, popup.itemsOnly ? qsTr("Search items") : qsTr("Search assemblies and items"))
            onTextChanged: list.currentIndex = 0
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onReturnPressed: if (list.currentIndex >= 0 && list.count > 0) popup.pick(popup.entries[list.currentIndex].source)
            Keys.onEnterPressed: if (list.currentIndex >= 0 && list.count > 0) popup.pick(popup.entries[list.currentIndex].source)
        }
        ListView {
            id: list
            objectName: "sourceList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: popup.entries
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: entry
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 44
                highlighted: ListView.isCurrentItem
                onClicked: popup.pick(modelData.source)
                contentItem: RowLayout {
                    spacing: 10
                    Label {
                        text: entry.modelData.kind === "assembly" ? "▦" : "·"
                        color: entry.modelData.kind === "assembly" ? theme.accent : win.muted
                        Layout.preferredWidth: 14
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Label {
                        text: entry.modelData.code
                        color: win.muted
                        font.family: "monospace"
                        font.pixelSize: 12
                        Layout.preferredWidth: 86
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: entry.modelData.name !== "" ? entry.modelData.name : qsTr("Untitled")
                        elide: Text.ElideRight
                    }
                    Label {
                        text: entry.modelData.unit !== "" ? qsTr("%1 / %2").arg(win.money(entry.modelData.cost)).arg(entry.modelData.unit) : win.money(entry.modelData.cost)
                        color: win.muted
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                width: parent.width - 40
                visible: list.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: win.muted
                text: filter.text !== ""
                      ? qsTr("Nothing in the price book matches “%1”.").arg(filter.text)
                      : qsTr("The price book is empty. Add items on the Price items page (2).")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Button {
                visible: popup.clearable
                flat: true
                text: qsTr("Not priced")
                onClicked: popup.pick("")
            }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Cancel"); flat: true; onClicked: popup.close() }
        }
    }
}
