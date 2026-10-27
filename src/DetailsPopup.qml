import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The estimate's details, as they head the bid, and its notes. Each field
// is saved when it is done being edited.
Popup {
    id: popup
    objectName: "detailsPopup"
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    padding: 24
    width: Math.min(parent.width - 48, 680)
    height: Math.min(parent.height - 48, implicitHeight)
    background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.line }

    readonly property var info: backend.info
    readonly property var fields: [
        { key: "name", label: qsTr("Project name"), wide: true },
        { key: "location", label: qsTr("Project address"), wide: true },
        { key: "client", label: qsTr("Bid to") },
        { key: "contractor", label: qsTr("Bid from") },
        { key: "estimator", label: qsTr("Prepared by") },
        { key: "currency", label: qsTr("Currency symbol") },
    ]

    function dateText(value) {
        return value && !isNaN(value) ? value.toLocaleDateString(Qt.locale(), Locale.ShortFormat) : ""
    }

    onOpened: fieldRepeater.itemAt(0).forceActiveFocus()

    contentItem: ColumnLayout {
        spacing: 14
        Label {
            text: qsTr("Estimate details")
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 12
            rowSpacing: 4
            Repeater {
                id: fieldRepeater
                model: popup.fields
                delegate: TextField {
                    id: field
                    required property var modelData
                    readonly property string saved: popup.info[modelData.key] ?? ""
                    Layout.fillWidth: true
                    Layout.columnSpan: modelData.wide ? 2 : 1
                    Layout.preferredWidth: 1
                    placeholderText: win.label(field, modelData.label)
                    text: saved
                    onEditingFinished: {
                        if (text.trim() !== saved) backend.setInfo(modelData.key, text)
                        text = Qt.binding(() => saved)
                    }
                }
            }
            TextField {
                id: dateField
                objectName: "bidDate"
                readonly property string saved: popup.dateText(popup.info.bidDate)
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                placeholderText: win.label(dateField, qsTr("Bid date"))
                text: saved
                onEditingFinished: {
                    const typed = text.trim()
                    if (typed !== saved) {
                        let date = Date.fromLocaleDateString(Qt.locale(), typed, Locale.ShortFormat)
                        if (isNaN(date)) date = new Date(typed)
                        if (typed === "") backend.setInfo("bidDate", "")
                        else if (isNaN(date)) backend.setInfo("bidDate", typed)
                        else backend.setInfo("bidDate", date)
                    }
                    text = Qt.binding(() => saved)
                }
            }
            Switch {
                objectName: "showMarkups"
                Layout.fillWidth: true
                text: qsTr("Show overhead and profit on the bid")
                checked: popup.info.showMarkups ?? false
                onToggled: backend.setInfo("showMarkups", checked)
            }
        }
        Label { text: qsTr("Inclusions, exclusions, and terms"); color: win.muted; font.pixelSize: 12 }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            TextArea {
                id: notes
                objectName: "notes"
                readonly property string saved: popup.info.notes ?? ""
                text: saved
                wrapMode: TextEdit.Wrap
                placeholderText: qsTr("Printed on the bid as written: what's included, what isn't, how long the price holds.")
                onActiveFocusChanged: if (!activeFocus && text !== saved) backend.setInfo("notes", text)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: backend.estimatePath
                color: win.muted
                elide: Text.ElideMiddle
                font.pixelSize: 12
            }
            Button {
                text: qsTr("Done")
                highlighted: true
                onClicked: {
                    if (notes.text !== notes.saved) backend.setInfo("notes", notes.text)
                    popup.forceActiveFocus()
                    popup.close()
                }
            }
        }
    }
}
