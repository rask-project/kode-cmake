pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

import KodePlugins.CMake

// CMake Settings, a panel page, as Qt Creator's: how the target runs (Run:
// the device, arguments, environment, deploying) and the chosen configuration's
// cache (Cache), each variable edited by its type (a checkbox for a BOOL, its values
// for a STRING with STRINGS, a folder or file for a PATH or FILEPATH), the
// edits pending until Apply configures with them; for a build not configured
// yet, its initial configuration, which its first Configure is given.
Item {
    id: page

    // The window's, from Kode.
    property url folder

    readonly property Project project: Projects.at(page.folder)
    readonly property CacheSettings settings: page.project?.settings ?? null
    readonly property bool initial: page.settings?.initial ?? false
    readonly property bool idle: (page.project?.task ?? "") === ""
    readonly property bool local: page.folder.toString().startsWith("file:")

    // A BOOL's value as on, as CMake reads it.
    function isOn(value: string): bool {
        return ["ON", "TRUE", "YES", "Y", "1"].includes(value.toUpperCase());
    }

    // Run (where and how the target runs) or Cache (the build's variables).
    property int view: 0

    SegmentedControl {
        id: views

        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 8
        implicitHeight: 22
        font.pixelSize: 11
        segments: [qsTr("Run"), qsTr("Cache")]
        currentIndex: page.view
        onActivated: index => page.view = index
    }

    RunSettings {
        anchors.top: views.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        visible: page.view === 0
        project: page.project
        local: page.local
    }

    ColumnLayout {
        anchors.top: views.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        visible: page.view === 1
        spacing: 6

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: page.initial ? qsTr("%1 is not configured yet: its first Configure is given these.").arg(page.project?.currentTitle ?? "") : (page.project?.currentTitle ?? "")
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            TextField {
                Layout.fillWidth: true
                placeholderText: qsTr("Filter")
                text: page.settings?.filter ?? ""
                onTextEdited: {
                    if (page.settings)
                        page.settings.filter = text;
                }
            }
            CheckBox {
                visible: !page.initial
                text: qsTr("Advanced")
                checked: page.settings?.showAdvanced ?? false
                onToggled: {
                    if (page.settings)
                        page.settings.showAdvanced = checked;
                }
            }
        }

        ListView {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 8
            model: page.settings
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: OverlayScrollBar {}

            delegate: Column {
                id: row

                required property string name
                required property string value
                required property string type
                required property string help
                required property list<string> options
                required property bool changed
                required property bool unset

                readonly property bool isBool: row.type === "BOOL"
                readonly property bool isChoice: !row.isBool && row.options.length > 0
                readonly property bool isPath: row.type === "PATH" || row.type === "FILEPATH"

                width: ListView.view.width - 8
                spacing: 2

                RowLayout {
                    width: parent.width
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: row.name
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        font.bold: row.changed
                        font.strikeout: row.unset
                        color: row.changed ? SystemColors.label : SystemColors.secondaryLabel

                        HelpTag {
                            text: row.help !== "" ? `${row.name} (${row.type})\n${row.help}` : `${row.name} (${row.type})`
                        }
                    }
                    BarButton {
                        visible: row.changed && !page.initial
                        implicitWidth: 18
                        implicitHeight: 18
                        icon.name: "arrow.uturn.backward"
                        icon.width: 11
                        icon.height: 11
                        toolTip: qsTr("Reset")
                        onClicked: page.settings.reset(row.name)
                    }
                    BarButton {
                        visible: !row.unset
                        implicitWidth: 18
                        implicitHeight: 18
                        icon.name: "minus.circle"
                        icon.width: 11
                        icon.height: 11
                        toolTip: page.initial ? qsTr("Remove") : qsTr("Unset")
                        onClicked: page.settings.unset(row.name)
                    }
                }

                CheckBox {
                    visible: row.isBool
                    enabled: !row.unset
                    text: row.value
                    checked: page.isOn(row.value)
                    onToggled: page.settings.setValue(row.name, checked ? "ON" : "OFF")
                }
                ComboBox {
                    visible: row.isChoice
                    enabled: !row.unset
                    width: parent.width
                    model: row.options
                    currentIndex: row.options.indexOf(row.value)
                    onActivated: index => page.settings.setValue(row.name, row.options[index])
                }
                RowLayout {
                    visible: !row.isBool && !row.isChoice
                    width: parent.width
                    spacing: 2

                    TextField {
                        id: field

                        Layout.fillWidth: true
                        enabled: !row.unset
                        text: row.value
                        font.family: "Menlo"
                        font.pixelSize: 11
                        onEditingFinished: {
                            if (field.text !== row.value)
                                page.settings.setValue(row.name, field.text);
                        }
                    }
                    BarButton {
                        visible: row.isPath && page.local
                        enabled: !row.unset
                        implicitWidth: 22
                        implicitHeight: 22
                        icon.name: "folder"
                        icon.width: 13
                        icon.height: 13
                        toolTip: row.type === "PATH" ? qsTr("Choose Folder…") : qsTr("Choose File…")
                        onClicked: {
                            chooser.name = row.name;
                            chooser.file = row.type === "FILEPATH";
                            chooser.start = row.value;
                            chooser.active = true;
                        }
                    }
                }
            }
        }

        Label {
            visible: !page.initial && !(page.settings?.read ?? false)
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Configure to list the cache's variables.")
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }

        // A variable added: its name and type, then its value in its row.
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            TextField {
                id: newName

                Layout.fillWidth: true
                placeholderText: qsTr("New variable")
                font.family: "Menlo"
                font.pixelSize: 11
                onAccepted: addButton.clicked()
            }
            ComboBox {
                id: newType

                model: ["STRING", "BOOL", "PATH", "FILEPATH"]
            }
            Button {
                id: addButton

                text: qsTr("Add")
                enabled: newName.text.trim() !== ""
                onClicked: {
                    page.settings.add(newName.text, newType.currentText, newType.currentText === "BOOL" ? "ON" : "");
                    newName.text = "";
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Button {
                visible: !page.initial
                text: qsTr("Reset")
                enabled: (page.settings?.changes ?? 0) > 0
                onClicked: page.settings.resetAll()
            }
            Item {
                Layout.fillWidth: true
            }
            Button {
                text: page.initial || !(page.settings?.read ?? false) ? qsTr("Configure") : qsTr("Apply")
                highlighted: true
                enabled: page.idle && (page.initial || !(page.settings?.read ?? false) || (page.settings?.changes ?? 0) > 0)
                onClicked: page.project?.configure()

                HelpTag {
                    text: qsTr("Configure with these (⇧⌘C)")
                }
            }
        }
    }

    // A PATH's folder or a FILEPATH's file, chosen here (not on a host); made when asked, gone when closed.
    Loader {
        id: chooser

        property string name
        property bool file
        property string start

        active: false
        sourceComponent: chooser.file ? fileDialog : folderDialog
    }

    Component {
        id: folderDialog

        FolderDialog {
            currentFolder: chooser.start !== "" ? "file://" + chooser.start : ""
            Component.onCompleted: open()
            onAccepted: {
                page.settings.setValue(chooser.name, decodeURIComponent(selectedFolder.toString().replace("file://", "")));
                chooser.active = false;
            }
            onRejected: chooser.active = false
        }
    }

    Component {
        id: fileDialog

        FileDialog {
            currentFolder: chooser.start !== "" ? "file://" + chooser.start.substring(0, chooser.start.lastIndexOf("/")) : ""
            Component.onCompleted: open()
            onAccepted: {
                page.settings.setValue(chooser.name, decodeURIComponent(selectedFile.toString().replace("file://", "")));
                chooser.active = false;
            }
            onRejected: chooser.active = false
        }
    }
}
