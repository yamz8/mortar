import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The cost by CSI division, then the markups and the bid they add up to.
Rectangle {
    id: panel
    color: win.panel

    readonly property var s: backend.summary

    component Amount: RowLayout {
        property string label
        property real cents: 0
        property bool strong: false
        property bool faint: false
        Layout.fillWidth: true
        spacing: 8
        Label {
            Layout.fillWidth: true
            text: parent.label
            color: parent.faint ? win.muted : Material.foreground
            font.weight: parent.strong ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
        }
        Label {
            text: win.money(parent.cents)
            color: parent.faint ? win.muted : Material.foreground
            font.weight: parent.strong ? Font.DemiBold : Font.Normal
        }
    }

    // A markup percent, typed in place.
    component Markup: RowLayout {
        id: markup
        property string label
        property string field
        property real cents: 0
        Layout.fillWidth: true
        spacing: 8
        Label { text: markup.label; Layout.fillWidth: true; elide: Text.ElideRight }
        TextField {
            id: percentField
            objectName: markup.field + "Field"
            readonly property string saved: (backend.info[markup.field] ?? 0).toLocaleString(Qt.locale(), 'f', 2).replace(new RegExp("\\" + Qt.locale().decimalPoint + "?0+$"), "")
            Layout.preferredWidth: 52
            Layout.preferredHeight: 34
            topPadding: 0
            bottomPadding: 0
            verticalAlignment: TextInput.AlignVCenter
            horizontalAlignment: Text.AlignRight
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            text: saved
            onEditingFinished: {
                if (text.trim() !== saved) backend.setInfo(markup.field, text)
                text = Qt.binding(() => saved)
            }
            Keys.onEscapePressed: { text = saved; win.contentItem.forceActiveFocus() }
        }
        Label { text: Qt.locale().percent; color: win.muted }
        Label {
            Layout.preferredWidth: 96
            horizontalAlignment: Text.AlignRight
            text: win.money(markup.cents)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

        Label {
            text: qsTr("Cost by division")
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }

        ListView {
            id: divisionList
            objectName: "divisionList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 8
            model: panel.s.divisions ?? []
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                required property var modelData
                width: divisionList.width
                height: 38
                RowLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    spacing: 8
                    Label {
                        text: modelData.division !== "" ? modelData.division : "—"
                        color: theme.accent
                        font.family: "monospace"
                        Layout.preferredWidth: 22
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.name
                        elide: Text.ElideRight
                        color: modelData.division === "" ? theme.warning : Material.foreground
                    }
                    Label { text: win.money(modelData.cost) }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    x: 30
                    width: parent.width - 30
                    height: 3
                    radius: 1.5
                    color: "#26262d"
                    Rectangle {
                        height: parent.height
                        radius: 1.5
                        width: parent.width * Math.max(0, Math.min(1, modelData.share))
                        color: theme.accent
                        opacity: 0.8
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                width: parent.width
                visible: divisionList.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: win.muted
                text: qsTr("Priced lines add up here by their items' CSI divisions.")
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

        Amount { label: qsTr("Material"); cents: panel.s.material ?? 0; faint: true }
        Amount { label: qsTr("Waste included"); cents: panel.s.waste ?? 0; faint: true; visible: (panel.s.waste ?? 0) !== 0 }
        Amount { label: qsTr("Labor"); cents: panel.s.labor ?? 0; faint: true }
        Amount { label: qsTr("Equipment"); cents: panel.s.equipment ?? 0; faint: true }
        Amount { label: qsTr("Direct cost"); cents: panel.s.direct ?? 0; strong: true }
        Markup { label: qsTr("Overhead"); field: "overhead"; cents: panel.s.overhead ?? 0 }
        Markup { label: qsTr("Profit"); field: "profit"; cents: panel.s.profit ?? 0 }
        Amount { label: qsTr("Allowances"); cents: panel.s.allowances ?? 0; visible: (panel.s.allowances ?? 0) !== 0 }

        Rectangle { Layout.fillWidth: true; height: 1; color: win.line }

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Bid total")
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Label {
                objectName: "bidTotal"
                text: win.money(panel.s.total ?? 0)
                font.pixelSize: 22
                font.weight: Font.Bold
                color: theme.accent
            }
        }
        Amount {
            objectName: "contractTotal"
            label: qsTr("With accepted alternates")
            cents: panel.s.contract ?? 0
            faint: true
            visible: (panel.s.accepted ?? 0) !== 0
        }
        Label {
            Layout.fillWidth: true
            visible: (panel.s.unpriced ?? 0) > 0
            wrapMode: Text.Wrap
            color: theme.warning
            font.pixelSize: 12
            text: qsTr("%n lines are not priced and are not in the total.", "", panel.s.unpriced ?? 0)
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Button {
                objectName: "exportBid"
                Layout.fillWidth: true
                highlighted: true
                text: qsTr("Export bid")
                enabled: (panel.s.total ?? 0) > 0
                onClicked: backend.exportBid()
            }
            Button {
                objectName: "exportSov"
                Layout.fillWidth: true
                text: qsTr("Schedule of values")
                flat: false
                Material.background: win.raised
                enabled: (panel.s.total ?? 0) > 0
                onClicked: backend.exportScheduleOfValues()
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("One line per division, allowance, and accepted alternate, as a CSV Spire imports (Ctrl+Shift+E)")
            }
        }
    }
}
