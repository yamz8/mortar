import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Assemblies on the left; what goes into the selected one on the right, so
// much of each item per unit of the assembly.
Item {
    id: view
    property alias table: table

    readonly property var current: backend.assemblies.find(a => a.assemblyId === backend.selectedAssembly) ?? null
    property alias componentTable: components
    // The assembly list keeps the keyboard until Right; then the items of
    // the selected assembly do, so a factor can be typed without the mouse.
    property bool editingComponents: false
    property int componentIndex: 0
    readonly property string watchedAssembly: backend.selectedAssembly
    onWatchedAssemblyChanged: editingComponents = false

    function enterComponents() {
        editingComponents = true
        // The chooser (or a field) may still hold the keyboard; take it so
        // Space edits the factor instead of typing into whatever was focused.
        Qt.callLater(() => components.forceActiveFocus())
    }
    function addComponent() {
        if (!current) return
        const id = current.assemblyId
        sourcePopup.choose(qsTr("Add to “%1”").arg(current.name), true, false, (source) => {
            backend.addComponent(id, source.split(":")[1])
            view.componentIndex = Math.max(0, (view.current ? view.current.components.length : 1) - 1)
            view.enterComponents()
        })
    }
    function removeAssembly(id) {
        const a = backend.assemblies.find(a => a.assemblyId === id)
        if (!a) return
        confirm.ask(qsTr("Remove %1?").arg(a.name || qsTr("this assembly")),
                    qsTr("Estimates priced with it keep the prices they were made with."),
                    qsTr("Remove"), true, () => backend.removeAssembly(id))
    }

    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: view.visible && !win.typing && !win.modal && view.current !== null; onActivated: view.addComponent() }
    Shortcut {
        sequence: "Right"
        context: Qt.ApplicationShortcut
        enabled: view.visible && !win.typing && !win.modal && !view.editingComponents && view.current !== null && view.current.components.length > 0
        onActivated: { view.componentIndex = 0; view.enterComponents() }
    }
    Shortcut {
        sequence: "Left"
        context: Qt.ApplicationShortcut
        enabled: view.visible && !win.typing && !win.modal && view.editingComponents && !components.editing
        onActivated: view.editingComponents = false
    }

    onEditingComponentsChanged: if (!editingComponents) components.cancel()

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
                text: qsTr("An assembly prices a whole wall, slab, or opening from one takeoff quantity. Each item's waste still applies.")
            }
            Button { objectName: "addAssembly"; flat: true; text: qsTr("Add assembly"); onClicked: { table.commit(); backend.addAssembly() } }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            visible: backend.assemblies.length > 0

            DataTable {
                id: table
                objectName: "assemblyTable"
                Layout.preferredWidth: Math.min(560, view.width * 0.45)
                Layout.fillHeight: true
                active: view.visible && !view.editingComponents
                idKey: "assemblyId"
                rows: backend.assemblies
                selectedId: backend.selectedAssembly
                columns: [
                    { key: "code", title: qsTr("Code"), width: 96, edit: "text" },
                    { key: "name", title: qsTr("Name"), width: 0, edit: "text" },
                    { key: "unit", title: qsTr("Unit"), width: 64, edit: "text" },
                    { key: "unitCost", title: qsTr("Per unit"), width: 112, end: true, strong: true },
                ]
                cellText: function(row, key) {
                    if (key === "unitCost") return win.money(row.unitCost)
                    if (key === "name" && row.name === "") return qsTr("Untitled assembly")
                    return String(row[key] ?? "")
                }
                cellColor: function(row, key) { return key === "name" && row.name === "" ? win.muted : null }
                primaryKey: function(row) { return "name" }
                onSelected: (id) => backend.selectAssembly(id)
                onCommitted: (id, key, text) => backend.setAssemblyField(id, key, text)
                onRemoveRequested: (id) => view.removeAssembly(id)
            }

            Rectangle { Layout.fillHeight: true; width: 1; color: win.line }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.preferredHeight: 52
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        text: view.current
                              ? (view.current.unit !== "" ? qsTr("Per %1 of %2").arg(view.current.unit).arg(view.current.name || qsTr("Untitled assembly"))
                                                          : view.current.name || qsTr("Untitled assembly"))
                              : ""
                    }
                    Button {
                        objectName: "addComponent"
                        flat: true
                        enabled: view.current !== null
                        text: qsTr("Add item (C)")
                        onClicked: view.addComponent()
                    }
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

                DataTable {
                    id: components
                    objectName: "componentTable"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: view.current !== null && view.current.components.length > 0
                    active: view.visible && view.editingComponents
                    idKey: "index"
                    rows: view.current ? view.current.components : []
                    selectedId: view.componentIndex
                    columns: [
                        { key: "item", title: qsTr("Item"), width: 0, edit: "pick" },
                        { key: "factor", title: qsTr("Quantity"), width: 96, end: true, edit: "text" },
                        { key: "unit", title: qsTr("Unit"), width: 70, muted: true },
                        { key: "waste", title: qsTr("Waste"), width: 76, end: true, muted: true },
                        { key: "cost", title: qsTr("Cost"), width: 112, end: true },
                        { key: "remove", title: "", width: 44, edit: "pick" },
                    ]
                    cellText: function(row, key) {
                        switch (key) {
                        case "item": return row.missing ? qsTr("Item missing from the price book") : (row.code !== "" ? row.code + "  " : "") + row.description
                        case "factor": return win.quantity(row.factor)
                        case "waste": return win.percent(row.waste)
                        case "cost": return win.money(row.cost)
                        case "remove": return "×"
                        }
                        return String(row[key] ?? "")
                    }
                    cellColor: function(row, key) {
                        if (key === "item" && row.missing) return theme.danger
                        if (key === "remove") return win.muted
                        return null
                    }
                    cellTip: function(row, key) { return key === "remove" ? qsTr("Take the item out of the assembly") : "" }
                    editText: function(row, key) { return String(Math.round(row.factor * 10000) / 10000).replace(".", Qt.locale().decimalPoint) }
                    primaryKey: function(row) { return "factor" }
                    footerText: function(key) {
                        if (key === "item") return qsTr("Per unit, before waste")
                        if (key === "cost") return view.current ? win.money(view.current.unitCost) : ""
                        return ""
                    }
                    onSelected: (index) => view.componentIndex = index
                    onCommitted: (index, key, text) => backend.setComponentFactor(view.current.assemblyId, index, text)
                    onPicked: (index, key) => {
                        const id = view.current.assemblyId
                        if (key === "remove") backend.removeComponent(id, index)
                        else sourcePopup.choose(qsTr("Replace with"), true, false, (source) => backend.setComponentItem(id, index, source.split(":")[1]))
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: !components.visible
                    Label {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 64, 380)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        color: win.muted
                        text: backend.items.length === 0
                              ? qsTr("Add items to the price book first; assemblies are made of them.")
                              : qsTr("Add the items that go into one unit of this assembly, like 2 SF of drywall and 0.75 LF of stud per LF of wall.")
                    }
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: backend.assemblies.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 64, 480)
                spacing: 16
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("No assemblies yet")
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: win.muted
                    text: qsTr("Make a wall type, footing, or door opening once from price book items, and price takeoff lines with it in every estimate.")
                }
                AccentButton { Layout.alignment: Qt.AlignHCenter; text: qsTr("Add assembly"); onClicked: backend.addAssembly() }
            }
        }
    }

    Connections {
        target: backend
        function onAssemblyAdded(id) { table.edit(id, "name") }
    }
}
