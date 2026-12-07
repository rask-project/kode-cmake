#include "Commands.h"

#include <QHash>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

// The user's search folders (searchPathVariable) before the PATH.
constexpr auto searchPath{"[ -n \"$KODE_SEARCH_PATH\" ] && PATH=\"$KODE_SEARCH_PATH:$PATH\"; "};

QStringList withoutSystemQt(const QString &redirect)
{
    return {
        u"-c"_s,
        u"kept=; IFS=:; for d in $PATH; do "
        "if { [ -d \"$d/../lib/cmake/Qt6\" ] || [ -d \"$d/../lib/cmake/Qt5\" ]; } && [ ! -x \"$d/cmake\" ]; then :; "
        "else kept=\"${kept:+$kept:}$d\"; fi; done; unset IFS; "
        "PATH=$kept; "_s +
            QString::fromLatin1(searchPath) + u"export PATH; unset Qt6_DIR Qt5_DIR QT_DIR; exec \"$@\" "_s + redirect,
        u"sh"_s,
    };
}

} // namespace

QStringList taskShell()
{
    return withoutSystemQt(u"2>&1"_s);
}

QStringList listShell()
{
    return withoutSystemQt(u"2>/dev/null"_s);
}

QStringList testCommand()
{
    return {
        u"sh"_s,
        u"-c"_s,
        u"CTEST_PARALLEL_LEVEL=${CTEST_PARALLEL_LEVEL:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu)} "
        "exec ctest \"$@\""_s,
        u"ctest"_s,
    };
}

QStringList withNinjaWhenFound(const QStringList &command)
{
    return QStringList{
               u"sh"_s,
               u"-c"_s,
               u"if command -v ninja >/dev/null 2>&1; then exec \"$@\" -G Ninja; fi; exec \"$@\""_s,
               u"sh"_s,
           } +
           command;
}

QStringList programShell()
{
    return {u"-c"_s, QString::fromLatin1(searchPath) + u"export PATH; exec \"$@\" 2>&1"_s, u"sh"_s};
}

QStringList buildToolsCommand()
{
    return listShell() + QStringList{
                             u"sh"_s,
                             u"-c"_s,
                             uR"sh(for g in ninja:Ninja make:'Unix Makefiles' xcodebuild:Xcode; do
  command -v "${g%%:*}" >/dev/null 2>&1 && printf 'generator\t%s\n' "${g#*:}"
done
versioned=$(IFS=:; for d in $PATH; do ls "$d" 2>/dev/null; done | grep -E '^(gcc|g\+\+|clang|clang\+\+)-[0-9]+$' | sort -u)
for c in clang gcc cc $versioned; do
  case $c in *++*) continue;; esac
  p=$(command -v "$c") && printf 'c\t%s\n' "$p"
done
for c in clang++ g++ c++ $versioned; do
  case $c in *++*) p=$(command -v "$c") && printf 'cxx\t%s\n' "$p";; esac
done
exit 0)sh"_s,
                         };
}

QVariantMap buildToolsFrom(QStringView output)
{
    QHash<QString, QStringList> found;
    for (const QStringView line : output.split(u'\n', Qt::SkipEmptyParts)) {
        const qsizetype tab{line.indexOf(u'\t')};
        if (tab <= 0) {
            continue;
        }
        QStringList &list{found[line.left(tab).toString()]};
        if (const QString value{line.sliced(tab + 1).toString()}; !list.contains(value)) {
            list.append(value);
        }
    }
    return {
        {u"searching"_s, false},
        {u"generators"_s, found.value(u"generator"_s)},
        {u"cCompilers"_s, found.value(u"c"_s)},
        {u"cxxCompilers"_s, found.value(u"cxx"_s)},
    };
}

} // namespace kode::cmake
