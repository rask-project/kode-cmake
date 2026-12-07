pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

import Kode.Sdk
import KodePlugins.CMake

// Tests, a panel page: the window's project's tests as ctest lists them, by
// group (GoogleTest's suite, else a label), each with how it went in the last
// run; a filter, Run All, Run Failed, a test's menu (Run, Go to Failure, Go to
// Definition, Copy Name), and the output of the failed test chosen.
Item {
    id: page

    // The window's, from Kode.
    property url folder
    // Wide (the bottom panel): the output beside the list, not under it.
    readonly property bool horizontal: page.width > page.height * 1.5

    readonly property Project project: Projects.at(page.folder)
    readonly property TestList tests: page.project?.tests ?? null
    readonly property bool busy: (page.project?.task ?? "") !== ""
    // The test chosen, by name: rows move as groups open and close.
    property string chosenName
    property int chosen: -1
    // The group a right click chose.
    property string menuGroup
    readonly property string chosenOutput: page.chosen >= 0 && page.tests ? page.tests.outputAt(page.chosen) : ""

    function open(place: var) {
        if (place.file !== undefined)
            Workspace.open(page.project.fileUrl(place.file), place.line, 0);
    }

    function statusIcon(status: int): string {
        switch (status) {
        case TestList.Queued:
            return "clock";
        case TestList.Passed:
            return "checkmark.circle.fill";
        case TestList.Failed:
            return "xmark.circle.fill";
        case TestList.Skipped:
            return "minus.circle";
        default:
            return "circle";
        }
    }

    function statusColor(status: int): color {
        switch (status) {
        case TestList.Passed:
            return "#34c759";
        case TestList.Failed:
            return "#ff3b30";
        default:
            return SystemColors.secondaryLabel;
        }
    }

    function choose(row: int) {
        page.chosenName = page.tests?.nameAt(row) ?? "";
        page.chosen = row;
    }

    onTestsChanged: page.choose(-1)

    Connections {
        target: page.tests

        function onModelReset() {
            page.chosen = page.tests.rowNamed(page.chosenName);
        }
        function onRowsInserted() {
            page.chosen = page.tests.rowNamed(page.chosenName);
        }
        function onRowsRemoved() {
            page.chosen = page.tests.rowNamed(page.chosenName);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            FilledTextField {
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                font.pixelSize: 12
                placeholderText: qsTr("Filter")
                text: page.tests?.filter ?? ""
                onTextEdited: {
                    if (page.tests)
                        page.tests.filter = text;
                }
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                checkable: true
                checked: page.tests?.failedOnly ?? false
                icon.name: "xmark.circle"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("Show Only the Failed Tests")
                onToggled: {
                    if (page.tests)
                        page.tests.failedOnly = checked;
                }
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                enabled: !page.busy && (page.project?.currentConfigured ?? false)
                icon.name: "play.fill"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("Run All Tests (⌥⌘U)")
                onClicked: page.project?.runTests()
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                enabled: !page.busy && (page.tests?.failed ?? 0) > 0
                icon.name: "arrow.clockwise"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("Run the Failed Tests (⌥⇧⌘U)")
                onClicked: page.project?.runFailedTests()
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                visible: page.busy
                icon.name: "stop.fill"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("Stop")
                onClicked: page.project?.stop()
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                icon.name: "rectangle.compress.vertical"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("Collapse All")
                onClicked: page.tests?.collapseAll()
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                icon.name: "rectangle.expand.vertical"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("Expand All")
                onClicked: page.tests?.expandAll()
            }
            BarButton {
                implicitWidth: 24
                implicitHeight: 24
                enabled: !page.busy && !(page.tests?.listing ?? true)
                icon.name: "arrow.triangle.2.circlepath"
                icon.width: 14
                icon.height: 14
                toolTip: qsTr("List the Tests Again")
                onClicked: page.project?.listTests()
            }
        }

        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            font.pixelSize: 11
            color: SystemColors.secondaryLabel
            text: {
                const tests = page.tests;
                if (!tests)
                    return "";
                let parts = [qsTr("%n test(s)", "", tests.total)];
                if (tests.passed > 0)
                    parts.push(qsTr("%1 passed").arg(tests.passed));
                if (tests.failed > 0)
                    parts.push(qsTr("%1 failed").arg(tests.failed));
                if (tests.skipped > 0)
                    parts.push(qsTr("%1 skipped").arg(tests.skipped));
                if (tests.queued > 0)
                    parts.push(qsTr("%1 to run").arg(tests.queued));
                return parts.join(" · ");
            }
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            flow: page.horizontal ? GridLayout.LeftToRight : GridLayout.TopToBottom
            columnSpacing: 6
            rowSpacing: 6

            ListView {
                id: list

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 2
                Layout.preferredHeight: 2
                clip: true
                model: page.tests
                currentIndex: page.chosen
                boundsBehavior: Flickable.StopAtBounds
                reuseItems: true
                ScrollBar.vertical: OverlayScrollBar {}

                delegate: Rectangle {
                    id: row

                    required property int index
                    required property string name
                    required property string caseName
                    required property string group
                    required property int status
                    required property real seconds
                    required property bool isGroup
                    required property int count
                    required property int failedCount
                    required property bool expanded

                    width: ListView.view.width
                    height: row.isGroup ? 22 : 20
                    radius: 4
                    color: row.index === page.chosen && !row.isGroup ? SystemColors.unemphasizedSelectedTextBackground : "transparent"

                    IconImage {
                        id: chevron

                        anchors.left: parent.left
                        anchors.leftMargin: 2
                        anchors.verticalCenter: parent.verticalCenter
                        visible: row.isGroup
                        name: row.expanded ? "chevron.down" : "chevron.right"
                        sourceSize.width: 9
                        sourceSize.height: 9
                        color: SystemColors.secondaryLabel
                    }
                    IconImage {
                        id: icon

                        anchors.left: parent.left
                        anchors.leftMargin: row.isGroup ? 16 : row.group !== "" ? 28 : 4
                        anchors.verticalCenter: parent.verticalCenter
                        name: page.statusIcon(row.status)
                        sourceSize.width: 12
                        sourceSize.height: 12
                        color: page.statusColor(row.status)
                    }
                    Label {
                        anchors.left: icon.right
                        anchors.leftMargin: 6
                        anchors.right: trailing.left
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.caseName
                        elide: Text.ElideMiddle
                        font.pixelSize: row.isGroup ? 11 : 12
                        font.weight: row.isGroup ? Font.DemiBold : Font.Normal
                        color: row.isGroup ? SystemColors.secondaryLabel : SystemColors.label
                    }
                    Row {
                        id: trailing

                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6

                        BarButton {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: row.isGroup && rowHover.hovered && !page.busy
                            implicitWidth: 18
                            implicitHeight: 18
                            icon.name: "play.fill"
                            icon.width: 10
                            icon.height: 10
                            toolTip: qsTr("Run %1").arg(row.name)
                            onClicked: page.project?.runGroup(row.name)
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: row.isGroup
                            text: row.failedCount > 0 ? qsTr("%1 failed of %2").arg(row.failedCount).arg(row.count) : row.count
                            font.pixelSize: 11
                            color: row.failedCount > 0 ? page.statusColor(TestList.Failed) : SystemColors.secondaryLabel
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: !row.isGroup && (row.status === TestList.Passed || row.status === TestList.Failed)
                            text: row.seconds < 1 ? qsTr("%1 ms").arg(Math.round(row.seconds * 1000)) : qsTr("%1 s").arg(row.seconds.toFixed(2))
                            font.pixelSize: 11
                            color: SystemColors.secondaryLabel
                        }
                    }

                    HoverHandler {
                        id: rowHover
                    }
                    // A group's title opens or closes it; a test: its source, a double click where it failed.
                    TapHandler {
                        onTapped: {
                            if (row.isGroup) {
                                page.tests.toggle(row.index);
                                return;
                            }
                            page.choose(row.index);
                            page.open(page.tests.definitionAt(row.index));
                        }
                        onDoubleTapped: {
                            if (row.isGroup)
                                return;
                            const failure = page.tests.failureAt(row.index);
                            if (failure.file !== undefined)
                                page.open(failure);
                        }
                    }
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: {
                            if (row.isGroup) {
                                page.menuGroup = row.name;
                                groupMenuLoader.active = true;
                                return;
                            }
                            page.choose(row.index);
                            menuLoader.active = true;
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    width: parent.width - 24
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: page.tests?.listing ? qsTr("Listing the tests…") : !(page.project?.currentConfigured ?? false) ? qsTr("Not configured yet: Tools > Configure (⇧⌘C).") : (page.tests?.total ?? 0) > 0 ? qsTr("No test matches.") : qsTr("No tests: add_test() or gtest_discover_tests() in CMakeLists.txt, then Build.")
                    color: SystemColors.secondaryLabel
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 3
                Layout.preferredHeight: 1
                visible: page.chosenOutput !== ""
                ScrollBar.vertical: OverlayScrollBar {}

                TextArea {
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    text: page.chosenOutput
                    font.family: "Menlo"
                    font.pixelSize: 11
                    color: SystemColors.secondaryLabel
                    selectionColor: SystemColors.selectedTextBackground
                    selectedTextColor: SystemColors.label
                    background: null
                }
            }
        }
    }

    // Made when asked, gone when closed.
    Loader {
        id: menuLoader

        active: false
        sourceComponent: Menu {
            id: testMenu

            readonly property string name: page.tests?.nameAt(page.chosen) ?? ""
            readonly property var failure: page.tests?.failureAt(page.chosen) ?? {}
            readonly property var definition: page.tests?.definitionAt(page.chosen) ?? {}

            popupType: Popup.Native

            Component.onCompleted: Qt.callLater(testMenu.popup)
            onClosed: Qt.callLater(() => menuLoader.active = false)

            MenuItem {
                text: qsTr("Run")
                enabled: !page.busy
                onTriggered: page.project?.runTest(testMenu.name)
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Go to Failure")
                enabled: testMenu.failure.file !== undefined
                onTriggered: page.open(testMenu.failure)
            }
            MenuItem {
                text: qsTr("Go to Definition")
                enabled: testMenu.definition.file !== undefined
                onTriggered: page.open(testMenu.definition)
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Copy Name")
                onTriggered: page.tests?.copyName(page.chosen)
            }
        }
    }

    Loader {
        id: groupMenuLoader

        active: false
        sourceComponent: Menu {
            id: groupMenu

            popupType: Popup.Native

            Component.onCompleted: Qt.callLater(groupMenu.popup)
            onClosed: Qt.callLater(() => groupMenuLoader.active = false)

            MenuItem {
                text: qsTr("Run %1").arg(page.menuGroup)
                enabled: !page.busy
                onTriggered: page.project?.runGroup(page.menuGroup)
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Collapse All")
                onTriggered: page.tests?.collapseAll()
            }
            MenuItem {
                text: qsTr("Expand All")
                onTriggered: page.tests?.expandAll()
            }
        }
    }
}
