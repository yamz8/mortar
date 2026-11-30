import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A list edited like a spreadsheet: click a framed cell (or press Space on
// the selected row) to change it, Enter saves and moves down, Tab moves
// across, Esc puts the value back. Columns that pick something from a list
// ask the view to open its picker instead.
Item {
    id: dataTable

    // { key, title, width (0 fills), end (right-aligned), edit: "text" or
    // "pick", muted, strong }
    property var columns: []
    property var rows: []
    property string idKey: "id"
    property var selectedId: null
    // Whether the dataTable's keys (J, K, Space, Delete) are live.
    property bool active: true
    property var footerText: null
    property int rowHeight: 40

    // How cells read and edit, supplied by the view.
    property var cellText: function(row, key) { return String(row[key] ?? "") }
    property var cellColor: function(row, key) { return null }
    property var cellItalic: function(row, key) { return false }
    property var cellTip: function(row, key) { return "" }
    property var editText: function(row, key) { return String(row[key] ?? "") }
    property var canEdit: function(row, key) { const c = columnFor(key); return c !== null && c.edit !== undefined }
    // The cell Space edits on a row.
    property var primaryKey: function(row) { const c = columns.find(c => c.edit); return c ? c.key : "" }

    signal selected(var id)
    signal committed(var id, string key, string text)
    signal picked(var id, string key)
    signal removeRequested(var id)

    property var editId: null
    property string editKey: ""
    property string draft: ""
    readonly property bool editing: editId !== null

    readonly property real fixedWidth: columns.reduce((sum, c) => sum + c.width, 0)
    readonly property bool hasFill: columns.some(c => c.width === 0)
    // Wider than the pane when the fixed columns do not fit, so the cost
    // column scrolls into view instead of being clipped at the window's minimum.
    readonly property real tableWidth: Math.max(width, fixedWidth + (hasFill ? 120 : 0))
    readonly property real fillWidth: Math.max(120, tableWidth - fixedWidth)

    function widthOf(column) { return column.width > 0 ? column.width : fillWidth }
    function columnFor(key) { return columns.find(c => c.key === key) ?? null }
    function indexOf(id) { return rows.findIndex(r => r[idKey] === id) }

    function edit(id, key) {
        commit()
        const index = indexOf(id)
        if (index < 0) return
        reveal(index)
        selected(id)
        if (!canEdit(rows[index], key)) return
        if (columnFor(key).edit === "pick") {
            picked(id, key)
            return
        }
        editKey = key
        editId = id
    }
    function editSelected() {
        if (selectedId === null || indexOf(selectedId) < 0) {
            if (rows.length > 0) selected(rows[0][idKey])
            return
        }
        edit(selectedId, primaryKey(rows[indexOf(selectedId)]))
    }
    function commit() {
        if (!editing) return
        const id = editId, key = editKey, text = draft
        editId = null
        editKey = ""
        keyCatcher.forceActiveFocus()
        committed(id, key, text)
    }
    function cancel() {
        editId = null
        editKey = ""
        keyCatcher.forceActiveFocus()
    }
    // After a commit, move the editor down (or up) a row in the same column,
    // or across the row with Tab. Pickers are skipped, so Tab never opens a
    // popup by surprise.
    function moveEdit(rowStep, columnStep) {
        const id = editId, key = editKey
        commit()
        let index = indexOf(id)
        if (columnStep !== 0) {
            const keys = columns.map(c => c.key)
            let k = keys.indexOf(key)
            for (let tries = 0; tries < keys.length * Math.max(1, rows.length); ++tries) {
                k += columnStep
                if (k >= keys.length) { k = 0; index++ }
                if (k < 0) { k = keys.length - 1; index-- }
                if (index < 0 || index >= rows.length) return
                const c = columns[k]
                if (c.edit === "text" && canEdit(rows[index], c.key)) { edit(rows[index][idKey], c.key); return }
            }
            return
        }
        index += rowStep
        if (index >= 0 && index < rows.length) edit(rows[index][idKey], key)
    }
    function reveal(index) {
        const top = index * rowHeight, bottom = top + rowHeight
        if (top < flick.contentY) flick.contentY = top
        else if (bottom > flick.contentY + flick.height) flick.contentY = bottom - flick.height
    }
    function step(delta) {
        if (rows.length === 0) return
        let index = indexOf(selectedId)
        index = index < 0 ? (delta > 0 ? 0 : rows.length - 1) : Math.max(0, Math.min(rows.length - 1, index + delta))
        selected(rows[index][idKey])
    }

    onSelectedIdChanged: { const i = indexOf(selectedId); if (i >= 0) reveal(i) }

    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: dataTable.active && dataTable.visible && !win.typing && !win.modal; onActivated: dataTable.step(1) }
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: dataTable.active && dataTable.visible && !win.typing && !win.modal; onActivated: dataTable.step(-1) }
    Shortcut { sequences: ["Space", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: dataTable.active && dataTable.visible && !win.typing && !win.modal; onActivated: dataTable.editSelected() }
    Shortcut { sequences: [StandardKey.Delete, "Backspace"]; context: Qt.ApplicationShortcut; enabled: dataTable.active && dataTable.visible && !win.typing && !win.modal && dataTable.selectedId !== null && dataTable.indexOf(dataTable.selectedId) >= 0; onActivated: dataTable.removeRequested(dataTable.selectedId) }

    // Holds the keyboard between edits, so the window's shortcuts work.
    Item { id: keyCatcher; focus: true }

    Flickable {
        id: hscroll
        anchors.fill: parent
        contentWidth: dataTable.tableWidth
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

    ColumnLayout {
        width: dataTable.tableWidth
        height: hscroll.height
        spacing: 0

        // Column headings.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: win.panel
            Row {
                anchors.fill: parent
                Repeater {
                    model: dataTable.columns
                    delegate: Label {
                        required property var modelData
                        width: dataTable.widthOf(modelData)
                        height: 40
                        leftPadding: 10
                        rightPadding: 10
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: modelData.end ? Text.AlignRight : Text.AlignLeft
                        text: modelData.title
                        color: win.muted
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.line }
        }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: rowColumn.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar {}

            Column {
                id: rowColumn
                width: flick.width
                Repeater {
                    model: dataTable.rows
                    delegate: Rectangle {
                        id: rowItem
                        required property var modelData
                        required property int index
                        readonly property bool isSelected: dataTable.selectedId === modelData[dataTable.idKey]
                        objectName: "row" + index
                        width: rowColumn.width
                        height: dataTable.rowHeight
                        color: isSelected ? Qt.alpha(theme.accent, 0.12) : hover.hovered ? win.raised : "transparent"

                        HoverHandler { id: hover }
                        TapHandler {
                            onTapped: { dataTable.commit(); dataTable.selected(rowItem.modelData[dataTable.idKey]) }
                        }
                        Rectangle {
                            visible: rowItem.isSelected
                            width: 3
                            height: parent.height
                            color: theme.accent
                        }
                        Row {
                            anchors.fill: parent
                            Repeater {
                                model: dataTable.columns
                                delegate: TableCell {
                                    required property var modelData
                                    table: dataTable
                                    column: modelData
                                    row: rowItem.modelData
                                    width: dataTable.widthOf(modelData)
                                    height: rowItem.height
                                }
                            }
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.line }
                    }
                }
            }
        }

        // Totals along the bottom.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            visible: dataTable.footerText !== null && dataTable.rows.length > 0
            color: win.panel
            Rectangle { width: parent.width; height: 1; color: win.line }
            Row {
                anchors.fill: parent
                Repeater {
                    model: dataTable.columns
                    delegate: Label {
                        required property var modelData
                        width: dataTable.widthOf(modelData)
                        height: 42
                        leftPadding: 10
                        rightPadding: 10
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: modelData.end ? Text.AlignRight : Text.AlignLeft
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        text: { translator.language; return dataTable.footerText ? dataTable.footerText(modelData.key) : "" }
                    }
                }
            }
        }
    }
    }
}
