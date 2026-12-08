pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

import KodePlugins.CMake

// CMake Settings' Run view: the target and the device it runs on, its
// arguments, environment and working folder, and how it is deployed to an
// SSH device; the preset's (its vendor map) until changed here.
ColumnLayout {
    id: view

    required property Project project
    required property bool local

    readonly property bool ssh: view.chosen?.kind === "ssh"
    // A platform's device (Android's): no working folder of its own.
    readonly property bool platform: view.chosen?.kind === "platform"
    readonly property var chosen: view.project?.devices.find(device => device.id === view.project?.device)
    // A platform's device whose apps do not get the environment (Android's).
    readonly property bool noEnvironment: view.chosen?.environment === false

    spacing: 6

    component Caption: Label {
        Layout.fillWidth: true
        Layout.topMargin: 4
        color: SystemColors.secondaryLabel
        font.pixelSize: 11
        wrapMode: Text.Wrap
    }

    Caption {
        text: qsTr("Target")
    }
    ComboBox {
        Layout.fillWidth: true
        model: view.project?.targets ?? []
        currentIndex: (view.project?.targets ?? []).indexOf(view.project?.target ?? "")
        displayText: currentIndex < 0 ? qsTr("Configure to list the executables") : currentText
        onActivated: index => view.project.target = view.project.targets[index]
    }

    Caption {
        text: qsTr("Device")
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 2

        ComboBox {
            id: devices

            Layout.fillWidth: true
            model: view.project?.devices ?? []
            textRole: "name"
            currentIndex: (view.project?.devices ?? []).findIndex(device => device.id === view.project?.device)
            onActivated: index => view.project.device = view.project.devices[index].id
        }
        BarButton {
            implicitWidth: 22
            implicitHeight: 22
            icon.name: "arrow.clockwise"
            icon.width: 13
            icon.height: 13
            toolTip: qsTr("Look for Devices Again")
            onClicked: view.project?.findDevices()
        }
    }
    Caption {
        visible: (view.project?.devices.length ?? 0) <= 1
        text: qsTr("SSH devices: Settings > Plugins > CMake. A platform's (Android's, with the Qt plugin): connected, as its tools list them.")
    }

    Caption {
        text: qsTr("Arguments")
    }
    TextField {
        Layout.fillWidth: true
        text: view.project?.runArguments ?? ""
        placeholderText: qsTr("As a shell reads them")
        font.family: "Menlo"
        font.pixelSize: 11
        onEditingFinished: {
            if (view.project && text !== view.project.runArguments)
                view.project.runArguments = text;
        }
    }

    Caption {
        text: view.noEnvironment ? qsTr("Environment (not given to an app on this device)") : qsTr("Environment")
    }
    ScrollView {
        Layout.fillWidth: true
        Layout.preferredHeight: 84

        TextArea {
            text: view.project?.runEnvironment ?? ""
            placeholderText: "QT_QPA_PLATFORM=offscreen"
            font.family: "Menlo"
            font.pixelSize: 11
            wrapMode: TextEdit.NoWrap
            onEditingFinished: {
                if (view.project && text !== view.project.runEnvironment)
                    view.project.runEnvironment = text;
            }
        }
    }
    Caption {
        text: qsTr("One NAME=value a line; a NAME alone unsets it.")
    }

    Caption {
        visible: !view.platform
        text: qsTr("Working Folder")
    }
    TextField {
        visible: !view.platform
        Layout.fillWidth: true
        text: view.project?.runWorkingDirectory ?? ""
        placeholderText: view.ssh ? qsTr("The program's folder") : qsTr("The build folder")
        font.family: "Menlo"
        font.pixelSize: 11
        onEditingFinished: {
            if (view.project && text !== view.project.runWorkingDirectory)
                view.project.runWorkingDirectory = text;
        }
    }

    Caption {
        visible: view.ssh
        text: qsTr("Deploy")
    }
    ComboBox {
        visible: view.ssh
        Layout.fillWidth: true
        model: [qsTr("The program only, to the device's folder"), qsTr("What the install rules name, to their places")]
        currentIndex: view.project?.deployInstallRules ? 1 : 0
        onActivated: index => view.project.deployInstallRules = index === 1
    }
    CheckBox {
        visible: view.ssh
        text: qsTr("Stop the app still running first")
        checked: view.project?.deployKill ?? true
        onToggled: view.project.deployKill = checked
    }
    Caption {
        visible: view.ssh
        text: qsTr("Before Deploying, on the Device")
    }
    ScrollView {
        visible: view.ssh
        Layout.fillWidth: true
        Layout.preferredHeight: 60

        TextArea {
            text: view.project?.deployBefore ?? ""
            placeholderText: "su -c 'systemctl stop my-app'"
            font.family: "Menlo"
            font.pixelSize: 11
            wrapMode: TextEdit.NoWrap
            onEditingFinished: {
                if (view.project && text !== view.project.deployBefore)
                    view.project.deployBefore = text;
            }
        }
    }
    Caption {
        visible: view.ssh
        text: qsTr("After Deploying, on the Device")
    }
    ScrollView {
        visible: view.ssh
        Layout.fillWidth: true
        Layout.preferredHeight: 60

        TextArea {
            text: view.project?.deployAfter ?? ""
            placeholderText: "su -c 'chmod 4755 /opt/my-app/helper'"
            font.family: "Menlo"
            font.pixelSize: 11
            wrapMode: TextEdit.NoWrap
            onEditingFinished: {
                if (view.project && text !== view.project.deployAfter)
                    view.project.deployAfter = text;
            }
        }
    }
    Caption {
        visible: view.ssh
        text: qsTr("One command a line, with a terminal; the first that fails stops the deploy.")
    }

    Item {
        Layout.fillHeight: true
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Button {
            text: qsTr("Reset")
            enabled: view.project?.runSettingsEdited ?? false
            onClicked: view.project.resetRunSettings()

            HelpTag {
                text: qsTr("Back to the preset's")
            }
        }
        Item {
            Layout.fillWidth: true
        }
        Button {
            visible: !(view.project?.deviceLocal ?? true)
            text: qsTr("Deploy")
            enabled: (view.project?.task ?? "") === ""
            onClicked: view.project.deploy()
        }
        Button {
            text: qsTr("Run")
            highlighted: true
            enabled: (view.project?.task ?? "") === ""
            onClicked: view.project.run()

            HelpTag {
                text: qsTr("Build, deploy and run (⇧⌘R)")
            }
        }
    }
}
