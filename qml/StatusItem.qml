pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl

import Rask.Controls
import Rask.Dialogs
import Rask.Platform

import Kode.Sdk

import KodePlugins.CMake

// The window's project in its status bar: the configuration and the target
// to run, a spinner while a task runs, its errors and warnings; a click: the
// menu (configurations, targets, Configure, Build, Run, Clean, Stop).
Row {
    id: statusItem

    // The window's, from Kode.
    property url folder

    readonly property Project project: Projects.at(statusItem.folder)
    // What a sheet blurs.
    readonly property Item windowContent: statusItem.Window.window?.contentItem ?? null

    spacing: 4
    visible: statusItem.project?.available ?? false

    TapHandler {
        onTapped: menuLoader.active = true
    }

    IconImage {
        anchors.verticalCenter: parent.verticalCenter
        name: statusItem.project?.running ? "play.fill" : "hammer"
        sourceSize.width: 12
        sourceSize.height: 12
        color: SystemColors.secondaryLabel
    }

    Label {
        anchors.verticalCenter: parent.verticalCenter
        text: (statusItem.project?.currentTitle ?? "") + (statusItem.project?.target ? ` · ${statusItem.project.target}` : "") + (statusItem.project && !statusItem.project.deviceLocal ? ` → ${statusItem.project.deviceName}` : "")
        color: SystemColors.secondaryLabel
        font.pixelSize: 11

        HelpTag {
            text: statusItem.project?.task === "configure" ? qsTr("Configuring…") : statusItem.project?.task === "build" ? qsTr("Building…") : statusItem.project?.task === "clean" ? qsTr("Cleaning…") : (statusItem.project?.result ?? "")
        }
    }

    BusyIndicator {
        anchors.verticalCenter: parent.verticalCenter
        visible: (statusItem.project?.task ?? "") !== ""
        running: visible
        width: 12
        height: 12
    }

    Label {
        anchors.verticalCenter: parent.verticalCenter
        visible: (statusItem.project?.errors ?? 0) > 0
        text: "⨯ " + (statusItem.project?.errors ?? 0)
        color: "#e5534b"
        font.pixelSize: 11
    }

    Label {
        anchors.verticalCenter: parent.verticalCenter
        visible: (statusItem.project?.warnings ?? 0) > 0
        text: "⚠ " + (statusItem.project?.warnings ?? 0)
        color: "#e0903a"
        font.pixelSize: 11
    }

    Alert {
        id: removeQuestion

        window: statusItem.Window.window
        style: Alert.Warning
        text: qsTr("Move the build folder to the Trash?")
        informativeText: qsTr("%1\nIts build is gone: the next Build configures it again.").arg(decodeURIComponent(statusItem.project?.currentFolder.toString().replace(/^file:\/\//, "") ?? ""))
        buttons: [qsTr("Move to Trash"), qsTr("Cancel")]
        onFinished: button => {
            if (button === 0)
                statusItem.project?.removeBuild();
        }
    }

    Loader {
        id: buildSheetLoader

        active: false
        sourceComponent: BuildFolderSheet {
            project: statusItem.project
            behind: statusItem.windowContent
            onClosed: Qt.callLater(() => buildSheetLoader.active = false)
            Component.onCompleted: open()
        }
    }

    // A build extension's New … Configuration sheet (the Qt plugin's), made when chosen.
    Loader {
        id: extensionSheetLoader

        active: false
        // A sheet with `project`, given the window's.
        onLoaded: {
            Object.assign(extensionSheetLoader.item, {
                project: statusItem.project,
                behind: statusItem.windowContent
            });
            const sheet = extensionSheetLoader.item as Sheet;
            sheet?.closed.connect(() => Qt.callLater(() => extensionSheetLoader.active = false));
            sheet?.open();
        }
    }

    // Made when clicked, gone when closed.
    Loader {
        id: menuLoader

        active: false
        sourceComponent: Menu {
            id: menu

            popupType: Popup.Native

            Component.onCompleted: Qt.callLater(menu.popup)
            onClosed: Qt.callLater(() => menuLoader.active = false)

            Menu {
                id: configurationMenu

                title: qsTr("Configuration")

                Instantiator {
                    model: statusItem.project?.configurations ?? []

                    delegate: MenuItem {
                        required property var modelData
                        required property int index

                        text: modelData.configured ? modelData.title : qsTr("%1 (not configured)").arg(modelData.title)
                        checkable: true
                        checked: index === statusItem.project?.current
                        enabled: (statusItem.project?.task ?? "") === ""
                        onTriggered: statusItem.project.current = index
                    }

                    onObjectAdded: (index, object) => configurationMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => configurationMenu.removeItem(object)
                }
                MenuSeparator {}
                Instantiator {
                    model: BuildExtensions.all

                    delegate: MenuItem {
                        required property var modelData

                        text: modelData.configurationTitle
                        enabled: (statusItem.project?.task ?? "") === ""
                        onTriggered: {
                            extensionSheetLoader.sourceComponent = modelData.configurationSheet;
                            Qt.callLater(() => extensionSheetLoader.active = true);
                        }
                    }

                    onObjectAdded: (index, object) => configurationMenu.insertItem(configurationMenu.count - 2, object)
                    onObjectRemoved: (index, object) => configurationMenu.removeItem(object)
                }
                MenuItem {
                    text: qsTr("New Build Folder…")
                    enabled: (statusItem.project?.task ?? "") === ""
                    onTriggered: Qt.callLater(() => buildSheetLoader.active = true)
                }
                MenuItem {
                    text: qsTr("Look for Build Folders Again")
                    onTriggered: statusItem.project?.refresh()
                }
            }
            Menu {
                id: deviceMenu

                title: qsTr("Device")

                Instantiator {
                    model: statusItem.project?.devices ?? []

                    delegate: MenuItem {
                        required property var modelData

                        text: modelData.name
                        checkable: true
                        checked: modelData.id === statusItem.project?.device
                        onTriggered: statusItem.project.device = modelData.id
                    }

                    onObjectAdded: (index, object) => deviceMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => deviceMenu.removeItem(object)
                }
                MenuSeparator {}
                MenuItem {
                    text: qsTr("Look for Devices Again")
                    onTriggered: statusItem.project?.findDevices()
                }
            }
            Menu {
                id: buildMenu

                title: qsTr("Build Target")

                Instantiator {
                    model: [""].concat(statusItem.project?.buildTargets ?? [])

                    delegate: MenuItem {
                        required property string modelData

                        text: modelData === "" ? qsTr("All") : modelData
                        checkable: true
                        checked: modelData === (statusItem.project?.buildTarget ?? "")
                        enabled: (statusItem.project?.buildPreset ?? "") === ""
                        onTriggered: statusItem.project.buildTarget = modelData
                    }

                    onObjectAdded: (index, object) => buildMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => buildMenu.removeItem(object)
                }
            }
            Menu {
                id: presetMenu

                title: qsTr("Build Preset")
                enabled: (statusItem.project?.buildPresets.length ?? 0) > 0

                Instantiator {
                    model: [
                        {
                            name: "",
                            title: qsTr("None (cmake --build)")
                        }
                    ].concat(statusItem.project?.buildPresets ?? [])

                    delegate: MenuItem {
                        required property var modelData

                        text: modelData.title
                        checkable: true
                        checked: modelData.name === (statusItem.project?.buildPreset ?? "")
                        onTriggered: statusItem.project.buildPreset = modelData.name
                    }

                    onObjectAdded: (index, object) => presetMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => presetMenu.removeItem(object)
                }
            }
            Menu {
                id: targetMenu

                title: qsTr("Run Target")

                Instantiator {
                    model: statusItem.project?.targets ?? []

                    delegate: MenuItem {
                        required property string modelData

                        text: modelData
                        checkable: true
                        checked: modelData === statusItem.project?.target
                        onTriggered: statusItem.project.target = modelData
                    }

                    onObjectAdded: (index, object) => targetMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => targetMenu.removeItem(object)
                }
                // None listed: CMake lists them once configured by the plugin.
                Instantiator {
                    model: (statusItem.project?.targets.length ?? 0) === 0 ? 1 : 0

                    delegate: MenuItem {
                        text: qsTr("Configure to List the Executables")
                        enabled: (statusItem.project?.task ?? "") === ""
                        onTriggered: statusItem.project?.configure()
                    }

                    onObjectAdded: (index, object) => targetMenu.insertItem(0, object)
                    onObjectRemoved: (index, object) => targetMenu.removeItem(object)
                }
            }
            MenuSeparator {}
            // The commands' shortcuts shown (Kode's menu items run them; these only while the menu is open).
            MenuItem {
                action: Action {
                    text: qsTr("Configure")
                    shortcut: "Ctrl+Shift+C"
                    enabled: (statusItem.project?.task ?? "") === ""
                    onTriggered: statusItem.project?.configure()
                }
            }
            MenuItem {
                action: Action {
                    text: qsTr("Build")
                    shortcut: "Ctrl+B"
                    enabled: (statusItem.project?.task ?? "") === ""
                    onTriggered: statusItem.project?.build()
                }
            }
            MenuItem {
                action: Action {
                    text: qsTr("Run")
                    shortcut: "Ctrl+Shift+R"
                    enabled: (statusItem.project?.task ?? "") === ""
                    onTriggered: statusItem.project?.run()
                }
            }
            MenuItem {
                action: Action {
                    text: qsTr("Deploy")
                    shortcut: "Ctrl+Alt+Shift+D"
                    enabled: (statusItem.project?.task ?? "") === "" && !(statusItem.project?.deviceLocal ?? true)
                    onTriggered: statusItem.project?.deploy()
                }
            }
            MenuItem {
                action: Action {
                    text: qsTr("Clean")
                    shortcut: "Ctrl+Alt+Shift+C"
                    enabled: (statusItem.project?.task ?? "") === ""
                    onTriggered: statusItem.project?.clean()
                }
            }
            MenuItem {
                action: Action {
                    text: qsTr("Stop")
                    shortcut: "Ctrl+."
                    enabled: (statusItem.project?.task ?? "") !== "" || (statusItem.project?.running ?? false)
                    onTriggered: statusItem.project?.stop()
                }
            }
            MenuItem {
                text: qsTr("Remove Build Folder…")
                enabled: (statusItem.project?.task ?? "") === "" && (statusItem.project?.currentConfigured ?? false)
                onTriggered: Qt.callLater(removeQuestion.open)
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("CMake Settings…")
                onTriggered: statusItem.Plugin.showPage("CMakeSettings")
            }
        }
    }
}
