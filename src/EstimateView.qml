import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The estimate's lines, each measured or typed in and priced as an item or
// assembly from the price book, beside the cost by division and the bid.
Item {
    id: view
    property alias table: table

    function priceSelected() {
        if (backend.selectedLine > 0) table.edit(backend.selectedLine, "source")
    }

    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; enabled: view.visible && !win.typing && !win.modal && backend.selectedLine > 0; onActivated: view.priceSelected() }
    Shortcut { sequence: "Alt+Down"; context: Qt.ApplicationShortcut; enabled: view.visible && !win.typing && !win.modal && backend.selectedLine > 0; onActivated: backend.moveLine(backend.selectedLine, 1) }
    Shortcut { sequence: "Alt+Up"; context: Qt.ApplicationShortcut; enabled: view.visible && !win.typing && !win.modal && backend.selectedLine > 0; onActivated: backend.moveLine(backend.selectedLine, -1) }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 12
                Layout.topMargin: 10
                Layout.bottomMargin: 10
                spacing: 8
                Label {
                    objectName: "estimateHint"
                    Layout.fillWidth: true
                    color: win.muted
                    wrapMode: Text.Wrap
                    text: backend.summary.unpriced > 0
                          ? qsTr("%n lines are not priced. Select one and press P to price it from the price book.", "", backend.summary.unpriced)
                          : qsTr("Space edits the selected line, P prices it, Enter saves and moves down.")
                }
                Button { flat: true; text: qsTr("Import takeoff"); onClicked: { table.commit(); backend.importTakeoff() } }
                Button { objectName: "addLine"; flat: true; text: qsTr("Add line"); onClicked: { table.commit(); backend.addLine() } }
            }

            // An estimate priced before the price book changed says so.
            Rectangle {
                objectName: "staleBar"
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                visible: backend.staleCount > 0
                color: Qt.alpha(theme.warning, 0.14)
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: qsTr("%n price entries changed in the price book since this estimate was priced.", "", backend.staleCount)
                    }
                    Button { flat: true; text: qsTr("Update prices (U)"); onClicked: backend.refreshPrices() }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

            DataTable {
                id: table
                objectName: "lineTable"
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: backend.lines.length > 0
                active: view.visible
                idKey: "lineId"
                rows: backend.lines
                selectedId: backend.selectedLine
                columns: [
                    { key: "number", title: "#", width: 46, muted: true },
                    { key: "description", title: qsTr("Description"), width: 0, edit: "text" },
                    { key: "quantity", title: qsTr("Quantity"), width: 104, end: true, edit: "text" },
                    { key: "unit", title: qsTr("Unit"), width: 70, edit: "text" },
                    { key: "source", title: qsTr("Priced as"), width: 270, edit: "pick" },
                    { key: "waste", title: qsTr("Waste"), width: 84, end: true, edit: "text" },
                    { key: "unitCost", title: qsTr("Unit cost"), width: 110, end: true, muted: true },
                    { key: "cost", title: qsTr("Cost"), width: 126, end: true, strong: true },
                ]
                cellText: function(row, key) {
                    switch (key) {
                    case "number": return row.number.toLocaleString(Qt.locale(), 'f', 0)
                    case "description": return row.description !== "" ? row.description : qsTr("Untitled line")
                    case "quantity": return win.quantity(row.quantity)
                    case "source":
                        if (!row.priced) return row.source !== "" ? qsTr("Price entry missing") : qsTr("Not priced")
                        return (row.sourceKind === "assembly" ? "▦ " : "") + row.sourceName + (row.unitMismatch !== "" ? "  ⚠" : "")
                    case "waste":
                        if (row.waste >= 0) return win.percent(row.waste)
                        if (row.itemWaste >= 0) return win.percent(row.itemWaste)
                        return row.sourceKind === "assembly" ? qsTr("by item") : ""
                    case "unitCost": return row.priced && row.quantity > 0 ? win.money(row.unitCost) : ""
                    case "cost": return row.priced ? win.money(row.cost) : "—"
                    }
                    return String(row[key] ?? "")
                }
                cellColor: function(row, key) {
                    if (key === "source" && !row.priced) return theme.warning
                    if (key === "source" && row.unitMismatch !== "") return theme.warning
                    if (key === "waste" && row.waste < 0) return win.muted
                    if (key === "description" && row.description === "") return win.muted
                    if (key === "cost" && !row.priced) return win.muted
                    return null
                }
                cellItalic: function(row, key) { return key === "description" && row.description === "" }
                cellTip: function(row, key) {
                    if (key === "source" && row.unitMismatch !== "")
                        return qsTr("Priced per %1, but measured in %2. Check the quantity or the price entry.").arg(row.unitMismatch).arg(row.unit)
                    if (key === "waste" && row.waste < 0)
                        return qsTr("The item's own waste. Type a percent to set one for this line.")
                    return ""
                }
                editText: function(row, key) {
                    const plain = value => String(Math.round(value * 1000) / 1000).replace(".", Qt.locale().decimalPoint)
                    switch (key) {
                    case "quantity": return plain(row.quantity)
                    case "waste": return row.waste >= 0 ? plain(row.waste) : ""
                    }
                    return String(row[key] ?? "")
                }
                primaryKey: function(row) { return row.priced ? "quantity" : "source" }
                footerText: function(key) {
                    if (key === "description") return qsTr("Direct cost")
                    if (key === "cost") return win.money(backend.summary.direct)
                    return ""
                }
                onSelected: (id) => backend.selectLine(id)
                onCommitted: (id, key, text) => backend.setLineField(id, key, text)
                onPicked: (id, key) => {
                    const row = rows[indexOf(id)]
                    sourcePopup.choose(qsTr("Price “%1” as").arg(row.description || qsTr("Untitled line")), false, true,
                                       (source) => backend.setLineSource(id, source))
                }
                onRemoveRequested: (id) => backend.removeLine(id)
            }

            // An empty estimate.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: backend.lines.length === 0

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 64, 480)
                    spacing: 16
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("No lines yet")
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        color: win.muted
                        text: qsTr("Import the quantities from a Plumb takeoff, or add lines by hand, then price each one as an item or assembly from the price book.")
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 12
                        Button { highlighted: true; text: qsTr("Import takeoff"); onClicked: backend.importTakeoff() }
                        Button { text: qsTr("Add line"); onClicked: backend.addLine() }
                    }
                }
            }
        }

        Rectangle { Layout.fillHeight: true; width: 1; color: win.line }

        SummaryPanel {
            objectName: "summary"
            Layout.preferredWidth: 350
            Layout.fillHeight: true
        }
    }

    Connections {
        target: backend
        function onLineAdded(id) { table.edit(id, "description") }
    }
}
