# CMake for Kode

A [Kode](https://github.com/rask-project/kode) plugin: configure, build,
deploy and run a CMake project. It activates in a folder with a
`CMakeLists.txt`.

- **Configurations**: the project's configure presets (`CMakePresets.json`,
  `CMakeUserPresets.json`, those whose condition holds on the folder's
  machine), then the build folders found under it or its `build/`; none: a
  new `build/`. Chosen in the status bar; Kode's clangd, qmlls and linters
  follow the build chosen.
- **Configure** (⇧⌘C), **Build** (⌘B), **Run** (⇧⌘R), **Deploy** (⌥⇧⌘D), **Clean** (⌥⇧⌘C),
  **Stop** (⌘.): Tools and the status bar's menu. Build runs the
  configuration's build preset, else `cmake --build` (all, or the Build
  Target chosen). Errors and warnings go to the documents and the Build
  Output page (selectable; a click on a line opens its place).
- **Tests** (bottom panel): the tests as ctest lists them (the
  configuration's test preset, else its build folder), by GoogleTest suite
  or label (collapsed until opened; ▶ runs a group), each with its state
  and time, a click opening its source; **Run Tests** (⌥⌘U), **Run Failed
  Tests** (⌥⇧⌘U), **Run Test at Cursor** (⌃⌥⌘U, GoogleTest's `TEST…` above
  the caret), built first; a test's failure and output, GoogleTest's and
  QtTest's failures in the documents.
- **CMake Settings** (right panel): **Run** — the target, the device it runs
  on, its arguments, environment and working folder, how it deploys —
  and **Cache** — the build's variables edited by type, applied by
  configuring; a build not configured yet shows its first configure's `-D`.
- **Devices**: where the folder is (this Mac or its host), an SSH device
  (Settings > Plugins > CMake, or a preset's) or a build extension's
  platform's (the Qt plugin's Android devices). Run deploys first: to an SSH device the program
  alone (into the device's folder) or what the install rules name (to their
  places), through `tar` over ssh; to a platform's device as the platform
  says (Android's: the APK, installed with adb, started with its log
  followed).
- **New Build Folder…** (the Configuration menu): where (relative to the
  project, or absolute), the build type, the generator and the C and C++
  compilers found on the PATH, a toolchain file, prefix paths, search folders
  (before the PATH, in the preset's environment) and cache variables, each
  left to CMake when empty; it adds a configure preset and its build preset
  to CMakeUserPresets.json (yours: keep it out of git) and chooses it.
- **Search Folders** (Settings > Plugins > CMake): before the PATH for every
  task and program.
- **Build extensions**: another plugin adds to the Configuration menu and
  to the devices through Kode's SDK (`<Kode/Sdk/Builds.h>`): the
  [Qt plugin](https://github.com/rask-project/kode-qt)'s New Qt
  Configuration (this Mac, Android) and Qt for Android's devices, its APK
  deployed and started with adb. A project is the extensions'
  `BuildProject`: they write presets through it.
- Where Qt is, is the project's presets' to say: the plugin's configure
  does not find Qt through the PATH nor `Qt6_DIR`.

## In a preset

A configure preset's `vendor` map holds what Kode runs and where, merged
down its `inherits`:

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

`device` may be a platform's, `{"type": "android"}` (with the Qt plugin: the
first device adb lists), or name its `serial`. `deploy.files`: `"install"` (the install rules) or the program
alone (the default); `kill` stops the app still running first. What is
changed in CMake Settings > Run is kept on this Mac and comes first (Reset
goes back to the preset's).

## Layout

- `kode-plugin.json` — the manifest: commands, the status item, the Build
  Output, Tests and CMake Settings pages, the settings and their Devices page.
- `src/` — `BuildOutput` (compilers' and CMake's messages), `Presets`
  (configure and build presets, Kode's vendor map), `CodeModel` and `Cache`
  (CMake's File API), `Commands` (the shells tasks and programs run in, the
  generators and compilers found), `Running` (run settings, devices, the
  commands of running and deploying here and over ssh), `UserPresets`
  (CMakeUserPresets.json's presets), `Testing` (ctest's list, progress and
  JUnit results, the test at the cursor), `CacheSettings`, `OutputLines` and
  `TestList` (the pages' models), `Project` (with `ProjectTests.cpp`) and
  `Projects` (a folder's project and the windows'); `Project` is a
  `BuildProject` and runs the build extensions' platforms.
- `qml/` — `Service` (the commands, the settings), `StatusItem`,
  `OutputPage`, `TestsPage`, `CMakeSettings` with `RunSettings`,
  `DevicesPage`, `BuildFolderSheet`, `PathList`.
- `tests/` — `tst_cmake`: the parsers, the presets, the cache and its edits,
  the output, the commands (with a stand-in `cmake`), real
  projects in `tests/projects` (configured, built and run; Qt where their
  presets say), and, with `KODE_CMAKE_TEST_DEVICE=user@host`, deploying to
  and running on that host as an SSH device.

## Build and test

```sh
cmake -B build -G Ninja -DCMAKE_PREFIX_PATH=/opt/Qt/6.12.0/macos \
  -DKodeSdk_DIR=../kode/build/Qt_6_12_0_for_macOS_Debug/sdk
cmake --build build
ctest --test-dir build --output-on-failure
kode --plugin-folder build/plugin   # or Kode.app/Contents/MacOS/Kode
```

`tools/fetch-sdk.sh` fetches a released SDK instead of a Kode build's.
