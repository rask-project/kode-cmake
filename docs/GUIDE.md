# CMake for Kode — the guide

Everything the CMake plugin does in [Kode](https://rask-project.github.io/kode/)
and how to use it. The plugin runs your own `cmake` and `ctest` in the folder
you have open (here, or on a host for an `ssh://` folder): the configurations
are your project's presets and build folders, and what it writes goes to
`CMakeUserPresets.json`, which stays yours.

![Kode building a project: the Build Output page, the status bar's configuration and CMake Settings at the right](images/overview.png)

- [Installing](#installing)
- [A tour of the window](#a-tour-of-the-window)
- [Configurations](#configurations)
- [Configuring and building](#configuring-and-building)
- [Errors in the documents](#errors-in-the-documents)
- [Running](#running)
- [Devices](#devices)
- [Tests](#tests)
- [CMake Settings](#cmake-settings)
- [A new build folder](#a-new-build-folder)
- [In a preset](#in-a-preset)
- [Build extensions: Qt](#build-extensions-qt)
- [Commands and shortcuts](#commands-and-shortcuts)
- [Settings](#settings)
- [Questions](#questions)

## Installing

You need a Kode with plugin SDK 1.10 (1.5.0 beta 10 or later) and `cmake`
(3.21 or later) on your PATH, or in a folder you add under Search Folders.

1. In Kode, open **Settings > Plugins**.
2. Under **Available**, press **Install** beside **CMake**.

Or download the zip from the
[releases](https://github.com/rask-project/kode-cmake/releases) and use
**Install from File** there. The plugin starts in any folder with a
`CMakeLists.txt`.

## A tour of the window

- **The status bar** (at the right): the configuration chosen and the run
  target (`Debug · aurora`), with the errors of the last build in red. A
  click opens the plugin's menu: Configuration, Device, Build Target, Build
  Preset, Run Target, then Configure, Build, Run, Deploy, Clean, Stop and
  Remove Build Folder….
- **Build Output** (the bottom panel): every command run and its output,
  errors and warnings in color.
- **Tests** (the bottom panel): the project's tests, their state and time.
- **CMake Settings** (the right panel): how the run target runs, and the
  build's cache.

Any page can move to the other panel: a right click on its button.

## Configurations

A configuration is where a build goes and how it is made. The plugin lists:

1. the configure presets of `CMakePresets.json` and `CMakeUserPresets.json`
   (only those whose `condition` holds on the folder's machine);
2. then the build folders it finds under the project or its `build/` (any
   folder with a `CMakeCache.txt`);
3. with none of them, a new `build/`.

Choose one in the status bar's **Configuration** menu. Kode's clangd, qmlls
and linters follow it: they read that build's `compile_commands.json` and
QML modules. Editing `CMakePresets.json` or `CMakeUserPresets.json` (here
or in another editor) reads them again by itself. **Look for Build Folders
Again** reads the folder once more (after a build made in a terminal, for
example).

A build folder configured outside Kode is configured again once, to read its
targets (CMake's File API needs Kode's query in it); the Build Output says so.

## Configuring and building

- **Configure** (⇧⌘C) runs the configure preset, else `cmake -S … -B …` with
  what the build folder already had. It is run for you before the first
  build; after that, a build reconfigures by itself when a `CMakeLists.txt`
  changed (CMake's own check).
- **Build** (⌘B) runs the configuration's build preset (the **Build Preset**
  menu, when the configuration has several), else `cmake --build`: all
  targets, or the one chosen under **Build Target**.
- **Clean** (⌥⇧⌘C) runs the `clean` target; **Stop** (⌘.) stops what is
  running.
- **Remove Build Folder…** deletes the configuration's build folder, after
  asking.

![Building with an error: the Build Output, the error in the document, a click on its line opening it](images/build.gif)

## Errors in the documents

The compilers' errors and warnings (clang, gcc, MSVC-style), CMake's own
messages and those of tools that write `file:line:column: message` reach the
documents they name: underlined, in the status bar's count, in the problem
list, with the message where the pointer rests (its source says `cmake`).
In the Build Output, a click on such a line opens its place; the text can be
selected and copied, and the bin button clears it.

![An error from the build in the document, its message under the pointer](images/errors.png)

## Running

**Run** (⇧⌘R) builds (unless Settings says not to), deploys when the device
needs it and runs the **Run Target**: one of the project's executables. Its
output goes to the Build Output; **Stop** (⌘.) ends it. How it runs — its
arguments, environment and working folder — is set in CMake Settings > Run.

## Devices

The **Device** menu (the status bar's, or CMake Settings > Run's) says where
the program runs:

- **This Mac** — or the host, for an `ssh://` folder.
- **An SSH device** — a machine you reach with `ssh`: added in Settings >
  Plugins > CMake > Devices (a name, `user@host`, a port and the folder
  the program goes to; **Test Connection** tries it), or named by a preset.
  Run copies the program (or, with `deploy.files` set to `"install"`, what
  the install rules name) through `tar` over ssh, then runs it there.
- **A platform's devices** — a build extension's: with the
  [Qt plugin](https://github.com/rask-project/kode-qt), the Android devices
  and emulators `adb` lists, for a Qt for Android build.

**Deploy** (⌥⇧⌘D) copies without running. The refresh button beside the
device asks the platforms again.

## Tests

The **Tests** page lists the tests as `ctest` sees them (the configuration's
test preset, else its build folder), grouped by GoogleTest suite or by label;
each group is collapsed until opened.

![The Tests page after a run: a label's group with its failing test](images/tests.png)

- ▶ on the page runs them all; ▶ on a group runs that group.
- **Run Tests** (⌥⌘U), **Run Failed Tests** (⌥⇧⌘U), **Run Test at Cursor**
  (⌃⌥⌘U: the GoogleTest `TEST…` above the caret) build first, unless
  Settings says not to.
- Each test shows its state (passed, failed, skipped, not run) and its time;
  a click on it opens its source. Its output and failure are in the Build
  Output; GoogleTest's and QtTest's failures reach the documents as errors.
- The filter field narrows the list by name.

## CMake Settings

Show it with **CMake Settings…** (Tools) or the right panel.

**Run** — the run target and its device; **Arguments** (as a shell reads
them); **Environment** (one `NAME=value` a line, a `NAME` alone unsets it);
**Working Folder** (empty: the build folder); **Before Deploying** and
**After Deploying** (commands on the device, one a line, from the preset's
`deploy.before` and `deploy.after`). Run's button runs, Deploy's
deploys (for a device that needs it). What you change here is kept on this
Mac and comes before the preset's; **Reset** goes back to the preset's.

**Cache** — the build's cache variables, each edited by its type (a switch,
a path, a list of choices, text), advanced ones on request; **Apply**
configures with them. For a build not configured yet, it shows the `-D`
its first configure will get.

## A new build folder

**New Build Folder…** (the Configuration menu) makes a configuration from a
sheet: the folder (relative to the project or absolute), the build type, the
generator and the C and C++ compilers found on the PATH, a toolchain file,
prefix paths, search folders (put before the PATH in the preset's
environment) and cache variables. What you leave empty is left to CMake. It
adds a configure preset and its build preset to `CMakeUserPresets.json` (its
paths are this machine's: keep it out of git) and chooses it.

## In a preset

A configure preset's `vendor` map can say what Kode runs and where; it is
merged down the preset's `inherits`:

```json
"vendor": {
  "rask-project.github.io/Kode/1.0": {
    "run": {
      "arguments": ["--verbose"],
      "environment": { "QT_QPA_PLATFORM": "offscreen", "UNWANTED": null },
      "workingDirectory": "${sourceDir}"
    },
    "device": { "type": "ssh", "destination": "root@board.local", "port": 22, "folder": "/opt/app" },
    "deploy": { "files": "install", "kill": true }
  }
}
```

- `device` may also be a platform's: `{"type": "android"}` (with the Qt
  plugin: the first device adb lists), or one by its `"serial"`.
- `deploy.files`: `"install"` (the install rules' files) or, by default,
  the program alone; `kill` stops the app still running first.
- `container`: the configuration builds in a container, a build extension's
  (`{"type": "docker", "image": "…"}`, the
  [Docker plugin](https://github.com/rask-project/kode-docker)): Configure,
  Build, Clean, the tests and Run on this machine go through it; Deploy to a
  device stages the install rules' files in it (they may copy the SDK's
  own), then copies them to the device from here. Kode's language servers
  for the folder (clangd, qmlls) run in it too when the image has them (on
  its PATH), else on this Mac.

## Build extensions: Qt and Docker

Another plugin can add to this one through Kode's SDK. The
[Qt plugin](https://github.com/rask-project/kode-qt) adds **New Qt
Configuration…** to the Configuration menu (a desktop or an Android build,
from the Qts, SDKs, NDKs and JDKs installed) and Qt for Android's devices.
Without it, this plugin still builds Qt projects: where Qt is, is the
presets' to say (`CMAKE_PREFIX_PATH`); the plugin does not look for Qt on the
PATH nor in `Qt6_DIR`.

The [Docker plugin](https://github.com/rask-project/kode-docker) adds **New
Docker Configuration…**: a configuration built in a container of an image
(its compilers and Qt found in it), here or on an SSH folder's host.

## Commands and shortcuts

| Command | Shortcut | Where |
|---|---|---|
| Configure | ⇧⌘C | Tools, the status bar |
| Build | ⌘B | Tools, the status bar |
| Run | ⇧⌘R | Tools, the status bar, CMake Settings |
| Deploy | ⌥⇧⌘D | Tools, the status bar, CMake Settings |
| Clean | ⌥⇧⌘C | Tools, the status bar |
| Stop | ⌘. | Tools, the status bar |
| Run Tests | ⌥⌘U | Tools, the Tests page |
| Run Failed Tests | ⌥⇧⌘U | Tools |
| Run Test at Cursor | ⌃⌥⌘U | Tools |
| CMake Settings… | | Tools |
| Remove Build Folder… | | Tools, the status bar |

## Settings

Settings > Plugins > CMake:

- **Build before running** and **Build before running tests** (on).
- **Show the output when a build or run starts** (on).
- **Devices**: the SSH devices.
- **Search Folders**: folders put before the PATH for every task and
  program (a `cmake`, `ninja` or compiler that is not on the login shell's
  PATH).

## Questions

**My build folder does not show up.** It needs a `CMakeCache.txt`, under the
project or its `build/`. **Look for Build Folders Again** after making one
in a terminal.

**clangd does not see my includes.** It reads the configuration's
`compile_commands.json`: build once (the plugin configures with
`CMAKE_EXPORT_COMPILE_COMMANDS=ON`).

**`cmake` is not found.** The plugin uses the login shell's PATH; add the
folder holding it under Search Folders.

**Can I debug?** Not yet: the plugin builds, runs, deploys and tests.
