pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Rask.Controls
import Rask.Platform

import Kode.Sdk
import KodePlugins.CMake

// Build Output, a panel page: what the window's project ran and each line it
// wrote, errors in red and warnings in orange, a row each (only those in view
// laid out). The text selects as in a text field: a drag over words and lines,
// double-click a word, triple-click a line, ⇧click extends, ⌘A; ⌘C or the
// right click's menu copies the selection. A click on a line with a place
// opens it. Follows the newest while scrolled to the end.
FocusScope {
    id: page

    // The window's, from Kode.
    property url folder

    readonly property Project project: Projects.at(page.folder)
    readonly property OutputLines output: page.project?.output ?? null
    // The selection's characters, from the anchor to the current one (-1: none).
    property int anchorLine: -1
    property int anchorCol: 0
    property int currentLine: -1
    property int currentCol: 0

    readonly property bool hasSelection: page.anchorLine >= 0 && (page.anchorLine !== page.currentLine || page.anchorCol !== page.currentCol)
    readonly property int selFirstLine: page.hasSelection ? Math.min(page.anchorLine, page.currentLine) : 0
    readonly property int selLastLine: page.hasSelection ? Math.max(page.anchorLine, page.currentLine) : 0
    readonly property int selFirstCol: page.hasSelection ? page.firstCol() : 0
    readonly property int selLastCol: page.hasSelection ? page.lastCol() : 0

    function firstCol(): int {
        return page.anchorLine === page.currentLine ? Math.min(page.anchorCol, page.currentCol) : page.anchorLine < page.currentLine ? page.anchorCol : page.currentCol;
    }
    function lastCol(): int {
        return page.anchorLine === page.currentLine ? Math.max(page.anchorCol, page.currentCol) : page.anchorLine > page.currentLine ? page.anchorCol : page.currentCol;
    }
    function lineLength(row: int): int {
        return page.output?.text(row, row).length ?? 0;
    }
    function selectNone() {
        page.anchorLine = -1;
        page.currentLine = -1;
        page.anchorCol = 0;
        page.currentCol = 0;
    }
    function selectAll() {
        const count = page.output?.count ?? 0;
        if (count === 0)
            return;
        page.anchorLine = 0;
        page.anchorCol = 0;
        page.currentLine = count - 1;
        page.currentCol = page.lineLength(count - 1);
    }
    function copy() {
        if (page.hasSelection)
            page.output?.copyRange(page.selFirstLine, page.selFirstCol, page.selLastLine, page.selLastCol);
    }
    // The characters of a row's [from, to) the selection covers, -1: none.
    function selRange(row: int, from: int, to: int): var {
        if (!page.hasSelection || row < page.selFirstLine || row > page.selLastLine)
            return [-1, -1];
        const start = row === page.selFirstLine ? page.selFirstCol : 0;
        const end = row === page.selLastLine ? page.selLastCol : page.lineLength(row);
        return [Math.max(from, start), Math.min(to, end)];
    }
    function wordAt(row: int, col: int): var {
        const text = page.output?.text(row, row) ?? "";
        const size = page.lineLength(row);
        const isWord = c => c !== " " && c !== "";
        let start = col;
        let end = col;
        while (start > 0 && isWord(text[start - 1]))
            --start;
        while (end < size && isWord(text[end]))
            ++end;
        return [start, end];
    }
    // The character at a point of the list: its row and its column in it.
    function positionAt(x: real, y: real): var {
        const output = page.output;
        const count = output?.count ?? 0;
        if (count === 0)
            return [-1, 0];
        let row = list.indexAt(10, list.contentY + y);
        if (row < 0)
            row = y < 0 ? 0 : count - 1;
        const item = list.itemAtIndex(row);
        const rows = output.visualRows(row, list.width);
        const local = item ? (list.contentY + y) - item.y : 0;
        const visual = Math.max(0, Math.min(rows.length - 1, Math.floor(local / output.lineHeight)));
        const from = rows[visual].from;
        const col = Math.max(from, Math.min(rows[visual].to, from + Math.floor(x / output.charWidth)));
        return [row, col];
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
        } else if (event.key === Qt.Key_Escape && page.hasSelection) {
            page.selectNone();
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

        delegate: Item {
            id: line

            required property int index
            required property string plain
            required property string rich
            required property color tint
            required property bool bold
            required property bool hasPlace

            // The visual rows of the line at the list's width, as character
            // ranges; each one laid out below, unwrapped, so a character sits
            // at a multiple of the font's advance.
            readonly property var rows: page.output.visualRows(line.index, ListView.view.width)
            readonly property real rowHeight: page.output.lineHeight

            width: ListView.view.width
            height: line.rows.length * line.rowHeight

            Repeater {
                model: line.rows

                delegate: Item {
                    id: row

                    required property var modelData
                    required property int index

                    readonly property int from: row.modelData.from
                    readonly property int to: row.modelData.to
                    readonly property var sel: page.selRange(line.index, row.from, row.to)

                    width: line.width
                    height: line.rowHeight
                    y: row.index * line.rowHeight

                    Rectangle {
                        visible: row.sel[1] > row.sel[0]
                        x: (row.sel[0] - row.from) * page.output.charWidth
                        width: (row.sel[1] - row.sel[0]) * page.output.charWidth
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        color: SystemColors.selectedTextBackground
                    }
                    Text {
                        textFormat: line.rich !== "" ? Text.RichText : Text.PlainText
                        text: line.rich !== "" ? page.output.richFor(line.index, row.from, row.to) : line.plain.slice(row.from, row.to)
                        font.family: page.output.fontFamily
                        font.pixelSize: page.output.fontPixelSize
                        font.bold: line.bold
                        color: line.tint.valid ? line.tint : SystemColors.secondaryLabel
                    }
                }
            }
        }

        // Over the view, not in its content (a Flickable's children go there): a drag
        // selects, not flicks; the wheel goes on to the list.
        MouseArea {
            id: mouse

            // A press's character: a click without moving opens its place.
            property int pressedLine: -1
            property real pressX: 0
            property real pressY: 0
            property bool dragged: false
            // The presses soon after one another: the second selects the word,
            // the third the line, and none of them opens a place.
            property int clicks: 0
            property real lastPress: 0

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
                const pos = page.positionAt(event.x, event.y);
                if (event.button === Qt.RightButton) {
                    if (pos[0] >= 0 && (!page.hasSelection || pos[0] < page.selFirstLine || pos[0] > page.selLastLine)) {
                        page.anchorLine = pos[0];
                        page.anchorCol = pos[1];
                        page.currentLine = pos[0];
                        page.currentCol = pos[1];
                    }
                    menuLoader.active = true;
                    return;
                }
                mouse.pressedLine = pos[0];
                mouse.pressX = event.x;
                mouse.pressY = event.y;
                mouse.dragged = false;
                const now = Date.now();
                mouse.clicks = now - mouse.lastPress < 300 ? mouse.clicks + 1 : 1;
                mouse.lastPress = now;
                if ((event.modifiers & Qt.ShiftModifier) && page.anchorLine >= 0) {
                    page.currentLine = pos[0];
                    page.currentCol = pos[1];
                    return;
                }
                if (mouse.clicks === 2) {
                    const word = page.wordAt(pos[0], pos[1]);
                    page.anchorLine = pos[0];
                    page.anchorCol = word[0];
                    page.currentLine = pos[0];
                    page.currentCol = word[1];
                } else if (mouse.clicks === 3) {
                    page.anchorLine = pos[0];
                    page.anchorCol = 0;
                    page.currentLine = pos[0];
                    page.currentCol = page.lineLength(pos[0]);
                } else {
                    page.anchorLine = pos[0];
                    page.anchorCol = pos[1];
                    page.currentLine = pos[0];
                    page.currentCol = pos[1];
                }
            }
            onPositionChanged: event => {
                if (!mouse.pressed || mouse.pressedButtons !== Qt.LeftButton)
                    return;
                const pos = page.positionAt(event.x, event.y);
                mouse.dragged = mouse.dragged || Math.abs(event.x - mouse.pressX) >= 3 || Math.abs(event.y - mouse.pressY) >= 3;
                if (pos[0] < 0)
                    return;
                page.currentLine = pos[0];
                page.currentCol = pos[1];
                // Past an edge: scrolled along.
                if (event.y < 0)
                    list.contentY = Math.max(0, list.contentY - 20);
                else if (event.y > list.height)
                    list.contentY = Math.min(list.contentHeight - list.height, list.contentY + 20);
            }
            onReleased: event => {
                if (event.button !== Qt.LeftButton || mouse.dragged || (event.modifiers & Qt.ShiftModifier) || mouse.clicks !== 1)
                    return;
                const place = page.output?.placeAt(mouse.pressedLine) ?? {};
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
            const gone = last - first + 1;
            if (page.anchorLine < gone || page.currentLine < gone) {
                page.selectNone();
                return;
            }
            page.anchorLine -= gone;
            page.currentLine -= gone;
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
                enabled: page.hasSelection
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
