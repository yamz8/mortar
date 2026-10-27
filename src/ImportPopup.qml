import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// What a Plumb takeoff would change, line by line, before anything does.
Popup {
    id: popup
    objectName: "importPopup"
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    closePolicy: Popup.CloseOnEscape
    padding: 22
    width: Math.min(parent.width - 48, 900)
    height: Math.min(parent.height - 48, 640)
    background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.line }

    readonly property var preview: backend.importPreview
    readonly property var rows: preview.rows ?? []
    readonly property int changing: (preview.updates ?? 0) + (preview.additions ?? 0)

    onClosed: if (backend.importPreview.rows !== undefined) backend.cancelImport()
    onOpened: importButton.forceActiveFocus()

    // Add, update, same.
    function actionName(action) { return [qsTr("Add"), qsTr("Update"), qsTr("Same")][action] ?? "" }
    function actionColor(action) { return [theme.success, theme.accent, win.muted][action] ?? win.muted }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            Layout.fillWidth: true
            text: qsTr("Import %1").arg(popup.preview.file ?? "")
            font.pixelSize: 20
            font.weight: Font.DemiBold
            elide: Text.ElideMiddle
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: win.muted
            text: {
                const p = popup.preview, parts = []
                if (p.additions) parts.push(qsTr("%n new lines", "", p.additions))
                if (p.updates) parts.push(qsTr("%n quantities updated", "", p.updates))
                if (p.unchanged) parts.push(qsTr("%n already up to date", "", p.unchanged))
                if (p.priced) parts.push(qsTr("%n priced from the price book", "", p.priced))
                return parts.join(" · ")
            }
        }
        Label {
            Layout.fillWidth: true
            visible: (popup.preview.warnings ?? []).length > 0
            wrapMode: Text.Wrap
            color: theme.warning
            text: (popup.preview.warnings ?? []).join("\n")
        }
        Label {
            Layout.fillWidth: true
            visible: (popup.preview.missing ?? []).length > 0
            wrapMode: Text.Wrap
            color: win.muted
            text: qsTr("Kept, but not in this takeoff: %1").arg((popup.preview.missing ?? []).join(", "))
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Label { Layout.preferredWidth: 70; text: "" }
            Label { Layout.fillWidth: true; text: qsTr("Takeoff item"); color: win.muted; font.pixelSize: 12 }
            Label { Layout.preferredWidth: 170; text: qsTr("Quantity"); color: win.muted; font.pixelSize: 12; horizontalAlignment: Text.AlignRight }
            Label { Layout.preferredWidth: 250; text: qsTr("Priced as"); color: win.muted; font.pixelSize: 12 }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: popup.rows
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                required property var modelData
                width: ListView.view.width
                height: 38
                RowLayout {
                    anchors.fill: parent
                    spacing: 10
                    Rectangle {
                        Layout.preferredWidth: 70
                        Layout.preferredHeight: 22
                        radius: Math.min(4, theme.radius)
                        color: Qt.alpha(popup.actionColor(modelData.action), 0.16)
                        Label {
                            anchors.centerIn: parent
                            text: popup.actionName(modelData.action)
                            color: popup.actionColor(modelData.action)
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.name + (modelData.unscaled ? "  ⚠" : "")
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.preferredWidth: 170
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideLeft
                        text: {
                            const now = (win.quantity(modelData.quantity) + " " + modelData.unit).trim()
                            return modelData.action === 1 ? win.quantity(modelData.previous) + " → " + now : now
                        }
                    }
                    Label {
                        Layout.preferredWidth: 250
                        elide: Text.ElideRight
                        text: modelData.sourceName !== "" ? modelData.sourceName : qsTr("Not priced")
                        color: modelData.sourceName !== "" ? Material.foreground : theme.warning
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#1c1c21" }
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button { text: qsTr("Cancel"); flat: true; onClicked: popup.close() }
            Button {
                id: importButton
                objectName: "applyImport"
                highlighted: true
                enabled: popup.changing > 0
                text: popup.changing > 0 ? qsTr("Import %n items", "", popup.changing) : qsTr("Nothing to import")
                Keys.onReturnPressed: clicked()
                onClicked: backend.applyImport()
            }
        }
    }
}
