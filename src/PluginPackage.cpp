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
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(manifestFile.readAll(), &parseError);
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

    if (!json.contains(QStringLiteral("id")))
        m_warnings.append(tr("plugin.json has no \"id\": the folder's name, “%1”, is used.").arg(m_id));
    if (!kId.match(m_id).hasMatch())
        m_problems.append(tr("The id “%1” can only have letters, digits, “.”, “-” and “_” (up to 64).").arg(m_id));
    if (m_name.isEmpty() || m_name.size() > 64)
        m_problems.append(tr("plugin.json needs a \"name\" of 1 to 64 characters."));
    if (m_author.isEmpty() || m_author.size() > 64)
        m_problems.append(tr("plugin.json needs an \"author\" of 1 to 64 characters: you."));
    if (m_description.isEmpty() || m_description.size() > 300)
        m_problems.append(tr("plugin.json needs a \"description\" of 1 to 300 characters (it has %1).").arg(m_description.size()));
    if (!kVersion.match(m_version).hasMatch())
        m_problems.append(tr("plugin.json needs a \"version\" like 1.0.0 (it has “%1”).").arg(m_version));
    if (m_api < 1)
        m_problems.append(tr("plugin.json needs \"api\": 1, the plugin API it's written for."));
    else if (m_api > kApiVersion)
        m_problems.append(tr("It's written for plugin API %1; Musica only knows up to %2.").arg(m_api).arg(kApiVersion));
    if (json.contains(QStringLiteral("permissions")) && !json.value(QStringLiteral("permissions")).isArray())
        m_problems.append(tr("\"permissions\" in plugin.json must be a list, like [\"network\"]."));
    for (const QString &p : std::as_const(m_permissions)) {
        if (!kPermissions.contains(p))
            m_problems.append(tr("Unknown permission “%1”: use network, library or audio.").arg(p));
        else if (m_permissions.count(p) > 1)
            m_problems.append(tr("The permission “%1” is listed twice.").arg(p));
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
    // In the order of the catalog's README.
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
    // QJsonDocument sorts keys; the catalog doesn't mind, but people read it:
    // write it in order by hand.
    static const QStringList order = {
        QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("author"), QStringLiteral("description"),
        QStringLiteral("version"), QStringLiteral("license"), QStringLiteral("homepage"), QStringLiteral("musica"), QStringLiteral("api"), QStringLiteral("permissions"),
        QStringLiteral("screenshot")};
    QByteArray out = "{\n";
    bool first = true;
    for (const QString &key : order) {
        if (!e.contains(key))
            continue;
        if (!first)
            out += ",\n";
        first = false;
        QByteArray value = QJsonDocument(QJsonArray{e.value(key)}).toJson(QJsonDocument::Compact);
        value = value.mid(1, value.size() - 2); // [x] → x
        out += "    \"" + key.toUtf8() + "\": " + value;
    }
    out += "\n}\n";
    return out;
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
