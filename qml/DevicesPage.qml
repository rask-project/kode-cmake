pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

import Kode.Sdk

// Settings > Plugins > CMake, under the settings: the SSH devices a target
// can be deployed to and run on (each a name, user@host, a port and the
// folder a program deployed alone goes to), each tested from this Mac; the
// folders before the PATH for every task.
ColumnLayout {
    id: page

    // Edited in place: replacing the list would make every row again (and lose the focus).
    property ListModel devices: ListModel {}
    // Its own writes, not read back.
    property bool writing: false
    property list<string> searchFolders

    function load() {
        const kept = page.Plugin.setting("devices");
        page.devices.clear();
        for (const device of Array.from(kept ?? []))
            page.devices.append({
                name: device.name ?? "",
                destination: device.destination ?? "",
                port: device.port ?? 0,
                folder: device.folder ?? ""
            });
        const folders = page.Plugin.setting("searchFolders");
        page.searchFolders = typeof folders === "string" ? [folders] : Array.from(folders ?? []);
    }

    function store() {
        const devices = [];
        for (let at = 0; at < page.devices.count; ++at) {
            const device = page.devices.get(at);
            devices.push({
                name: device.name,
                destination: device.destination,
                port: device.port,
                folder: device.folder
            });
        }
        page.writing = true;
        page.Plugin.setSetting("devices", devices);
        page.writing = false;
    }

    function changed(index: int, key: string, value: var) {
        if (page.devices.get(index)[key] === value)
            return;
        page.devices.setProperty(index, key, value);
        page.store();
    }

    spacing: 6

    Component.onCompleted: page.load()
    Plugin.onSettingChanged: key => {
        if (!page.writing)
            page.load();
    }

    Label {
        text: qsTr("SSH Devices")
        font.bold: true
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: SystemColors.secondaryLabel
        font.pixelSize: 11
        text: qsTr("Where a target can be deployed and run (CMake Settings > Run > Device). ssh signs in from the machine the build is on; a project's presets may name one too.")
    }

    Repeater {
        model: page.devices

        delegate: FormGroup {
            id: group

            required property string name
            required property string destination
            required property int port
            required property string folder
            required property int index

            Layout.fillWidth: true

            FormRow {
                label: qsTr("Name")
                showSeparator: false

                TextField {
                    implicitWidth: 220
                    text: group.name
                    onEditingFinished: page.changed(group.index, "name", text)
                }
            }
            FormRow {
                label: qsTr("Destination")
                detail: qsTr("user@host")

                TextField {
                    id: destinationField

                    implicitWidth: 220
                    text: group.destination
                    font.family: "Menlo"
                    onEditingFinished: page.changed(group.index, "destination", text.trim())
                }
            }
            FormRow {
                label: qsTr("Port")

                SpinBox {
                    id: portBox

                    from: 0
                    to: 65535
                    editable: true
                    value: group.port
                    textFromValue: value => value === 0 ? qsTr("22") : `${value}`
                    onValueModified: page.changed(group.index, "port", value)
                }
            }
            FormRow {
                label: qsTr("Folder")
                detail: qsTr("Where a program deployed alone goes")

                TextField {
                    implicitWidth: 220
                    text: group.folder
                    placeholderText: "/tmp"
                    font.family: "Menlo"
                    onEditingFinished: page.changed(group.index, "folder", text.trim())
                }
            }
            FormRow {
                label: test.running ? qsTr("Connecting…") : test.result
                detail: test.detail

                // What the fields say now, typed or not.
                Process {
                    id: test

                    property string result: qsTr("Not tested")
                    property string detail

                    program: "ssh"
                    arguments: {
                        const options = ["-o", "ConnectTimeout=10", "-o", "StrictHostKeyChecking=accept-new"];
                        return (portBox.value > 0 ? options.concat(["-p", `${portBox.value}`]) : options).concat([destinationField.text.trim(), "uname -a"]);
                    }
                    onFinished: {
                        const output = test.text().trim();
                        test.result = test.exitCode === 0 ? qsTr("Connected") : qsTr("Not connected");
                        test.detail = test.exitCode === 0 ? output : (test.errorText().trim() || test.error);
                    }
                }

                Row {
                    spacing: 6

                    Button {
                        text: qsTr("Test Connection")
                        enabled: !test.running && destinationField.text.trim() !== ""
                        onClicked: {
                            page.changed(group.index, "destination", destinationField.text.trim());
                            test.start();
                        }
                    }
                    Button {
                        text: qsTr("Remove")
                        onClicked: {
                            page.devices.remove(group.index);
                            page.store();
                        }
                    }
                }
            }
        }
    }

    Button {
        text: qsTr("Add Device")
        onClicked: {
            page.devices.append({
                name: qsTr("Device %1").arg(page.devices.count + 1),
                destination: "",
                port: 0,
                folder: ""
            });
            page.store();
        }
    }

    Label {
        Layout.topMargin: 12
        text: qsTr("Search Folders")
        font.bold: true
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: SystemColors.secondaryLabel
        font.pixelSize: 11
        text: qsTr("Before the PATH for every task (configure, build, tests, run): CMake, compilers and tools installed elsewhere. A build folder's own are in its preset (New Build Folder).")
    }
    PathList {
        Layout.fillWidth: true
        items: page.searchFolders
        placeholder: "/opt/homebrew/opt/llvm/bin, ~/.local/bin…"
        addText: qsTr("Add Folder")
        onEdited: items => page.Plugin.setSetting("searchFolders", items)
    }
}
