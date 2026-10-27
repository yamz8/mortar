import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// One cell of a DataTable: its value, or a field to type a new one while it
// is being edited.
Item {
    id: cell

    property var table
    property var column
    property var row

    readonly property string key: column.key
    readonly property var rowId: row[table.idKey]
    readonly property bool editable: table.canEdit(row, key)
    readonly property bool editing: table.editId === rowId && table.editKey === key && table.editId !== null
    readonly property string display: { translator.language; return table.cellText(row, key) }
    readonly property var tint: table.cellColor(row, key)

    // Editable cells are lightly framed on hover, so it's clear what can be
    // typed in or chosen.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 4
        radius: Math.min(4, theme.radius)
        color: cell.editing ? win.raised : cellHover.hovered && cell.editable ? "#202027" : "transparent"
        border.color: cell.editing ? theme.accent : cellHover.hovered && cell.editable ? win.line : "transparent"
        border.width: 1
    }
    HoverHandler {
        id: cellHover
        cursorShape: !cell.editable ? Qt.ArrowCursor : cell.column.edit === "text" ? Qt.IBeamCursor : Qt.PointingHandCursor
    }
    // An exclusive grab, so the row's own tap (which selects and saves any
    // edit in progress) doesn't close the editor this one opens.
    TapHandler {
        enabled: cell.editable && !cell.editing
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: cell.table.edit(cell.rowId, cell.key)
    }

    Label {
        id: valueLabel
        visible: !cell.editing
        anchors.fill: parent
        leftPadding: 10
        rightPadding: 10
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: cell.column.end ? Text.AlignRight : Text.AlignLeft
        elide: Text.ElideRight
        textFormat: Text.PlainText
        font.pixelSize: 13
        font.italic: cell.table.cellItalic(cell.row, cell.key)
        font.weight: cell.column.strong ? Font.DemiBold : Font.Normal
        text: cell.display
        color: cell.tint ?? (cell.column.muted ? win.muted : Material.foreground)
    }

    Loader {
        anchors.fill: parent
        anchors.margins: 4
        active: cell.editing
        sourceComponent: TextField {
            objectName: "cellEditor"
            leftPadding: 6
            rightPadding: 6
            topPadding: 0
            bottomPadding: 0
            horizontalAlignment: cell.column.end ? Text.AlignRight : Text.AlignLeft
            verticalAlignment: Text.AlignVCenter
            selectByMouse: true
            background: null
            inputMethodHints: cell.column.end ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
            Component.onCompleted: {
                text = cell.table.editText(cell.row, cell.key)
                cell.table.draft = text
                forceActiveFocus()
                selectAll()
            }
            onTextChanged: if (cell.editing) cell.table.draft = text
            onAccepted: cell.table.moveEdit(1, 0)
            onActiveFocusChanged: if (!activeFocus && cell.editing) cell.table.commit()
            Keys.onEscapePressed: cell.table.cancel()
            Keys.onTabPressed: cell.table.moveEdit(0, 1)
            Keys.onBacktabPressed: cell.table.moveEdit(0, -1)
            Keys.onUpPressed: cell.table.moveEdit(-1, 0)
            Keys.onDownPressed: cell.table.moveEdit(1, 0)
        }
    }

    // A value cut short, or one with something to explain, shows on hover.
    ToolTip.visible: cellHover.hovered && !cell.editing && (valueLabel.truncated || cell.table.cellTip(cell.row, cell.key) !== "")
    ToolTip.delay: 500
    ToolTip.text: cell.table.cellTip(cell.row, cell.key) || cell.display
}
