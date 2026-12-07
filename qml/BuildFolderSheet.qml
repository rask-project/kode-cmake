pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

import KodePlugins.CMake

// New Build Folder: where (relative to the project, or absolute), the build
// type, the generator and compilers found on the PATH, a toolchain file, the
// prefix paths find_package() looks in, folders before the PATH and cache
// variables; each left empty is CMake's to choose. Add writes a preset into
// CMakeUserPresets.json and chooses it.
Sheet {
    id: sheet

    required property Project project
    readonly property var tools: sheet.project.buildTools
    readonly property bool searching: sheet.tools.searching ?? true
    readonly property string none: qsTr("CMake's choice")
    readonly property var generators: [sheet.none].concat(sheet.tools.generators ?? [])
    readonly property var cCompilers: [sheet.none].concat(sheet.tools.cCompilers ?? [])
    readonly property var cxxCompilers: [sheet.none].concat(sheet.tools.cxxCompilers ?? [])
    property list<string> prefixPaths
    property list<string> searchFolders
    property list<string> cacheVariables

    function chosen(box: ComboBox): string {
        return box.currentIndex > 0 ? box.currentText : "";
    }

    function add() {
        sheet.project.addBuildConfiguration({
            folder: folderField.text,
            buildType: typeBox.currentText,
            generator: sheet.chosen(generatorBox),
            cCompiler: sheet.chosen(cBox),
            cxxCompiler: sheet.chosen(cxxBox),
            toolchainFile: toolchainField.text,
            prefixPaths: sheet.prefixPaths,
            searchFolders: sheet.searchFolders,
            cacheVariables: sheet.cacheVariables
        });
        sheet.close();
    }

    maximumWidth: 620
    onOpened: {
        sheet.project.findBuildTools();
        folderField.forceActiveFocus();
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            text: qsTr("New Build Folder")
            font.bold: true
            color: SystemColors.label
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("A configure preset in CMakeUserPresets.json, yours alone (its paths are this machine's): keep it out of git. Configure (⇧⌘C) makes the folder.")
            wrapMode: Text.Wrap
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 10
            rowSpacing: 8

            Label {
                text: qsTr("Folder")
            }
            TextField {
                id: folderField

                Layout.fillWidth: true
                text: "build/" + typeBox.currentText
                placeholderText: qsTr("Relative to the project's folder, or absolute")
                font.family: "Menlo"
                onAccepted: {
                    if (addButton.enabled)
                        sheet.add();
                }
            }
            Label {
                text: qsTr("Build Type")
            }
            ComboBox {
                id: typeBox

                Layout.fillWidth: true
                model: ["Debug", "Release", "RelWithDebInfo", "MinSizeRel"]
            }
            Label {
                text: qsTr("Generator")
            }
            ComboBox {
                id: generatorBox

                Layout.fillWidth: true
                enabled: !sheet.searching
                model: sheet.generators
                // Ninja when found, as a first configure picks it.
                currentIndex: Math.max(0, sheet.generators.indexOf("Ninja"))
            }
            Label {
                text: qsTr("C Compiler")
            }
            ComboBox {
                id: cBox

                Layout.fillWidth: true
                enabled: !sheet.searching
                model: sheet.cCompilers
            }
            Label {
                text: qsTr("C++ Compiler")
            }
            ComboBox {
                id: cxxBox

                Layout.fillWidth: true
                enabled: !sheet.searching
                model: sheet.cxxCompilers
            }
            Label {
                text: qsTr("Toolchain File")
            }
            TextField {
                id: toolchainField

                Layout.fillWidth: true
                placeholderText: qsTr("None")
                font.family: "Menlo"
            }
        }
        Label {
            text: qsTr("Prefix Paths (CMAKE_PREFIX_PATH: where find_package() looks first)")
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }
        PathList {
            Layout.fillWidth: true
            items: sheet.prefixPaths
            placeholder: "/opt/local, ~/sdk/lib/cmake…"
            onEdited: items => sheet.prefixPaths = items
        }
        Label {
            text: qsTr("Search Folders (before the PATH, for CMake and the build)")
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }
        PathList {
            Layout.fillWidth: true
            items: sheet.searchFolders
            placeholder: "/opt/homebrew/opt/llvm/bin…"
            onEdited: items => sheet.searchFolders = items
        }
        Label {
            text: qsTr("Cache Variables")
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }
        PathList {
            Layout.fillWidth: true
            items: sheet.cacheVariables
            trimSlashes: false
            placeholder: "BUILD_TESTING=OFF, OPTION:BOOL=ON…"
            onEdited: items => sheet.cacheVariables = items
        }
        Label {
            visible: sheet.searching
            text: qsTr("Looking for generators and compilers…")
            color: SystemColors.secondaryLabel
            font.pixelSize: 11
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item {
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Cancel")
                onClicked: sheet.close()
            }
            Button {
                id: addButton

                text: qsTr("Add")
                highlighted: true
                enabled: folderField.text.trim() !== ""
                onClicked: sheet.add()
            }
        }
    }
}
