import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The price book's items, each with its cost per unit and the CSI division
// its code puts it in.
Item {
    id: view
    property alias table: table

    function removeItem(id) {
        const row = table.rows[table.indexOf(id)]
        if (!row) return
        const uses = backend.itemUses(id)
        if (uses === 0) { backend.removeItem(id); return }
        confirm.ask(qsTr("Remove %1?").arg(row.description || qsTr("this item")),
                    qsTr("It is used in %n assemblies, which will no longer include it. Estimates keep the prices they were made with.", "", uses),
                    qsTr("Remove"), true, () => backend.removeItem(id))
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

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
                text: qsTr("Costs are per unit. Waste is added to the material only. The code's first two digits are the CSI division.")
            }
            Button { flat: true; text: qsTr("Import price list"); onClicked: { table.commit(); backend.importPriceList() } }
            Button { objectName: "addItem"; flat: true; text: qsTr("Add item"); onClicked: { table.commit(); backend.addItem() } }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

        DataTable {
            id: table
            objectName: "itemTable"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: backend.items.length > 0
            active: view.visible
            idKey: "itemId"
            rows: backend.items
            selectedId: backend.selectedItem
            columns: [
                { key: "code", title: qsTr("Code"), width: 104, edit: "text" },
                { key: "description", title: qsTr("Description"), width: 0, edit: "text" },
                { key: "unit", title: qsTr("Unit"), width: 70, edit: "text" },
                { key: "material", title: qsTr("Material"), width: 108, end: true, edit: "text" },
                { key: "labor", title: qsTr("Labor"), width: 108, end: true, edit: "text" },
                { key: "equipment", title: qsTr("Equipment"), width: 108, end: true, edit: "text" },
                { key: "waste", title: qsTr("Waste"), width: 80, end: true, edit: "text" },
                { key: "unitCost", title: qsTr("Unit cost"), width: 112, end: true, strong: true },
                { key: "division", title: qsTr("Division"), width: 200, muted: true },
            ]
            cellText: function(row, key) {
                switch (key) {
                case "description": return row.description !== "" ? row.description : qsTr("Untitled item")
                case "material": case "labor": case "equipment": case "unitCost": return win.money(row[key])
                case "waste": return win.percent(row.waste)
                case "division": return row.division !== "" ? row.division + " " + row.divisionName : qsTr("No code")
                }
                return String(row[key] ?? "")
            }
            cellColor: function(row, key) {
                if (key === "description" && row.description === "") return win.muted
                if ((key === "material" || key === "labor" || key === "equipment" || key === "waste") && row[key] === 0) return win.muted
                if (key === "division" && row.division === "") return theme.warning
                return null
            }
            cellItalic: function(row, key) { return key === "description" && row.description === "" }
            editText: function(row, key) {
                const plain = (value, decimals) => String(Math.round(value * Math.pow(10, decimals)) / Math.pow(10, decimals)).replace(".", Qt.locale().decimalPoint)
                switch (key) {
                case "material": case "labor": case "equipment": return plain(row[key] / 100, 2)
                case "waste": return plain(row.waste, 3)
                }
                return String(row[key] ?? "")
            }
            primaryKey: function(row) { return "description" }
            onSelected: (id) => backend.selectItem(id)
            onCommitted: (id, key, text) => backend.setItemField(id, key, text)
            onRemoveRequested: (id) => view.removeItem(id)
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: backend.items.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 64, 500)
                spacing: 16
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("The price book is empty")
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: win.muted
                    text: qsTr("Add the things you price: drywall by the square foot, studs by the linear foot, doors each, with material, labor, and equipment costs. Or import them from a spreadsheet with Code, Description, Unit, Material, Labor, Equipment, and Waste columns.")
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 12
                    Button { highlighted: true; text: qsTr("Add item"); onClicked: backend.addItem() }
                    Button { text: qsTr("Import price list"); onClicked: backend.importPriceList() }
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: win.muted
                    font.pixelSize: 12
                    text: backend.priceBookPath
                }
            }
        }
    }

    Connections {
        target: backend
        function onItemAdded(id) { table.edit(id, "description") }
    }
}
