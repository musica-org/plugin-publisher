#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <QVariantList>

class GitHub;
class QNetworkAccessManager;

/// The plugin being published: its folder, what its `plugin.json` says, the
/// checks the catalog makes (and a few more), the zip it's sent as, and the
/// catalog details that aren't in `plugin.json` (license, homepage, …).
///
/// `plugin.json` can be changed from here, a field at a time (`setField()`)
/// or as a whole (`saveManifest()`): it's written to the plugin's folder and
/// the plugin is checked again.
///
/// The zip is made when the plugin is opened or reloaded, in memory: it's
/// what gets checked and saved. Its folder is named after the plugin's id, as
/// the catalog asks (`<id>/plugin.json`, …).
///
/// Publishing (`publish()`, in `Publish.cpp`) sends the plugin's files to the
/// catalog, musica-org/plugins, in a pull request from the person signed in:
/// the folder as `plugins/<id>/` and the entry as `entries/<id>.json`. The
/// catalog's CI packs and publishes the zip once it's merged.
class PluginPackage : public QObject
{
    Q_OBJECT
    /// The plugins in Musica's plugins folder: `{ folder, id, name }`.
    Q_PROPERTY(QVariantList musicaPlugins READ musicaPlugins NOTIFY musicaPluginsChanged)
    /// The folder open, or "".
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    /// From plugin.json (the id defaults to the folder's name).
    Q_PROPERTY(QString id READ id NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString author READ author NOTIFY changed)
    Q_PROPERTY(QString description READ description NOTIFY changed)
    Q_PROPERTY(int api READ api NOTIFY changed)
    Q_PROPERTY(QStringList permissions READ permissions NOTIFY changed)
    /// The permissions a plugin can ask for, as Musica knows them.
    Q_PROPERTY(QStringList allPermissions READ allPermissions CONSTANT)
    /// plugin.json as it is in the folder ("" when there's none).
    Q_PROPERTY(QString manifest READ manifest NOTIFY changed)
    /// What's wrong with plugin.json, by field (id, name, author,
    /// description, version, api, permissions); these are in `problems` too.
    Q_PROPERTY(QVariantMap fieldProblems READ fieldProblems NOTIFY changed)
    /// What stops it from being published, and what only might be wrong.
    Q_PROPERTY(QStringList problems READ problems NOTIFY changed)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY changed)
    /// What goes in the zip: `{ path, size }`, path inside the plugin's folder.
    Q_PROPERTY(QVariantList files READ files NOTIFY changed)
    /// The zip: its size in bytes and sha256 (hex); 0 and "" when there are
    /// problems with the files themselves.
    Q_PROPERTY(qint64 zipSize READ zipSize NOTIFY changed)
    Q_PROPERTY(QString sha256 READ sha256 NOTIFY changed)

    /// Catalog details, remembered per plugin id. `musica` is the oldest
    /// Musica it works with.
    Q_PROPERTY(QString license READ license WRITE setLicense NOTIFY detailsChanged)
    Q_PROPERTY(QString homepage READ homepage WRITE setHomepage NOTIFY detailsChanged)
    Q_PROPERTY(QString screenshot READ screenshot WRITE setScreenshot NOTIFY detailsChanged)
    Q_PROPERTY(QString musica READ musica WRITE setMusica NOTIFY detailsChanged)
    /// What's wrong with the details, by field ("" when fine).
    Q_PROPERTY(QVariantMap detailProblems READ detailProblems NOTIFY detailsChanged)
    /// The catalog entry it would send (`entries/<id>.json`): no `download`
    /// or `sha256`, the catalog fills them in when it publishes the zip.
    Q_PROPERTY(QString entry READ entry NOTIFY detailsChanged)
    /// The version of it in the catalog ("" when it isn't there, or not
    /// known yet). The details not set here yet are filled in from that entry.
    Q_PROPERTY(QString catalogVersion READ catalogVersion NOTIFY detailsChanged)
    /// Where the homepage points when it's left empty: the plugin's folder
    /// in the catalog.
    Q_PROPERTY(QString defaultHomepage READ defaultHomepage NOTIFY changed)

    /// Publishing: whether it's under way, what it's doing, why it failed,
    /// and the pull request it opened (or updated).
    Q_PROPERTY(bool publishing READ publishing NOTIFY publishChanged)
    Q_PROPERTY(QString publishStatus READ publishStatus NOTIFY publishChanged)
    Q_PROPERTY(QString publishError READ publishError NOTIFY publishChanged)
    Q_PROPERTY(QString pullRequestUrl READ pullRequestUrl NOTIFY publishChanged)

public:
    explicit PluginPackage(QObject *parent = nullptr);

    QVariantList musicaPlugins() const;
    QString folder() const { return m_folder; }
    QString id() const { return m_id; }
    QString name() const { return m_name; }
    QString version() const { return m_version; }
    QString author() const { return m_author; }
    QString description() const { return m_description; }
    int api() const { return m_api; }
    QStringList permissions() const { return m_permissions; }
    QStringList allPermissions() const;
    QString manifest() const { return m_manifest; }
    QVariantMap fieldProblems() const { return m_fieldProblems; }
    QStringList problems() const { return m_problems; }
    QStringList warnings() const { return m_warnings; }
    QVariantList files() const { return m_files; }
    qint64 zipSize() const { return m_zip.size(); }
    QString sha256() const { return m_sha256; }

    QString license() const { return m_license; }
    void setLicense(const QString &v) { setDetail(QStringLiteral("license"), m_license, v); }
    QString homepage() const { return m_homepage; }
    void setHomepage(const QString &v) { setDetail(QStringLiteral("homepage"), m_homepage, v); }
    QString screenshot() const { return m_screenshot; }
    void setScreenshot(const QString &v) { setDetail(QStringLiteral("screenshot"), m_screenshot, v); }
    QString musica() const { return m_musica; }
    void setMusica(const QString &v) { setDetail(QStringLiteral("musica"), m_musica, v); }
    QVariantMap detailProblems() const;
    QString entry() const;
    QString defaultHomepage() const;
    QString catalogVersion() const { return m_catalogVersion; }
    bool publishing() const { return m_publishing; }
    QString publishStatus() const { return m_publishStatus; }
    QString publishError() const { return m_publishError; }
    QString pullRequestUrl() const { return m_pullRequestUrl; }

    /// The GitHub account it publishes with.
    void setGitHub(GitHub *github) { m_github = github; }

    /// The zip's bytes, as checked.
    QByteArray zip() const { return m_zip; }
    /// The entry as JSON, for sending.
    QByteArray entryJson() const;

    /// Opens a plugin folder (a path or a file:// URL) and checks it.
    Q_INVOKABLE void open(const QString &folder);
    /// Reads the folder again (after the plugin was changed).
    Q_INVOKABLE void reload();
    /// Changes one field of plugin.json (id, name, author, description,
    /// version, api, permissions), writes it and checks the plugin again; ""
    /// or why it couldn't. An empty id is taken out (the folder's name is
    /// used); a new id takes the catalog details along.
    Q_INVOKABLE QString setField(const QString &key, const QVariant &value);
    /// Replaces plugin.json with `text`, if it's a JSON object, and checks
    /// the plugin again; "" or why it couldn't.
    Q_INVOKABLE QString saveManifest(const QString &text);
    /// Looks at Musica's plugins folder again.
    Q_INVOKABLE void rescan();
    /// Saves the zip as `file` (a path or a file:// URL); "" or why it failed.
    Q_INVOKABLE QString saveZip(const QString &file) const;
    /// Opens a folder in the file manager.
    Q_INVOKABLE void showFolder(const QString &folder) const;
    /// Opens the pull request for the plugin in musica-org/plugins (or
    /// updates the one already open): needs no problems, and signing in.
    Q_INVOKABLE void publish();

signals:
    void changed();
    void detailsChanged();
    void musicaPluginsChanged();
    void publishChanged();

private:
    void setDetail(const QString &key, QString &member, const QString &value);
    void loadDetails();
    /// Reads the plugin's entry in the catalog, if it has one: its version,
    /// and the details this plugin has none remembered for.
    void fetchCatalogEntry();
    QString writeManifest(const QByteArray &json);
    void setPublishStatus(const QString &status);
    void publishFailed(const QString &error);

    QString m_folder;
    QString m_id, m_name, m_version, m_author, m_description;
    int m_api = 0;
    QStringList m_permissions;
    QString m_manifest;
    QVariantMap m_fieldProblems;
    QStringList m_problems, m_warnings;
    QVariantList m_files;
    QList<QPair<QString, QByteArray>> m_fileData; ///< path in the folder, bytes
    QByteArray m_zip;
    QString m_sha256;
    QString m_license, m_homepage, m_screenshot, m_musica;
    QString m_catalogVersion;
    QNetworkAccessManager *m_network = nullptr; ///< for fetchCatalogEntry()
    GitHub *m_github = nullptr;
    bool m_publishing = false;
    QString m_publishStatus, m_publishError, m_pullRequestUrl;
    int m_publishGeneration = 0; ///< bumped when another plugin is opened
};
