pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Rask.Controls
import Rask.Platform

import Kode.Sdk
import KodePlugins.CMake

// Build Output, a panel page: what the window's project ran and each line it
// wrote, errors in red and warnings in orange, a row each (only those in view
// laid out). Lines are selected whole: a drag or ⇧click, ⌘A; ⌘C or the right
// click's menu copies them. A click on a line with a place opens it. Follows
// the newest while scrolled to the end.
FocusScope {
    id: page

    // The window's, from Kode.
    property url folder

    readonly property Project project: Projects.at(page.folder)
    readonly property OutputLines output: page.project?.output ?? null
    // The rows selected, from the anchor to the current one (-1: none).
    property int anchorRow: -1
    property int currentRow: -1
    readonly property int firstSelected: Math.min(page.anchorRow, page.currentRow)
    readonly property int lastSelected: Math.max(page.anchorRow, page.currentRow)

    function selectNone() {
        page.anchorRow = -1;
        page.currentRow = -1;
    }
    function selectAll() {
        if ((page.output?.count ?? 0) === 0)
            return;
        page.anchorRow = 0;
        page.currentRow = page.output.count - 1;
    }
    function copy() {
        if (page.anchorRow >= 0)
            page.output?.copy(page.anchorRow, page.currentRow);
    }
    function rowAt(y: real): int {
        const row = list.indexAt(10, list.contentY + y);
        if (row >= 0)
            return row;
        return y < 0 ? 0 : list.count - 1;
    }

    onOutputChanged: {
        page.selectNone();
        page.output?.flush();
    }

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Copy)) {
            page.copy();
            event.accepted = true;
        } else if (event.matches(StandardKey.SelectAll)) {
            page.selectAll();
            event.accepted = true;
        }
    }

    ListView {
        id: list

        // At the end before new lines: it follows.
        property bool following: true

        anchors.fill: parent
        anchors.margins: 6
        // The buttons' column.
        anchors.rightMargin: 34
        clip: true
        model: page.output
        boundsBehavior: Flickable.StopAtBounds
        // No reuseItems: a recycled delegate keeps the rows of the model it was
        // laid out for, so when the folder swaps the OutputLines the list would
        // stand over the new project's output with the previous project's rows.
        ScrollBar.vertical: OverlayScrollBar {}

        onMovementEnded: list.following = list.atYEnd

        delegate: Text {
            id: line

            required property int index
            required property string plain
            required property string rich
            required property color tint
            required property bool bold
            required property bool hasPlace

            readonly property bool selected: line.index >= page.firstSelected && line.index <= page.lastSelected && page.anchorRow >= 0

            width: ListView.view.width
            wrapMode: Text.Wrap
            textFormat: line.rich !== "" ? Text.RichText : Text.PlainText
            text: line.rich !== "" ? line.rich : line.plain
            font.family: "Menlo"
            font.pixelSize: 11
            font.bold: line.bold
            color: line.selected ? SystemColors.label : line.tint.valid ? line.tint : SystemColors.secondaryLabel

            Rectangle {
                z: -1
                anchors.fill: parent
                visible: line.selected
                color: SystemColors.selectedTextBackground
            }
        }

        // Over the view, not in its content (a Flickable's children go there): a drag
        // selects, not flicks; the wheel goes on to the list.
        MouseArea {
            id: mouse

            // A press's row: a click without moving opens its place.
            property int pressedRow: -1
            property bool dragged: false

            parent: list
            anchors.fill: parent
            preventStealing: true
            // The scroll bar's edge.
            anchors.rightMargin: 10
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            hoverEnabled: true
            cursorShape: page.output?.placeAt(list.indexAt(10, list.contentY + mouse.mouseY)).file !== undefined ? Qt.PointingHandCursor : Qt.ArrowCursor

            onPressed: event => {
                page.forceActiveFocus();
                const row = page.rowAt(event.y);
                if (event.button === Qt.RightButton) {
                    if (row < page.firstSelected || row > page.lastSelected || page.anchorRow < 0) {
                        page.anchorRow = row;
                        page.currentRow = row;
                    }
                    menuLoader.active = true;
                    return;
                }
                mouse.pressedRow = row;
                mouse.dragged = false;
                if ((event.modifiers & Qt.ShiftModifier) && page.anchorRow >= 0) {
                    page.currentRow = row;
                    return;
                }
                page.anchorRow = row;
                page.currentRow = row;
            }
            onPositionChanged: event => {
                if (!mouse.pressed || mouse.pressedButtons !== Qt.LeftButton)
                    return;
                const row = page.rowAt(event.y);
                mouse.dragged = mouse.dragged || row !== mouse.pressedRow;
                page.currentRow = row;
                // Past an edge: scrolled along.
                if (event.y < 0)
                    list.contentY = Math.max(0, list.contentY - 20);
                else if (event.y > list.height)
                    list.contentY = Math.min(list.contentHeight - list.height, list.contentY + 20);
            }
            onReleased: event => {
                if (event.button !== Qt.LeftButton || mouse.dragged || (event.modifiers & Qt.ShiftModifier))
                    return;
                const place = page.output?.placeAt(mouse.pressedRow) ?? {};
                if (place.file !== undefined)
                    Workspace.open(place.file, place.line, Math.max(place.column, 0));
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: (page.output?.count ?? 0) === 0
        text: qsTr("Nothing built yet: Tools > Build (⌘B).")
        color: SystemColors.secondaryLabel
    }

    Column {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 6
        spacing: 4

        BarButton {
            visible: (page.project?.task ?? "") !== "" || (page.project?.running ?? false)
            implicitWidth: 22
            implicitHeight: 22
            icon.name: "stop.fill"
            icon.width: 14
            icon.height: 14
            toolTip: qsTr("Stop")
            onClicked: page.project?.stop()
        }
        BarButton {
            visible: (page.output?.count ?? 0) > 0
            implicitWidth: 22
            implicitHeight: 22
            icon.name: "trash"
            icon.width: 14
            icon.height: 14
            toolTip: qsTr("Clear")
            onClicked: {
                page.selectNone();
                page.output?.clear();
            }
        }
    }

    Connections {
        target: page.output

        function onAppended() {
            if (list.following && !list.moving)
                Qt.callLater(list.positionViewAtEnd);
        }
        function onModelReset() {
            page.selectNone();
            list.following = true;
        }
        // The oldest rows leave: the selection moves with its lines.
        function onRowsRemoved(parent: var, first: int, last: int) {
            if (page.anchorRow < 0)
                return;
            const gone = last - first + 1;
            page.anchorRow = Math.max(0, page.anchorRow - gone);
            page.currentRow = Math.max(0, page.currentRow - gone);
        }
    }

    // Made when asked, gone when closed.
    Loader {
        id: menuLoader

        active: false
        sourceComponent: Menu {
            id: menu

            popupType: Popup.Native

            Component.onCompleted: Qt.callLater(menu.popup)
            onClosed: Qt.callLater(() => menuLoader.active = false)

            MenuItem {
                text: qsTr("Copy")
                enabled: page.anchorRow >= 0
                onTriggered: page.copy()
            }
            MenuItem {
                text: qsTr("Select All")
                onTriggered: page.selectAll()
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Clear")
                enabled: (page.output?.count ?? 0) > 0
                onTriggered: {
                    page.selectNone();
                    page.output?.clear();
                }
            }
        }
    }
}
