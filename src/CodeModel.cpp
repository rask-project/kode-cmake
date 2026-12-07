#include "CodeModel.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

QString newestIndex(const QStringList &names)
{
    // The time in their names sorts as text.
    QString newest;
    std::ranges::for_each(names, [&newest](const QString &name) {
        if (name.startsWith(u"index-"_s) && name.endsWith(u".json"_s) && name > newest) {
            newest = name;
        }
    });
    return newest;
}

QString codemodelFile(const QByteArray &index)
{
    const QJsonObject reply{QJsonDocument::fromJson(index)[u"reply"_s].toObject()};
    return reply[u"codemodel-v2"_s][u"jsonFile"_s].toString();
}

QString cacheFile(const QByteArray &index)
{
    const QJsonObject reply{QJsonDocument::fromJson(index)[u"reply"_s].toObject()};
    return reply[u"cache-v2"_s][u"jsonFile"_s].toString();
}

QList<TargetFile> targetFiles(const QByteArray &codemodel)
{
    // Not braces: they would make an array holding the array.
    const QJsonArray configurations = QJsonDocument::fromJson(codemodel)[u"configurations"_s].toArray();
    QList<TargetFile> files;
    if (configurations.isEmpty()) {
        return files;
    }
    // Not braces: they would make an array holding the array.
    const QJsonArray targets = configurations.first()[u"targets"_s].toArray();
    std::ranges::for_each(targets, [&files](const QJsonValue &target) {
        files.append(TargetFile{.name = target[u"name"_s].toString(), .file = target[u"jsonFile"_s].toString()});
    });
    return files;
}

namespace
{

QString firstSource(const QJsonArray &sources, const QString &sourceFolder)
{
    static const QRegularExpression code{u"\\.(c|cc|cpp|cxx|c\\+\\+|m|mm)$"_s};
    const auto found{std::ranges::find_if(sources, [](const auto &source) {
        return !source[u"isGenerated"_s].toBool() && code.match(source[u"path"_s].toString()).hasMatch();
    })};
    if (found == sources.end()) {
        return {};
    }
    const QString path{(*found)[u"path"_s].toString()};
    return QDir::cleanPath(path.startsWith(u'/') || sourceFolder.isEmpty() ? path : sourceFolder + u'/' + path);
}

} // namespace

std::optional<Target> target(const QByteArray &json, const QString &buildFolder, const QString &sourceFolder)
{
    const QJsonDocument document{QJsonDocument::fromJson(json)};
    const QString name{document[u"name"_s].toString()};
    if (name.isEmpty()) {
        return std::nullopt;
    }
    Target found{.name = name, .program = {}, .installed = {}, .source = {}};
    // Not braces: they would make an array holding the array.
    const QJsonArray artifacts = document[u"artifacts"_s].toArray();
    if (document[u"type"_s].toString() != u"EXECUTABLE"_s || artifacts.isEmpty()) {
        return found;
    }
    const QString path{artifacts.first()[u"path"_s].toString()};
    found.program = QDir::cleanPath(path.startsWith(u'/') ? path : buildFolder + u'/' + path);
    found.source = firstSource(document[u"sources"_s].toArray(), sourceFolder);
    const QJsonObject install{document[u"install"_s].toObject()};
    // Not braces: they would make an array holding the array.
    const QJsonArray destinations = install[u"destinations"_s].toArray();
    if (!destinations.isEmpty()) {
        const QString destination{destinations.first()[u"path"_s].toString()};
        const QString prefix{install[u"prefix"_s][u"path"_s].toString()};
        const QString folder{destination.startsWith(u'/') ? destination : prefix + u'/' + destination};
        found.installed = QDir::cleanPath(folder + u'/' + QFileInfo{found.program}.fileName());
    }
    return found;
}

} // namespace kode::cmake
