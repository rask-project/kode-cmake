#include "Running.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

// A Linux process's name, as pkill -x matches it: 15 characters.
QString processName(const QString &program)
{
    return QFileInfo{program}.fileName().left(15);
}

QString sshCommand(const Device &device)
{
    return u"ssh "_s + joinedQuoted(sshOptions(device)) + u' ' + shellQuoted(device.destination);
}

// The vendor map's list of commands: each a line, or the string as typed.
QString commandsText(const QJsonValue &value)
{
    QStringList lines;
    std::ranges::for_each(value.toArray(), [&lines](const QJsonValue &line) { lines.append(line.toString()); });
    return lines.isEmpty() ? value.toString() : lines.join(u'\n');
}

} // namespace

RunSettings runSettingsFrom(const QJsonObject &kode)
{
    const QJsonObject run{kode[u"run"_s].toObject()};
    const QJsonObject deploy{kode[u"deploy"_s].toObject()};
    QStringList arguments;
    // Not braces: they would make an array holding the array.
    const QJsonArray given = run[u"arguments"_s].toArray();
    std::ranges::for_each(given, [&arguments](const QJsonValue &argument) { arguments.append(argument.toString()); });
    const QString typed{run[u"arguments"_s].toString()};
    QStringList environment;
    const QJsonObject variables{run[u"environment"_s].toObject()};
    for (auto variable{variables.constBegin()}; variable != variables.constEnd(); ++variable) {
        environment.append(
            variable.value().isNull() ? variable.key() : variable.key() + u'=' + variable.value().toString()
        );
    }
    QStringList quoted;
    std::ranges::for_each(arguments, [&quoted](const QString &argument) {
        const bool plain{!argument.isEmpty() && !argument.contains(QRegularExpression{u"[\\s'\"\\\\]"_s})};
        quoted.append(plain ? argument : shellQuoted(argument));
    });
    return RunSettings{
        .arguments = typed.isEmpty() ? quoted.join(u' ') : typed,
        .environment = environment,
        .workingDirectory = run[u"workingDirectory"_s].toString(),
        .before = commandsText(deploy[u"before"_s]),
        .after = commandsText(deploy[u"after"_s]),
        .installRules = deploy[u"files"_s].toString() == u"install"_s,
        .kill = deploy[u"kill"_s].toBool(true),
    };
}

QVariantMap toVariant(const RunSettings &settings)
{
    return {
        {u"arguments"_s, settings.arguments},
        {u"environment"_s, settings.environment},
        {u"workingDirectory"_s, settings.workingDirectory},
        {u"before"_s, settings.before},
        {u"after"_s, settings.after},
        {u"installRules"_s, settings.installRules},
        {u"kill"_s, settings.kill},
    };
}

RunSettings runSettingsFrom(const QVariantMap &variant)
{
    return RunSettings{
        .arguments = variant.value(u"arguments"_s).toString(),
        .environment = variant.value(u"environment"_s).toStringList(),
        .workingDirectory = variant.value(u"workingDirectory"_s).toString(),
        .before = variant.value(u"before"_s).toString(),
        .after = variant.value(u"after"_s).toString(),
        .installRules = variant.value(u"installRules"_s).toBool(),
        .kill = variant.value(u"kill"_s, true).toBool(),
    };
}

std::optional<Device> presetDevice(const QJsonObject &kode)
{
    const QJsonObject device{kode[u"device"_s].toObject()};
    const QString type{device[u"type"_s].toString()};
    if (type == u"ssh"_s && !device[u"destination"_s].toString().isEmpty()) {
        const QString destination{device[u"destination"_s].toString()};
        return Device{
            .id = u"preset"_s,
            .name = destination,
            .destination = destination,
            .folder = device[u"folder"_s].toString(),
            .serial = {},
            .platform = {},
            .port = device[u"port"_s].toInt(),
            .kind = DeviceKind::Ssh,
        };
    }
    // A platform's (an extension's: "android"…), by its serial.
    if (!type.isEmpty() && type != u"ssh"_s) {
        const QString serial{device[u"serial"_s].toString()};
        return Device{
            .id = serial.isEmpty() ? u"preset"_s : type + u':' + serial,
            .name = serial.isEmpty() ? type : serial,
            .destination = {},
            .folder = {},
            .serial = serial,
            .platform = type,
            .port = 0,
            .kind = DeviceKind::Platform,
        };
    }
    return std::nullopt;
}

std::optional<Device> sshDevice(const QVariantMap &settings)
{
    const QString name{settings.value(u"name"_s).toString().trimmed()};
    const QString destination{settings.value(u"destination"_s).toString().trimmed()};
    if (destination.isEmpty()) {
        return std::nullopt;
    }
    return Device{
        .id = u"ssh:"_s + (name.isEmpty() ? destination : name),
        .name = name.isEmpty() ? destination : name,
        .destination = destination,
        .folder = settings.value(u"folder"_s).toString().trimmed(),
        .serial = {},
        .platform = {},
        .port = settings.value(u"port"_s).toInt(),
        .kind = DeviceKind::Ssh,
    };
}

QStringList splitArguments(QStringView text)
{
    QStringList words;
    QString word;
    bool inWord{false};
    QChar quote;
    for (qsizetype index{0}; index < text.size(); ++index) {
        const QChar character{text.at(index)};
        const bool escaped{character == u'\\' && quote != u'\'' && index + 1 < text.size()};
        if (escaped) {
            word.append(text.at(++index));
            inWord = true;
        } else if (!quote.isNull()) {
            quote = character == quote ? QChar{} : quote;
            if (!quote.isNull()) {
                word.append(character);
            }
        } else if (character == u'\'' || character == u'"') {
            quote = character;
            inWord = true;
        } else if (character.isSpace()) {
            if (inWord) {
                words.append(std::exchange(word, {}));
            }
            inWord = false;
        } else {
            word.append(character);
            inWord = true;
        }
    }
    if (inWord) {
        words.append(word);
    }
    return words;
}

QString shellQuoted(const QString &text)
{
    QString quoted{text};
    quoted.replace(u"'"_s, u"'\\''"_s);
    return u'\'' + quoted + u'\'';
}

QString joinedQuoted(const QStringList &words)
{
    QStringList quoted;
    std::ranges::for_each(words, [&quoted](const QString &word) { quoted.append(shellQuoted(word)); });
    return quoted.join(u' ');
}

QString environmentCommands(const QStringList &environment)
{
    QString commands;
    std::ranges::for_each(environment, [&commands](const QString &entry) {
        const qsizetype equals{entry.indexOf(u'=')};
        const QString name{(equals < 0 ? entry : entry.left(equals)).trimmed()};
        static const QRegularExpression valid{u"^[A-Za-z_][A-Za-z0-9_]*$"_s};
        if (!valid.match(name).hasMatch()) {
            return;
        }
        commands +=
            equals < 0 ? u"unset %1; "_s.arg(name) : u"export %1=%2; "_s.arg(name, shellQuoted(entry.mid(equals + 1)));
    });
    return commands;
}

QStringList sshOptions(const Device &device)
{
    QStringList options{
        u"-o"_s,
        u"ConnectTimeout=10"_s,
        u"-o"_s,
        u"StrictHostKeyChecking=accept-new"_s,
        // One sign-in for a deploy's steps and the run after.
        u"-o"_s,
        u"ControlMaster=auto"_s,
        u"-o"_s,
        u"ControlPath=/tmp/kode-cmake-%C"_s,
        u"-o"_s,
        u"ControlPersist=120"_s,
    };
    if (device.port > 0) {
        options << u"-p"_s << QString::number(device.port);
    }
    return options;
}

QStringList localRun(const QString &program, const QString &folder, const RunSettings &settings)
{
    const QString script{
        u"cd "_s + shellQuoted(folder) + u" && "_s + environmentCommands(settings.environment) + u"exec \"$@\""_s
    };
    return QStringList{u"sh"_s, u"-c"_s, script, u"sh"_s, program} + splitArguments(settings.arguments);
}

QStringList stagingCommand(const QString &build, const QString &staging)
{
    return {
        u"sh"_s,
        u"-c"_s,
        u"DESTDIR=\"$1\" exec cmake --install \"$2\" ${3:+--prefix \"$3\"}"_s,
        u"stage"_s,
        staging,
        build,
    };
}

QStringList sshDeploy(const Device &device, const Deployment &deployment)
{
    const QString ssh{sshCommand(device)};
    const QString name{QFileInfo{deployment.program}.fileName()};
    QString script{u"set -e; export COPYFILE_DISABLE=1; "_s};
    if (!deployment.before.trimmed().isEmpty()) {
        script += u"ssh -tt "_s + joinedQuoted(sshOptions(device)) + u' ' + shellQuoted(device.destination) + u' ' +
                  shellQuoted(u"set -e\n"_s + deployment.before) + u"; "_s;
    }
    QString prepare;
    if (deployment.kill) {
        prepare += u"pkill -x "_s + shellQuoted(processName(deployment.program)) + u" 2>/dev/null; "_s;
    }
    if (deployment.installRules) {
        // The device's prefix, given: a toolchain's CMAKE_STAGING_PREFIX (a Yocto SDK's sysroot) would win.
        script +=
            u"PREFIX=$(sed -n 's/^CMAKE_INSTALL_PREFIX:[A-Z]*=//p' "_s +
            shellQuoted(deployment.build + u"/CMakeCache.txt"_s) + u"); rm -rf "_s + shellQuoted(deployment.staging) +
            u"; "_s +
            joinedQuoted(
                deployment.stage.isEmpty() ? stagingCommand(deployment.build, deployment.staging) : deployment.stage
            ) +
            u" \"$PREFIX\"; "_s;
        script += ssh + u' ' + shellQuoted(prepare + u"true"_s) + u"; "_s;
        // Files and links only: the device's folders keep their owner and mode.
        script += u"(cd "_s + shellQuoted(deployment.staging) + u" && find . ! -type d | tar -cf - -T -) | "_s + ssh +
                  u' ' + shellQuoted(u"tar -x -o -f - -C /"_s) + u"; "_s;
    } else {
        const QString folder{device.folder.isEmpty() ? u"/tmp"_s : device.folder};
        script += ssh + u' ' + shellQuoted(prepare + u"mkdir -p "_s + shellQuoted(folder)) + u"; "_s;
        script += u"tar -C "_s + shellQuoted(QFileInfo{deployment.program}.path()) + u" -cf - "_s + shellQuoted(name) +
                  u" | "_s + ssh + u' ' + shellQuoted(u"tar -x -o -f - -C "_s + shellQuoted(folder)) + u"; "_s;
    }
    if (!deployment.after.trimmed().isEmpty()) {
        script += u"ssh -tt "_s + joinedQuoted(sshOptions(device)) + u' ' + shellQuoted(device.destination) + u' ' +
                  shellQuoted(u"set -e\n"_s + deployment.after) + u"; "_s;
    }
    script += u"echo "_s + shellQuoted(u"Deployed to "_s + device.name);
    return {u"sh"_s, u"-c"_s, script, u"deploy"_s};
}

QStringList sshRun(const Device &device, const QString &program, const RunSettings &settings)
{
    const QString folder{settings.workingDirectory.isEmpty() ? QFileInfo{program}.path() : settings.workingDirectory};
    const QString remote{
        u"cd "_s + shellQuoted(folder) + u" && "_s + environmentCommands(settings.environment) + u"exec "_s +
        joinedQuoted(QStringList{program} + splitArguments(settings.arguments))
    };
    return QStringList{u"ssh"_s, u"-tt"_s} + sshOptions(device) + QStringList{device.destination, remote};
}

} // namespace kode::cmake
