#include "src/PluginPackage.h"

#include "app/Paths.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#include <miniz.h>

#include <algorithm>

// Lua is built as C++ (Musica's third_party/lua): its headers, without lua.hpp.
#include <lauxlib.h>
#include <lua.h>

namespace {

// The catalog's rules (musica-org/plugins: tools/check.py) and Musica's
// (app/Plugins.cpp).
constexpr int kApiVersion = 1;
const QStringList kPermissions = {QStringLiteral("network"), QStringLiteral("library"), QStringLiteral("audio")};
constexpr qint64 kMaxZip = 5 * 1024 * 1024;
constexpr qint64 kMaxUnpacked = 4 * kMaxZip;
const QRegularExpression kId(QStringLiteral("^[A-Za-z0-9._-]{1,64}$"));
const QRegularExpression kVersion(QStringLiteral("^\\d+\\.\\d+\\.\\d+([-+][0-9A-Za-z.-]+)?$"));
const QRegularExpression kMusica(QStringLiteral("^\\d+\\.\\d+\\.\\d+$"));

QString localPath(const QString &pathOrUrl)
{
    const QUrl url(pathOrUrl);
    return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
}

QString pluginsFolder()
{
    return Paths::dataDir() + QStringLiteral("/plugins");
}

// "" if `code` compiles as Lua, else Lua's message ("main.lua:12: ...").
QString compileError(const QString &name, const QByteArray &code)
{
    lua_State *L = luaL_newstate();
    if (!L)
        return QStringLiteral("out of memory");
    QString error;
    const QByteArray chunk = '=' + name.toUtf8();
    if (luaL_loadbufferx(L, code.constData(), static_cast<size_t>(code.size()), chunk.constData(), "t") != LUA_OK)
        error = QString::fromUtf8(lua_tostring(L, -1));
    lua_close(L);
    return error;
}

// `object` as JSON that people read: one key a line, indented by `indent`,
// the keys of `order` first in that order, then the rest by name.
// (QJsonDocument would sort them all.)
QByteArray orderedJson(const QJsonObject &object, const QStringList &order, const QByteArray &indent)
{
    QStringList keys;
    for (const QString &key : order)
        if (object.contains(key))
            keys.append(key);
    for (const QString &key : object.keys()) // sorted
        if (!order.contains(key))
            keys.append(key);
    QByteArray out = "{\n";
    for (qsizetype i = 0; i < keys.size(); ++i) {
        // A value alone isn't a JSON document: write it in a list, drop [ ].
        QByteArray value = QJsonDocument(QJsonArray{object.value(keys[i])}).toJson(QJsonDocument::Compact);
        QByteArray name = QJsonDocument(QJsonArray{keys[i]}).toJson(QJsonDocument::Compact);
        out += indent + name.mid(1, name.size() - 2) + ": " + value.mid(1, value.size() - 2);
        out += i + 1 < keys.size() ? ",\n" : "\n";
    }
    out += "}\n";
    return out;
}

} // namespace

PluginPackage::PluginPackage(QObject *parent) : QObject(parent)
{
}

QVariantList PluginPackage::musicaPlugins() const
{
    QVariantList list;
    for (const QFileInfo &dir : QDir(pluginsFolder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile file(dir.filePath() + QStringLiteral("/plugin.json"));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
        list.append(QVariantMap{{QStringLiteral("folder"), dir.absoluteFilePath()},
                                {QStringLiteral("id"), json.value(QStringLiteral("id")).toString(dir.fileName())},
                                {QStringLiteral("name"), json.value(QStringLiteral("name")).toString(dir.fileName())}});
    }
    return list;
}

void PluginPackage::rescan()
{
    emit musicaPluginsChanged();
}

void PluginPackage::showFolder(const QString &folder) const
{
    const QString path = folder.isEmpty() ? pluginsFolder() : localPath(folder);
    QDir().mkpath(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void PluginPackage::open(const QString &folder)
{
    const QString cleaned = QDir::cleanPath(localPath(folder));
    if (cleaned != m_folder) { // another plugin: whatever was being published is dropped
        ++m_publishGeneration;
        m_publishing = false;
        m_publishStatus.clear();
        m_publishError.clear();
        m_pullRequestUrl.clear();
        emit publishChanged();
    }
    m_folder = cleaned;
    reload();
}

void PluginPackage::reload()
{
    m_id.clear(); m_name.clear(); m_version.clear(); m_author.clear(); m_description.clear();
    m_api = 0;
    m_permissions.clear();
    m_manifest.clear();
    m_fieldProblems.clear();
    m_problems.clear();
    m_warnings.clear();
    m_files.clear();
    m_fileData.clear();
    m_zip.clear();
    m_sha256.clear();

    const auto done = [this] {
        loadDetails();
        emit changed();
        emit detailsChanged();
    };
    if (m_folder.isEmpty()) {
        done();
        return;
    }
    const QDir dir(m_folder);

    // plugin.json
    QFile manifestFile(dir.filePath(QStringLiteral("plugin.json")));
    if (!manifestFile.open(QIODevice::ReadOnly)) {
        m_problems.append(tr("There's no plugin.json in this folder: it isn't a plugin."));
        done();
        return;
    }
    const QByteArray manifestData = manifestFile.readAll();
    m_manifest = QString::fromUtf8(manifestData);
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(manifestData, &parseError);
    if (!doc.isObject()) {
        m_problems.append(tr("plugin.json isn't valid JSON: %1").arg(parseError.errorString()));
        done();
        return;
    }
    const QJsonObject json = doc.object();
    const auto text = [&](const char *key) { return json.value(QLatin1String(key)).toString(); };
    m_id = json.contains(QStringLiteral("id")) ? text("id") : QFileInfo(m_folder).fileName();
    m_name = text("name");
    m_version = text("version");
    m_author = text("author");
    m_description = text("description");
    m_api = json.value(QStringLiteral("api")).toInt(0);
    for (const QJsonValue &p : json.value(QStringLiteral("permissions")).toArray())
        m_permissions.append(p.toString());

    // A problem with one field: in the checks, and beside the field.
    const auto problem = [this](const char *field, const QString &text) {
        m_problems.append(text);
        const QString key = QLatin1String(field);
        if (!m_fieldProblems.contains(key))
            m_fieldProblems.insert(key, text);
    };
    if (!json.contains(QStringLiteral("id")))
        m_warnings.append(tr("plugin.json has no \"id\": the folder's name, “%1”, is used.").arg(m_id));
    if (!kId.match(m_id).hasMatch())
        problem("id", tr("The id “%1” can only have letters, digits, “.”, “-” and “_” (up to 64).").arg(m_id));
    if (m_name.isEmpty() || m_name.size() > 64)
        problem("name", tr("plugin.json needs a \"name\" of 1 to 64 characters."));
    if (m_author.isEmpty() || m_author.size() > 64)
        problem("author", tr("plugin.json needs an \"author\" of 1 to 64 characters: you."));
    if (m_description.isEmpty() || m_description.size() > 300)
        problem("description", tr("plugin.json needs a \"description\" of 1 to 300 characters (it has %1).").arg(m_description.size()));
    if (!kVersion.match(m_version).hasMatch())
        problem("version", tr("plugin.json needs a \"version\" like 1.0.0 (it has “%1”).").arg(m_version));
    if (m_api < 1)
        problem("api", tr("plugin.json needs \"api\": 1, the plugin API it's written for."));
    else if (m_api > kApiVersion)
        problem("api", tr("It's written for plugin API %1; Musica only knows up to %2.").arg(m_api).arg(kApiVersion));
    if (json.contains(QStringLiteral("permissions")) && !json.value(QStringLiteral("permissions")).isArray())
        problem("permissions", tr("\"permissions\" in plugin.json must be a list, like [\"network\"]."));
    for (const QString &p : std::as_const(m_permissions)) {
        if (!kPermissions.contains(p))
            problem("permissions", tr("Unknown permission “%1”: use network, library or audio.").arg(p));
        else if (m_permissions.count(p) > 1)
            problem("permissions", tr("The permission “%1” is listed twice.").arg(p));
    }

    // The files: everything but hidden ones, no links, every Lua file compiling.
    struct File { QString path; QByteArray data; };
    QList<File> files;
    QStringList hidden;
    qint64 total = 0;
    QDirIterator it(m_folder, QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        const QString rel = dir.relativeFilePath(info.filePath());
        // Hidden (".git", ".DS_Store", or anything inside one): left out.
        const QStringList parts = rel.split(QLatin1Char('/'));
        const auto hiddenPart = std::find_if(parts.cbegin(), parts.cend(),
                                             [](const QString &p) { return p.startsWith(QLatin1Char('.')); });
        if (hiddenPart != parts.cend()) {
            hidden.append(parts.mid(0, hiddenPart - parts.cbegin() + 1).join(QLatin1Char('/')));
            continue;
        }
        if (info.isSymLink()) {
            m_problems.append(tr("“%1” is a link: the catalog doesn't take links. Put the file itself there.").arg(rel));
            continue;
        }
        if (info.isDir())
            continue;
        QFile f(info.filePath());
        if (!f.open(QIODevice::ReadOnly)) {
            m_problems.append(tr("“%1” can't be read: %2").arg(rel, f.errorString()));
            continue;
        }
        File file{rel, f.readAll()};
        total += file.data.size();
        if (rel.endsWith(QLatin1String(".lua"), Qt::CaseInsensitive))
            if (const QString error = compileError(rel, file.data); !error.isEmpty())
                m_problems.append(tr("Lua error: %1").arg(error));
        files.append(file);
    }
    hidden.removeDuplicates();
    if (!hidden.isEmpty())
        m_warnings.append(tr("Left out of the zip, as hidden: %1").arg(hidden.join(QStringLiteral(", "))));
    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.path < b.path; });
    if (std::none_of(files.cbegin(), files.cend(), [](const File &f) { return f.path == QLatin1String("main.lua"); }))
        m_problems.append(tr("main.lua is missing: it's where a plugin starts."));
    if (std::none_of(files.cbegin(), files.cend(), [](const File &f) { return f.path == QLatin1String("icon.png"); }))
        m_warnings.append(tr("No icon.png: Musica shows the plugin's first letter instead."));
    if (total > kMaxUnpacked)
        m_problems.append(tr("It's %1 MB: the catalog takes up to %2 MB unpacked.")
                              .arg(QString::number(total / 1048576.0, 'f', 1)).arg(kMaxUnpacked / 1048576));
    for (const File &f : std::as_const(files))
    {
        m_files.append(QVariantMap{{QStringLiteral("path"), f.path}, {QStringLiteral("size"), f.data.size()}});
        m_fileData.append({f.path, f.data});
    }

    // The zip: <id>/<file>, in name order, without dates, so the same files
    // always make the same zip (and the same sha256).
    if (kId.match(m_id).hasMatch() && !files.isEmpty()) {
        mz_zip_archive zip{};
        bool ok = mz_zip_writer_init_heap(&zip, 0, 0);
        for (const File &f : std::as_const(files)) {
            if (!ok)
                break;
            const QByteArray name = (m_id + QLatin1Char('/') + f.path).toUtf8();
            ok = mz_zip_writer_add_mem(&zip, name.constData(), f.data.constData(), static_cast<size_t>(f.data.size()),
                                       MZ_BEST_COMPRESSION);
        }
        void *buffer = nullptr;
        size_t size = 0;
        if (ok && mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size)) {
            m_zip = QByteArray(static_cast<const char *>(buffer), static_cast<qsizetype>(size));
            m_sha256 = QString::fromLatin1(QCryptographicHash::hash(m_zip, QCryptographicHash::Sha256).toHex());
        } else {
            m_problems.append(tr("The zip couldn't be made."));
        }
        mz_zip_writer_end(&zip);
        if (m_zip.size() > kMaxZip)
            m_problems.append(tr("The zip is %1 MB: the catalog takes up to %2 MB.")
                                  .arg(QString::number(m_zip.size() / 1048576.0, 'f', 1)).arg(kMaxZip / 1048576));
    }
    done();
}

void PluginPackage::loadDetails()
{
    const Settings settings;
    const QString group = QStringLiteral("publisher/%1/").arg(m_id);
    m_license = settings.value(group + QStringLiteral("license"), QStringLiteral("MIT")).toString();
    m_homepage = settings.value(group + QStringLiteral("homepage")).toString();
    m_screenshot = settings.value(group + QStringLiteral("screenshot")).toString();
    m_musica = settings.value(group + QStringLiteral("musica"), QStringLiteral(MUSICA_VERSION)).toString();
    m_catalogVersion.clear();
    fetchCatalogEntry();
}

void PluginPackage::fetchCatalogEntry()
{
    const QString id = m_id;
    if (id.isEmpty())
        return;
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    // The catalog is public: its entries are read without signing in.
    QNetworkRequest request(QUrl(QStringLiteral("https://raw.githubusercontent.com/musica-org/plugins/master/entries/%1.json")
                                     .arg(QString::fromLatin1(QUrl::toPercentEncoding(id)))));
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        if (id != m_id || reply->error() != QNetworkReply::NoError) // another plugin now, or not in the catalog
            return;
        const QJsonObject entry = QJsonDocument::fromJson(reply->readAll()).object();
        if (entry.value(QStringLiteral("id")).toString() != id)
            return;
        m_catalogVersion = entry.value(QStringLiteral("version")).toString();

        // What was set here for this plugin wins over the catalog's.
        const Settings settings;
        const QString group = QStringLiteral("publisher/%1/").arg(id);
        const auto fill = [&](const QString &key, QString &member) {
            QString value = entry.value(key).toString().trimmed();
            if (settings.contains(group + key) || value.isEmpty())
                return;
            if (key == QLatin1String("homepage") && value == defaultHomepage())
                value.clear(); // the default already
            setDetail(key, member, value);
        };
        fill(QStringLiteral("license"), m_license);
        fill(QStringLiteral("homepage"), m_homepage);
        fill(QStringLiteral("screenshot"), m_screenshot);
        fill(QStringLiteral("musica"), m_musica);
        emit detailsChanged();
    });
}

void PluginPackage::setDetail(const QString &key, QString &member, const QString &value)
{
    const QString v = value.trimmed();
    if (member == v)
        return;
    member = v;
    if (!m_id.isEmpty())
        Settings().setValue(QStringLiteral("publisher/%1/%2").arg(m_id, key), v);
    emit detailsChanged();
}

QString PluginPackage::defaultHomepage() const
{
    return QStringLiteral("https://github.com/musica-org/plugins/tree/master/plugins/%1").arg(m_id);
}

QVariantMap PluginPackage::detailProblems() const
{
    QVariantMap out;
    if (m_license.isEmpty() || m_license.size() > 64)
        out.insert(QStringLiteral("license"), tr("An SPDX license id, like MIT or GPL-3.0-or-later."));
    if (!m_homepage.isEmpty() && !m_homepage.startsWith(QLatin1String("https://")))
        out.insert(QStringLiteral("homepage"), tr("An https:// link."));
    if (!m_screenshot.isEmpty() && !m_screenshot.startsWith(QLatin1String("https://")))
        out.insert(QStringLiteral("screenshot"), tr("An https:// link to a picture."));
    if (!kMusica.match(m_musica).hasMatch())
        out.insert(QStringLiteral("musica"), tr("A Musica version, like %1.").arg(QStringLiteral(MUSICA_VERSION)));
    return out;
}

QByteArray PluginPackage::entryJson() const
{
    QJsonObject e;
    e.insert(QStringLiteral("id"), m_id);
    e.insert(QStringLiteral("name"), m_name);
    e.insert(QStringLiteral("author"), m_author);
    e.insert(QStringLiteral("description"), m_description);
    e.insert(QStringLiteral("version"), m_version);
    e.insert(QStringLiteral("license"), m_license);
    e.insert(QStringLiteral("homepage"), m_homepage.isEmpty() ? defaultHomepage() : m_homepage);
    e.insert(QStringLiteral("musica"), m_musica);
    e.insert(QStringLiteral("api"), m_api);
    e.insert(QStringLiteral("permissions"), QJsonArray::fromStringList(m_permissions));
    if (!m_screenshot.isEmpty())
        e.insert(QStringLiteral("screenshot"), m_screenshot);
    // In the README's order, for people reading it.
    static const QStringList order = {
        QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("author"), QStringLiteral("description"),
        QStringLiteral("version"), QStringLiteral("license"), QStringLiteral("homepage"), QStringLiteral("musica"), QStringLiteral("api"), QStringLiteral("permissions"),
        QStringLiteral("screenshot")};
    return orderedJson(e, order, "    ");
}

QString PluginPackage::entry() const
{
    return m_folder.isEmpty() ? QString() : QString::fromUtf8(entryJson());
}

QString PluginPackage::saveZip(const QString &file) const
{
    if (m_zip.isEmpty())
        return tr("There's no zip to save: fix the problems first.");
    QFile out(localPath(file));
    if (!out.open(QIODevice::WriteOnly) || out.write(m_zip) != m_zip.size())
        return tr("Couldn't save %1: %2").arg(QDir::toNativeSeparators(out.fileName()), out.errorString());
    return {};
}

QStringList PluginPackage::allPermissions() const
{
    return kPermissions;
}

QString PluginPackage::writeManifest(const QByteArray &json)
{
    QFile file(QDir(m_folder).filePath(QStringLiteral("plugin.json")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(json) != json.size())
        return tr("Couldn't save %1: %2").arg(QDir::toNativeSeparators(file.fileName()), file.errorString());
    file.close();
    reload();
    emit musicaPluginsChanged(); // its name or id there may have changed
    return {};
}

QString PluginPackage::setField(const QString &key, const QVariant &value)
{
    static const QStringList fields = {QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("version"),
                                       QStringLiteral("author"), QStringLiteral("description"), QStringLiteral("api"),
                                       QStringLiteral("permissions")};
    if (m_folder.isEmpty() || !fields.contains(key))
        return {};

    // plugin.json as it is (a new one if there's none), with the field changed.
    QJsonObject json;
    QFile file(QDir(m_folder).filePath(QStringLiteral("plugin.json")));
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly))
            return tr("Couldn't read %1: %2").arg(QDir::toNativeSeparators(file.fileName()), file.errorString());
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject())
            return tr("plugin.json isn't valid JSON: fix it in plugin.json below first.");
        json = doc.object();
    }
    const QJsonValue before = json.value(key);
    if (key == QLatin1String("permissions")) {
        QStringList list = value.toStringList();
        list.removeDuplicates();
        // In Musica's order, the way they're listed everywhere.
        std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
            return kPermissions.indexOf(a) < kPermissions.indexOf(b);
        });
        json.insert(key, QJsonArray::fromStringList(list));
    } else if (key == QLatin1String("api")) {
        bool isNumber = false;
        const int api = value.toString().trimmed().toInt(&isNumber);
        if (isNumber)
            json.insert(key, api);
        else
            json.insert(key, value.toString().trimmed()); // the check says what's wrong
    } else {
        const QString text = value.toString().trimmed();
        if (key == QLatin1String("id") && text.isEmpty())
            json.remove(key);
        else
            json.insert(key, text);
    }
    if (json.value(key) == before && file.exists())
        return {};

    // A new id: the catalog details go along (unless the new id has its own),
    // and what was published was under the old one.
    const QString oldId = m_id;
    if (key == QLatin1String("id")) {
        const QString newId = json.value(key).toString(QFileInfo(m_folder).fileName());
        Settings settings;
        const auto keysOf = [&settings](const QString &id) {
            settings.beginGroup(QStringLiteral("publisher/%1").arg(id));
            const QStringList keys = settings.childKeys();
            settings.endGroup();
            return keys;
        };
        if (newId != oldId && !oldId.isEmpty() && keysOf(newId).isEmpty())
            for (const QString &k : keysOf(oldId))
                settings.setValue(QStringLiteral("publisher/%1/%2").arg(newId, k),
                                  settings.value(QStringLiteral("publisher/%1/%2").arg(oldId, k)));
        if (newId != oldId) {
            ++m_publishGeneration;
            m_publishing = false;
            m_publishStatus.clear();
            m_publishError.clear();
            m_pullRequestUrl.clear();
            emit publishChanged();
        }
    }

    static const QStringList order = {QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("version"),
                                      QStringLiteral("author"), QStringLiteral("description"), QStringLiteral("api"),
                                      QStringLiteral("permissions")};
    return writeManifest(orderedJson(json, order, "  "));
}

QString PluginPackage::saveManifest(const QString &text)
{
    if (m_folder.isEmpty())
        return {};
    QJsonParseError error;
    const QByteArray data = text.toUtf8();
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) {
        const int line = int(data.left(error.offset).count('\n')) + 1;
        return tr("It isn't valid JSON (line %1): %2. Nothing was saved.").arg(line).arg(error.errorString());
    }
    if (!doc.isObject())
        return tr("plugin.json must be an object, in { }. Nothing was saved.");
    QByteArray out = data;
    if (!out.endsWith('\n'))
        out += '\n';
    return writeManifest(out); // as written: the person chose its layout
}
