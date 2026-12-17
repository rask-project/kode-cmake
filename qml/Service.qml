pragma ComponentBehavior: Bound

import QtQml

import Rask.Dialogs

import Kode.Sdk
import KodePlugins.CMake

// The plugin's service, made once when a folder with a CMakeLists.txt opens:
// the commands act on the active window's project; each folder's choice of
// configuration and target kept in the plugin's settings.
PluginService {
    id: service

    readonly property Project project: Projects.at(Workspace.folder)

    function on(key: string): bool {
        const value = service.Plugin.setting(key);
        return value === true || value === "true";
    }

    function load() {
        Projects.buildBeforeRun = service.on("buildBeforeRun");
        Projects.buildBeforeTest = service.on("buildBeforeTest");
        const devices = service.Plugin.setting("devices");
        Projects.devices = Array.from(devices ?? []);
        const folders = service.Plugin.setting("searchFolders");
        Projects.searchFolders = typeof folders === "string" ? [folders] : Array.from(folders ?? []);
    }

    Component.onCompleted: {
        Projects.saved = service.Plugin.setting("projects") ?? {};
        service.load();
    }
    Plugin.onSettingChanged: service.load()

    Connections {
        target: Projects

        function onSavedChanged() {
            service.Plugin.setSetting("projects", Projects.saved);
        }

        // Ended if Kode quits: asked about first.
        function onWorkingChanged() {
            service.Plugin.setActivity("working", Projects.working.join("\n"));
        }

        function onStarted(folder: url) {
            if (service.on("showOutput") && folder.toString() === Workspace.folder.toString())
                service.Plugin.showPage("OutputPage");
        }
    }

    Command {
        name: "cmake.configure"
        onTriggered: service.project?.configure()
    }

    Command {
        name: "cmake.build"
        onTriggered: service.project?.build()
    }

    Command {
        name: "cmake.run"
        onTriggered: service.project?.run()
    }

    Command {
        name: "cmake.deploy"
        onTriggered: service.project?.deploy()
    }

    Command {
        name: "cmake.test"
        onTriggered: service.project?.runTests()
    }

    Command {
        name: "cmake.testFailed"
        onTriggered: service.project?.runFailedTests()
    }

    Command {
        name: "cmake.testAtCursor"
        onTriggered: {
            const view = Workspace.activeView;
            if (view?.document)
                service.project?.runTestAt(view.document.text(), view.document.lineAt(view.cursorPosition));
        }
    }

    Command {
        name: "cmake.clean"
        onTriggered: service.project?.clean()
    }

    Command {
        name: "cmake.stop"
        onTriggered: service.project?.stop()
    }

    Command {
        name: "cmake.removeBuild"
        onTriggered: {
            if (service.project?.currentConfigured && service.project.task === "")
                removeQuestion.open();
        }
    }

    // App-modal: a command has no window of its own (the status bar's menu asks as a sheet).
    Alert {
        id: removeQuestion

        style: Alert.Warning
        text: qsTr("Move the build folder to the Trash?")
        informativeText: qsTr("%1\nIts build is gone: the next Build configures it again.").arg(decodeURIComponent(service.project?.currentFolder.toString().replace(/^file:\/\//, "") ?? ""))
        buttons: [qsTr("Move to Trash"), qsTr("Cancel")]
        onFinished: button => {
            if (button === 0)
                service.project?.removeBuild();
        }
    }

    Command {
        name: "cmake.settings"
        onTriggered: service.Plugin.showPage("CMakeSettings")
    }
}
