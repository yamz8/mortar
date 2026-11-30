import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1440
    height: 880
    minimumWidth: 1120
    minimumHeight: 600
    visible: true
    title: backend.isOpen ? (backend.info.name || qsTr("Estimate")) + " — Mortar" : "Mortar"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    Material.roundedScale: theme.radius

    readonly property color panel: theme.light ? theme.colors.lighter_background : theme.colors.dark_background
    readonly property color raised: theme.colors.lighter_background
    readonly property color line: theme.colors.selection
    readonly property color muted: theme.colors.muted
    property bool helpVisible: false
    // 0 is the estimate, 1 the price items, 2 the assemblies, 3 the
    // allowances and alternates.
    property int page: 0
    property bool quitting: false
    // Single-key shortcuts stand aside while a text field has the keyboard.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.hasOwnProperty("cursorPosition")
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool modal: detailsPopup.opened || importPopup.opened || confirm.opened || sourcePopup.opened
    readonly property var currentTable: [estimateView.table, itemsView.table, assembliesView.table, extrasView.table][page]

    // Formatting goes through the backend; reading translator.language makes
    // every amount re-render when the language changes.
    function money(cents) { translator.language; backend.info; return backend.money(cents) }
    function percent(value) { translator.language; return backend.percent(value) }
    function quantity(value) { translator.language; return backend.quantity(value) }
    // Material's outlined fields leave the gap for a floating label on the
    // left even in right-to-left languages, so there the label only shows
    // while the field is empty and idle.
    function label(field, text) {
        return rtl && (field.activeFocus || field.text.length > 0) ? "" : text
    }
    function showPage(index) {
        currentTable.commit()
        page = index
    }
    function add() {
        currentTable.commit()
        if (page === 0) backend.addLine()
        else if (page === 1) backend.addItem()
        else if (page === 2) backend.addAssembly()
        else extrasView.addAllowance()
    }
    // The bid on screen is the one that went out, or the person says so.
    function quit() {
        currentTable.commit()
        if (!backend.unexported) { quitting = true; Qt.quit(); return }
        confirm.ask(qsTr("Quit without exporting?"),
                    qsTr("The estimate is saved, but the bid changed since it was last exported."),
                    qsTr("Quit"), false, () => { win.quitting = true; Qt.quit() })
    }

    onClosing: (close) => {
        if (!quitting && backend.unexported) {
            close.accepted = false
            quit()
        }
    }

    Shortcut { sequences: ["?", "Shift+?"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: win.quit() }
    Shortcut { sequences: [StandardKey.New]; context: Qt.ApplicationShortcut; onActivated: { win.currentTable.commit(); backend.newEstimate() } }
    Shortcut { sequences: [StandardKey.Open]; context: Qt.ApplicationShortcut; onActivated: { win.currentTable.commit(); backend.openEstimate() } }
    Shortcut { sequence: "Ctrl+,"; context: Qt.ApplicationShortcut; enabled: backend.isOpen && !win.modal; onActivated: { win.currentTable.commit(); detailsPopup.open() } }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; enabled: backend.isOpen && !win.modal; onActivated: { win.currentTable.commit(); backend.exportBid() } }
    Shortcut { sequence: "Ctrl+Shift+E"; context: Qt.ApplicationShortcut; enabled: backend.isOpen && !win.modal; onActivated: { win.currentTable.commit(); backend.exportScheduleOfValues() } }
    Shortcut { sequence: "I"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal && backend.isOpen; onActivated: { win.showPage(0); backend.importTakeoff() } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal && backend.staleCount > 0; onActivated: backend.refreshPrices() }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal && ((win.page === 1 || win.page === 2) || backend.isOpen); onActivated: win.add() }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: win.showPage(0) }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: win.showPage(1) }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: win.showPage(2) }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: win.showPage(3) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: backend.undo() }
    // Listed by hand: StandardKey.Redo already holds Ctrl+Shift+Z on Linux,
    // and the same key twice makes the shortcut ambiguous, so it never fires.
    Shortcut { sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.modal; onActivated: backend.redo() }
    // Popups close themselves on Escape, so the window's own Escape stands
    // aside while one is open.
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: !win.modal
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.page === 2 && assembliesView.componentTable.editing) assembliesView.componentTable.cancel()
            else if (win.currentTable.editing) win.currentTable.cancel()
            else if (win.typing) contentRoot.forceActiveFocus()
            else if (win.page === 2 && assembliesView.editingComponents) assembliesView.editingComponents = false
            else if (win.page === 0) backend.selectLine(0)
            else if (win.page === 1) backend.selectItem("")
            else if (win.page === 3) extrasView.selectedId = null
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        id: contentRoot
        objectName: "root"
        anchors.fill: parent
        focus: true
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top bar: the estimate, the pages, and the bid.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                color: win.panel

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 12
                    spacing: 10

                    ToolButton {
                        objectName: "detailsButton"
                        visible: backend.isOpen
                        contentItem: Label {
                            text: backend.info.name || qsTr("Untitled estimate")
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Layout.maximumWidth: 300
                        onClicked: { win.currentTable.commit(); detailsPopup.open() }
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Estimate details (Ctrl+,)")
                    }
                    Label {
                        visible: !backend.isOpen
                        text: "Mortar"
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                    }
                    Rectangle { width: 1; height: 24; color: win.line }
                    TabBar {
                        objectName: "tabs"
                        currentIndex: win.page
                        background: null
                        TabButton { text: qsTr("Estimate"); width: implicitWidth; onClicked: win.showPage(0) }
                        TabButton { objectName: "itemsTab"; text: qsTr("Price items"); width: implicitWidth; onClicked: win.showPage(1) }
                        TabButton { objectName: "assembliesTab"; text: qsTr("Assemblies"); width: implicitWidth; onClicked: win.showPage(2) }
                        TabButton { objectName: "extrasTab"; text: qsTr("Allowances and alternates"); width: implicitWidth; onClicked: win.showPage(3) }
                    }
                    Item { Layout.fillWidth: true }
                    Label {
                        visible: backend.isOpen && backend.lines.length > 0
                        text: qsTr("Bid %1").arg(win.money(backend.summary.total ?? 0))
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: theme.accent
                    }
                    ToolButton {
                        text: qsTr("Undo")
                        enabled: backend.canUndo
                        onClicked: { win.currentTable.commit(); backend.undo() }
                    }
                    ToolButton {
                        text: "?"
                        font.pixelSize: 16
                        onClicked: win.helpVisible = true
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.line }
            }

            // Errors are said plainly, in the window.
            Rectangle {
                objectName: "errorBar"
                Layout.fillWidth: true
                Layout.preferredHeight: errorText.implicitHeight + 20
                visible: backend.error !== ""
                color: Qt.alpha(theme.danger, 0.2)
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Label {
                        id: errorText
                        objectName: "errorText"
                        Layout.fillWidth: true
                        text: backend.error
                        wrapMode: Text.Wrap
                    }
                    ToolButton { text: "×"; font.pixelSize: 18; onClicked: backend.clearError() }
                }
            }
            Rectangle {
                objectName: "noticeBar"
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                visible: backend.notice !== ""
                color: Qt.alpha(theme.accent, 0.16)
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Label { Layout.fillWidth: true; text: backend.notice; elide: Text.ElideMiddle }
                    ToolButton { text: qsTr("View"); visible: backend.lastExport !== ""; onClicked: backend.openExport() }
                    ToolButton { text: "×"; font.pixelSize: 18; onClicked: backend.clearNotice() }
                }
                Timer { interval: 8000; running: backend.notice !== ""; onTriggered: backend.clearNotice() }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.page

                Item {
                    EstimateView {
                        id: estimateView
                        objectName: "estimateView"
                        anchors.fill: parent
                        visible: backend.isOpen
                    }

                    // No estimate open.
                    ColumnLayout {
                        anchors.centerIn: parent
                        visible: !backend.isOpen
                        spacing: 18
                        width: Math.min(parent.width - 64, 500)

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: "Mortar"
                            font.pixelSize: 34
                            font.weight: Font.DemiBold
                        }
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            color: win.muted
                            text: qsTr("Construction estimates. Import quantities from Plumb, price them from your price book and assemblies, add waste, overhead, and profit, and export the bid and a schedule of values for Spire.")
                        }
                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 12
                            AccentButton {
                                objectName: "newEstimate"
                                text: qsTr("New estimate")
                                onClicked: backend.newEstimate()
                            }
                            Button {
                                text: qsTr("Open estimate")
                                onClicked: backend.openEstimate()
                            }
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            color: win.muted
                            text: qsTr("Press ? for keyboard shortcuts")
                        }
                    }
                }
                ItemsView { id: itemsView; objectName: "itemsView" }
                AssembliesView { id: assembliesView; objectName: "assembliesView" }
                ExtrasView { id: extrasView; objectName: "extrasView" }
            }
        }

        DetailsPopup { id: detailsPopup }
        ImportPopup { id: importPopup }
        SourcePopup { id: sourcePopup }
        ConfirmPopup { id: confirm }

        HelpOverlay {
            anchors.fill: parent
            visible: win.helpVisible
        }
    }

    Connections {
        target: backend
        function onImportPreviewChanged() {
            if (backend.importPreview.rows !== undefined) importPopup.open()
            else importPopup.close()
        }
        function onLineAdded(id) { win.page = 0 }
        function onItemAdded(id) { win.page = 1 }
        function onAssemblyAdded(id) { win.page = 2 }
        function onAllowanceAdded(id) { win.page = 3 }
        function onAlternateAdded(id) { win.page = 3 }
    }
}
