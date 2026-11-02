import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Allowances, carried in the bid as fixed sums, and alternates, priced for
// the owner to take or leave, in one list: allowances first.
Item {
    id: view
    property alias table: table
    property var selectedId: null

    readonly property var rows: backend.allowances.map(a => Object.assign({ rowId: "l" + a.id, kind: "allowance" }, a))
                                .concat(backend.alternates.map(a => Object.assign({ rowId: "t" + a.id, kind: "alternate" }, a)))
    readonly property var selectedRow: rows.find(r => r.rowId === selectedId) ?? null

    function addAllowance() { table.commit(); backend.addAllowance() }
    function addAlternate() { table.commit(); backend.addAlternate() }
    function toggleAccepted(row) {
        if (row && row.kind === "alternate") backend.setAlternateField(row.id, "accepted", row.accepted ? "no" : "yes")
    }
    function remove(rowId) {
        const row = rows.find(r => r.rowId === rowId)
        if (!row) return
        const index = rows.indexOf(row)
        if (row.kind === "allowance") backend.removeAllowance(row.id)
        else backend.removeAlternate(row.id)
        const next = rows[Math.min(index, rows.length - 1)]
        selectedId = next ? next.rowId : null
    }

    Shortcut { sequence: "Shift+A"; context: Qt.ApplicationShortcut; enabled: view.visible && backend.isOpen && !win.typing && !win.modal; onActivated: view.addAlternate() }
    Shortcut { sequence: "X"; context: Qt.ApplicationShortcut; enabled: view.visible && !win.typing && !win.modal && view.selectedRow !== null && view.selectedRow.kind === "alternate"; onActivated: view.toggleAccepted(view.selectedRow) }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: backend.isOpen

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 12
            Layout.topMargin: 10
            Layout.bottomMargin: 10
            spacing: 8
            Label {
                Layout.fillWidth: true
                color: win.muted
                wrapMode: Text.Wrap
                text: qsTr("Allowances are in the bid, with no overhead or profit added. Alternates are listed under it for the owner to accept; accepted ones join the schedule of values.")
            }
            Button { objectName: "addAllowance"; flat: true; text: qsTr("Add allowance"); onClicked: view.addAllowance() }
            Button { objectName: "addAlternate"; flat: true; text: qsTr("Add alternate"); onClicked: view.addAlternate() }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

        DataTable {
            id: table
            objectName: "extrasTable"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: view.rows.length > 0
            active: view.visible
            idKey: "rowId"
            rows: view.rows
            selectedId: view.selectedId
            columns: [
                { key: "code", title: qsTr("No."), width: 72, muted: true },
                { key: "kind", title: qsTr("Kind"), width: 110, muted: true },
                { key: "description", title: qsTr("Description"), width: 0, edit: "text" },
                { key: "division", title: qsTr("Division"), width: 220, edit: "text" },
                { key: "amount", title: qsTr("Amount"), width: 150, end: true, edit: "text", strong: true },
                { key: "accepted", title: qsTr("Owner"), width: 130, edit: "pick" },
            ]
            canEdit: function(row, key) {
                if (key === "division") return row.kind === "allowance"
                if (key === "accepted") return row.kind === "alternate"
                return key === "description" || key === "amount"
            }
            cellText: function(row, key) {
                switch (key) {
                case "kind": return row.kind === "allowance" ? qsTr("Allowance") : qsTr("Alternate")
                case "description": return row.description !== "" ? row.description : qsTr("Untitled")
                case "division":
                    if (row.kind !== "allowance") return ""
                    return row.division !== "" ? row.division + " " + row.divisionName : qsTr("No division")
                case "amount":
                    if (row.kind === "alternate" && row.amount < 0) return qsTr("Deduct %1").arg(win.money(-row.amount))
                    if (row.kind === "alternate") return qsTr("Add %1").arg(win.money(row.amount))
                    return win.money(row.amount)
                case "accepted":
                    if (row.kind !== "alternate") return ""
                    return row.accepted ? qsTr("Accepted") : qsTr("Not accepted")
                }
                return String(row[key] ?? "")
            }
            cellColor: function(row, key) {
                if (key === "description" && row.description === "") return win.muted
                if (key === "division" && row.division === "") return win.muted
                if (key === "amount" && row.amount === 0) return win.muted
                if (key === "accepted") return row.accepted ? theme.accent : win.muted
                return null
            }
            cellItalic: function(row, key) { return key === "description" && row.description === "" }
            cellTip: function(row, key) { return key === "accepted" ? qsTr("Whether the owner took it (X)") : "" }
            editText: function(row, key) {
                if (key === "amount") return String(Math.round(row.amount) / 100).replace(".", Qt.locale().decimalPoint)
                return String(row[key] ?? "")
            }
            primaryKey: function(row) { return "description" }
            onSelected: (id) => view.selectedId = id
            onCommitted: (id, key, text) => {
                const row = view.rows.find(r => r.rowId === id)
                if (!row) return
                if (row.kind === "allowance") backend.setAllowanceField(row.id, key, text)
                else backend.setAlternateField(row.id, key, text)
            }
            onPicked: (id, key) => view.toggleAccepted(view.rows.find(r => r.rowId === id))
            onRemoveRequested: (id) => view.remove(id)
            footerText: function(key) {
                if (key === "description") return qsTr("Allowances in the bid")
                if (key === "amount") return win.money(backend.summary.allowances ?? 0)
                return ""
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: view.rows.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 64, 520)
                spacing: 16
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("No allowances or alternates")
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: win.muted
                    text: qsTr("Carry a sum for work not yet chosen, like a door hardware allowance, or price an alternate the owner can take, like solid-core doors or omitting a ceiling.")
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 12
                    Button { highlighted: true; text: qsTr("Add allowance"); onClicked: view.addAllowance() }
                    Button { text: qsTr("Add alternate"); onClicked: view.addAlternate() }
                }
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: !backend.isOpen
        color: win.muted
        text: qsTr("Open an estimate to add allowances and alternates.")
    }

    Connections {
        target: backend
        function onAllowanceAdded(id) { view.selectedId = "l" + id; Qt.callLater(() => table.edit("l" + id, "description")) }
        function onAlternateAdded(id) { view.selectedId = "t" + id; Qt.callLater(() => table.edit("t" + id, "description")) }
    }
}
