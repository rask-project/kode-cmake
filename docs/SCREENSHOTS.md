# The guide's images

`docs/images/` holds the README's and the guide's images. They are taken
with Kode's screenshot tooling (`tools/screenshots/docshot.sh` in Kode's
repository, `docs/SCREENSHOTS.md` there): an isolated copy of Kode, its own
settings and home folder, on the demo project `aurora`, in front of a plain
backdrop. Retake them when the UI they show changes.

## Setting up

From Kode's repository, with this one and the Qt plugin beside it, both
built:

```sh
export KODE_DOCS_DIR=/tmp/kode-docs
export KODE_PLUGIN_PATH=$PWD/../kode-cmake/build/plugin:$PWD/../kode-qt/build/plugin
D=tools/screenshots/docshot.sh
$D setup
../kode-cmake/tools/screenshots/demo_project.sh $KODE_DOCS_DIR/home/aurora
(cd $KODE_DOCS_DIR/home/aurora && cmake --preset debug && cmake --build --preset debug)
$D launch && $D backdrop on
```

`demo_project.sh` gives `aurora` a `CMakePresets.json` (Debug and Release,
Qt in `/opt/Qt/6.12.0/macos`; edit it for another Qt) and a QtTest suite,
`tests/tst_forecast`, labelled `forecast`, with one failing case (for the
Tests page).

Shots are 1560×880 windows plus a 28 pt margin; the PNGs are reduced to
256 colors (`docshot.sh png`), the GIF recorded with `record` and made
with `gif` at 1280 px.

## Shot list

| File | What it shows | How |
|---|---|---|
| `overview.png` | A build that succeeded: Build Output, CMake Settings > Run, the status bar's `Debug · aurora` | ⌘B, then the panel button |
| `build.gif` | ⌘B with an error, the error in the document, a click on its line in the Build Output | `Forecast.cpp` line 26 changed to `.presure`; Build Output cleared; `record build 13`, `gif … 0.5 12.5 1280` |
| `errors.png` | The same error underlined, its message under the pointer (source `cmake`) | The pointer on `presure` |
| `tests.png` | The Tests page after ▶: `forecast` opened, `tst_forecast` failed | The typo undone, ⌘B, Tests, ▶, the group opened |

Before committing, check each image for anything personal: paths under
your home folder, host names, device serials, other apps' notifications
(turn on Do Not Disturb while recording).
