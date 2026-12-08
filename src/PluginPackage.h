#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <QVariantList>

/// The plugin being published: its folder, what its `plugin.json` says, the
/// checks the catalog makes (and a few more), the zip it's sent as, and the
/// catalog details that aren't in `plugin.json` (license, homepage, …).
///
/// The zip is made when the plugin is opened or reloaded, in memory: it's
/// what gets checked, saved and, later, uploaded. Its folder is named after
/// the plugin's id, as the catalog asks (`<id>/plugin.json`, …).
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
    /// The catalog entry it would send (`entries/<id>.json`), with `download`
    /// pointing at `downloadUrl`.
    Q_PROPERTY(QString entry READ entry NOTIFY detailsChanged)
    /// Where the zip will be downloaded from; until it's published, a guess
    /// set by the UI (or a placeholder).
    Q_PROPERTY(QString downloadUrl READ downloadUrl WRITE setDownloadUrl NOTIFY detailsChanged)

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
    QString downloadUrl() const { return m_downloadUrl; }
    void setDownloadUrl(const QString &url);

    /// The zip's bytes, as checked.
    QByteArray zip() const { return m_zip; }
    /// The entry as JSON, for sending.
    QByteArray entryJson() const;

    /// Opens a plugin folder (a path or a file:// URL) and checks it.
    Q_INVOKABLE void open(const QString &folder);
    /// Reads the folder again (after the plugin was changed).
    Q_INVOKABLE void reload();
    /// Looks at Musica's plugins folder again.
    Q_INVOKABLE void rescan();
    /// Saves the zip as `file` (a path or a file:// URL); "" or why it failed.
    Q_INVOKABLE QString saveZip(const QString &file) const;
    /// Opens a folder in the file manager.
    Q_INVOKABLE void showFolder(const QString &folder) const;

signals:
    void changed();
    void detailsChanged();
    void musicaPluginsChanged();

private:
    void setDetail(const QString &key, QString &member, const QString &value);
    void loadDetails();

    QString m_folder;
    QString m_id, m_name, m_version, m_author, m_description;
    int m_api = 0;
    QStringList m_permissions;
    QStringList m_problems, m_warnings;
    QVariantList m_files;
    QByteArray m_zip;
    QString m_sha256;
    QString m_license, m_homepage, m_screenshot, m_musica;
    QString m_downloadUrl;
};
