#pragma once

#include <QStringList>
#include <QStringView>
#include <QVariantMap>

namespace kode::cmake
{

// What runs a task (configure, build, clean): `sh` with these, then the
// command's arguments; its stderr with its stdout, in the order written. For
// now Qt is not found through the system: the PATH's Qt installations (a bin
// beside lib/cmake/Qt6 or Qt5, not cmake's own) and Qt6_DIR, Qt5_DIR, QT_DIR
// are left out, so a project says where Qt is (its presets, its settings).
// Then the user's search folders (searchPathVariable) go before the PATH.
[[nodiscard]] QStringList taskShell();
// As taskShell(), its stderr left out: an output read as data (ctest's JSON).
[[nodiscard]] QStringList listShell();
// What runs ctest: as taskShell(), as many tests at once as the machine has
// cores, unless the preset or CTEST_PARALLEL_LEVEL says otherwise.
[[nodiscard]] QStringList testCommand();

// A first configure's command with `-G Ninja` when ninja is on the PATH
// (where the folder is), else CMake's default generator.
[[nodiscard]] QStringList withNinjaWhenFound(const QStringList &command);

// What runs the target's program: its stderr with its stdout, the search folders first.
[[nodiscard]] QStringList programShell();

// The variable the shells above read the user's search folders from, joined by ':'.
inline constexpr QStringView searchPathVariable{u"KODE_SEARCH_PATH"};

// What prints the generators (ninja, make, xcodebuild) and C and C++
// compilers (clang, gcc, cc and their versioned names) on the PATH, a line each.
[[nodiscard]] QStringList buildToolsCommand();
// {searching: false, generators, cCompilers, cxxCompilers} from its output.
[[nodiscard]] QVariantMap buildToolsFrom(QStringView output);

} // namespace kode::cmake
