// PluginPackage::publish(): the plugin's pull request to the catalog.
//
// Through GitHub's REST API, as the person signed in: fork musica-org/plugins
// (or reuse the fork), make one commit on top of the catalog's master with
// plugins/<id>/ (the files, old ones removed) and entries/<id>.json, put it
// on the fork's branch plugin/<id>, and open a pull request from it, or, when
// one is already open from that branch, update it. No git, nothing on disk.

#include "src/GitHub.h"
#include "src/PluginPackage.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QTimer>

#include <memory>

namespace {

const QString kCatalog = QStringLiteral("repos/musica-org/plugins/");
const QString kBranch = QStringLiteral("master");
constexpr int kForkTries = 30; // a new fork can take a while to be ready
constexpr int kForkWait = 2000;

struct Job
{
    int generation = 0;
    QString id, name, version, description, login;
    QStringList permissions;
    QList<QPair<QString, QByteArray>> files; // path in the repository, bytes
    QString baseCommit, baseTree;
    QStringList oldFiles;   // plugins/<id>/… on master now
    bool inCatalog = false; // there's an entry already
    QString fork;           // "you/plugins"
    QJsonArray tree;
    int forkTries = 0;
    std::function<void()> next; // the step after sending the blobs
};

QString decodeContent(const QJsonObject &json)
{
    return QString::fromUtf8(QByteArray::fromBase64(json.value(QStringLiteral("content")).toString().toLatin1()));
}

} // namespace

void PluginPackage::setPublishStatus(const QString &status)
{
    m_publishStatus = status;
    emit publishChanged();
}

void PluginPackage::publishFailed(const QString &error)
{
    m_publishing = false;
    m_publishStatus.clear();
    m_publishError = error;
    emit publishChanged();
}

void PluginPackage::publish()
{
    if (m_publishing || !m_github || m_github->state() != QLatin1String("signedIn") || !m_problems.isEmpty()
        || m_fileData.isEmpty() || !detailProblems().isEmpty())
        return;
    auto job = std::make_shared<Job>();
    job->generation = ++m_publishGeneration;
    job->id = m_id;
    job->name = m_name;
    job->version = m_version;
    job->description = m_description;
    job->permissions = m_permissions;
    job->login = m_github->login();
    for (const auto &[path, data] : std::as_const(m_fileData))
        job->files.append({QStringLiteral("plugins/%1/%2").arg(m_id, path), data});
    job->files.append({QStringLiteral("entries/%1.json").arg(m_id), entryJson()});

    m_publishing = true;
    m_publishError.clear();
    m_pullRequestUrl.clear();
    setPublishStatus(tr("looking at the catalog..."));

    GitHub *gh = m_github;
    // Every answer first checks the job is still the current one, and fails
    // the whole thing on an error.
    const auto live = [this, job] { return job->generation == m_publishGeneration; };
    const auto step = [this, live](const QString &what, auto then) {
        return [this, live, what, then](const GitHub::Reply &r) {
            if (!live())
                return;
            if (!r.ok()) {
                publishFailed(r.status == 0 ? tr("%1: GitHub couldn't be reached (%2).").arg(what, r.error)
                                            : tr("%1: GitHub said “%2”.").arg(what, r.error));
                return;
            }
            then(r.json.object());
        };
    };

    // 7. The pull request (or the one already open, now updated).
    const auto openPullRequest = [this, gh, job, live, step] {
        setPublishStatus(tr("opening the pull request..."));
        QJsonObject pr;
        pr.insert(QStringLiteral("title"), job->inCatalog ? tr("Update %1 to %2").arg(job->name, job->version)
                                                          : tr("Add %1 %2").arg(job->name, job->version));
        pr.insert(QStringLiteral("head"), job->fork.section(QLatin1Char('/'), 0, 0) + QStringLiteral(":plugin/") + job->id);
        pr.insert(QStringLiteral("base"), kBranch);
        pr.insert(QStringLiteral("maintainer_can_modify"), true);
        pr.insert(QStringLiteral("body"),
                  QStringLiteral("%1\n\n**Permissions:** %2\n\nPublished with [Musica Plugin Publisher](https://github.com/musica-org/plugin-publisher).")
                      .arg(job->description,
                           job->permissions.isEmpty() ? QStringLiteral("none") : job->permissions.join(QStringLiteral(", "))));
        gh->api("POST", kCatalog + QStringLiteral("pulls"), QJsonDocument(pr).toJson(QJsonDocument::Compact),
                [this, gh, job, live, step](const GitHub::Reply &r) {
                    if (!live())
                        return;
                    const auto done = [this](const QString &url) {
                        m_publishing = false;
                        m_pullRequestUrl = url;
                        m_publishStatus.clear();
                        emit publishChanged();
                    };
                    if (r.ok())
                        return done(r.json.object().value(QStringLiteral("html_url")).toString());
                    if (r.status != 422)
                        return publishFailed(tr("Opening the pull request: GitHub said “%1”.").arg(r.error));
                    // Already open from this branch: it now has the new commit.
                    const QString head = job->fork.section(QLatin1Char('/'), 0, 0) + QStringLiteral(":plugin/") + job->id;
                    gh->api("GET", kCatalog + QStringLiteral("pulls?state=open&head=") + head, {},
                            [this, live, done](const GitHub::Reply &open) {
                                if (!live())
                                    return;
                                const QJsonArray list = open.json.array();
                                if (!open.ok() || list.isEmpty())
                                    return publishFailed(tr("GitHub didn't open the pull request, and there's none open for this plugin."));
                                done(list.first().toObject().value(QStringLiteral("html_url")).toString());
                            });
                });
    };

    // 6. The fork's branch plugin/<id> on the commit (moved there if it exists).
    const auto setBranch = [this, gh, job, live, openPullRequest](const QString &commit) {
        setPublishStatus(tr("updating your branch..."));
        QJsonObject ref{{QStringLiteral("ref"), QStringLiteral("refs/heads/plugin/") + job->id},
                        {QStringLiteral("sha"), commit}};
        gh->api("POST", QStringLiteral("repos/%1/git/refs").arg(job->fork), QJsonDocument(ref).toJson(QJsonDocument::Compact),
                [this, gh, job, live, openPullRequest, commit](const GitHub::Reply &r) {
                    if (!live())
                        return;
                    if (r.ok())
                        return openPullRequest();
                    if (r.status != 422)
                        return publishFailed(tr("Making your branch: GitHub said “%1”.").arg(r.error));
                    QJsonObject move{{QStringLiteral("sha"), commit}, {QStringLiteral("force"), true}};
                    gh->api("PATCH", QStringLiteral("repos/%1/git/refs/heads/plugin/%2").arg(job->fork, job->id),
                            QJsonDocument(move).toJson(QJsonDocument::Compact),
                            [this, live, openPullRequest](const GitHub::Reply &moved) {
                                if (!live())
                                    return;
                                if (!moved.ok())
                                    return publishFailed(tr("Updating your branch: GitHub said “%1”.").arg(moved.error));
                                openPullRequest();
                            });
                });
    };

    // 5. The tree (the catalog's, with the plugin's files in, old ones out)
    // and its commit.
    const auto commit = [this, gh, job, step, setBranch] {
        setPublishStatus(tr("making the commit..."));
        for (const QString &old : std::as_const(job->oldFiles))
            if (std::none_of(job->files.cbegin(), job->files.cend(), [&](const auto &f) { return f.first == old; }))
                job->tree.append(QJsonObject{{QStringLiteral("path"), old}, {QStringLiteral("mode"), QStringLiteral("100644")},
                                             {QStringLiteral("type"), QStringLiteral("blob")}, {QStringLiteral("sha"), QJsonValue::Null}});
        QJsonObject tree{{QStringLiteral("base_tree"), job->baseTree}, {QStringLiteral("tree"), job->tree}};
        gh->api("POST", QStringLiteral("repos/%1/git/trees").arg(job->fork), QJsonDocument(tree).toJson(QJsonDocument::Compact),
                step(tr("Making the commit"), [gh, job, step, setBranch](const QJsonObject &made) {
                    const QString message = job->inCatalog ? QStringLiteral("feat: update %1 to %2").arg(job->name, job->version)
                                                           : QStringLiteral("feat: add %1 %2").arg(job->name, job->version);
                    QJsonObject c{{QStringLiteral("message"), message},
                                  {QStringLiteral("tree"), made.value(QStringLiteral("sha")).toString()},
                                  {QStringLiteral("parents"), QJsonArray{job->baseCommit}}};
                    gh->api("POST", QStringLiteral("repos/%1/git/commits").arg(job->fork), QJsonDocument(c).toJson(QJsonDocument::Compact),
                            step(tr("Making the commit"), [setBranch](const QJsonObject &done) {
                                setBranch(done.value(QStringLiteral("sha")).toString());
                            }));
                }));
    };

    // 4. The files, one blob each, one after the other.
    const auto sendBlobs = std::make_shared<std::function<void(int)>>();
    *sendBlobs = [this, gh, job, step, commit, sendBlobs](int i) {
        if (i == job->files.size())
            return commit();
        setPublishStatus(tr("sending the files (%1 of %2)...").arg(i + 1).arg(job->files.size()));
        QJsonObject blob{{QStringLiteral("content"), QString::fromLatin1(job->files[i].second.toBase64())},
                         {QStringLiteral("encoding"), QStringLiteral("base64")}};
        gh->api("POST", QStringLiteral("repos/%1/git/blobs").arg(job->fork), QJsonDocument(blob).toJson(QJsonDocument::Compact),
                step(tr("Sending %1").arg(job->files[i].first), [job, sendBlobs, i](const QJsonObject &made) {
                    job->tree.append(QJsonObject{{QStringLiteral("path"), job->files[i].first},
                                                 {QStringLiteral("mode"), QStringLiteral("100644")},
                                                 {QStringLiteral("type"), QStringLiteral("blob")},
                                                 {QStringLiteral("sha"), made.value(QStringLiteral("sha")).toString()}});
                    (*sendBlobs)(i + 1);
                }));
    };

    // 3. The fork: made (or found) by GitHub, waited for until it answers,
    // then brought up to date with the catalog.
    const auto waitForFork = std::make_shared<std::function<void()>>();
    *waitForFork = [this, gh, job, live, sendBlobs, waitForFork] {
        gh->api("GET", QStringLiteral("repos/%1/branches/%2").arg(job->fork, kBranch), {},
                [this, gh, job, live, sendBlobs, waitForFork](const GitHub::Reply &r) {
                    if (!live())
                        return;
                    if (!r.ok()) {
                        if (++job->forkTries >= kForkTries)
                            return publishFailed(tr("Your copy of the catalog (%1) isn't ready on GitHub yet. Try again in a minute.").arg(job->fork));
                        QTimer::singleShot(kForkWait, this, [waitForFork] { (*waitForFork)(); });
                        return;
                    }
                    QJsonObject sync{{QStringLiteral("branch"), kBranch}};
                    gh->api("POST", QStringLiteral("repos/%1/merge-upstream").arg(job->fork), QJsonDocument(sync).toJson(QJsonDocument::Compact),
                            [live, sendBlobs](const GitHub::Reply &) {
                                // Not up to date is fine too: the commit is made on the catalog's own master.
                                if (live())
                                    (*sendBlobs)(0);
                            });
                });
    };
    const auto fork = [this, gh, job, step, waitForFork] {
        setPublishStatus(tr("making your copy of the catalog..."));
        QJsonObject body{{QStringLiteral("default_branch_only"), true}};
        gh->api("POST", kCatalog + QStringLiteral("forks"), QJsonDocument(body).toJson(QJsonDocument::Compact),
                step(tr("Making your copy of the catalog"), [this, job, waitForFork](const QJsonObject &made) {
                    job->fork = made.value(QStringLiteral("full_name")).toString();
                    setPublishStatus(tr("waiting for your copy of the catalog (%1)...").arg(job->fork));
                    (*waitForFork)();
                }));
    };

    // 2. Is it in the catalog already, and at which version?
    const auto lookAtEntry = [this, gh, job, step, fork] {
        if (!job->inCatalog)
            return fork();
        gh->api("GET", kCatalog + QStringLiteral("contents/entries/%1.json?ref=%2").arg(job->id, kBranch), {},
                step(tr("Reading the catalog's entry"), [this, job, fork](const QJsonObject &file) {
                    const QJsonObject entry = QJsonDocument::fromJson(decodeContent(file).toUtf8()).object();
                    const QString version = entry.value(QStringLiteral("version")).toString();
                    if (version == job->version)
                        return publishFailed(tr("%1 %2 is in the catalog already. Raise \"version\" in plugin.json to publish a new one.")
                                                 .arg(job->name, version));
                    fork();
                }));
    };

    // 1. The catalog's master: its commit, and the files in it.
    gh->api("GET", kCatalog + QStringLiteral("git/ref/heads/") + kBranch, {},
            step(tr("Looking at the catalog"), [gh, job, step, lookAtEntry](const QJsonObject &ref) {
                job->baseCommit = ref.value(QStringLiteral("object")).toObject().value(QStringLiteral("sha")).toString();
                gh->api("GET", kCatalog + QStringLiteral("git/commits/") + job->baseCommit, {},
                        step(tr("Looking at the catalog"), [gh, job, step, lookAtEntry](const QJsonObject &c) {
                            job->baseTree = c.value(QStringLiteral("tree")).toObject().value(QStringLiteral("sha")).toString();
                            gh->api("GET", kCatalog + QStringLiteral("git/trees/%1?recursive=1").arg(job->baseTree), {},
                                    step(tr("Looking at the catalog"), [job, lookAtEntry](const QJsonObject &tree) {
                                        const QString folder = QStringLiteral("plugins/%1/").arg(job->id);
                                        const QString entry = QStringLiteral("entries/%1.json").arg(job->id);
                                        for (const QJsonValue &v : tree.value(QStringLiteral("tree")).toArray()) {
                                            const QJsonObject item = v.toObject();
                                            const QString path = item.value(QStringLiteral("path")).toString();
                                            if (item.value(QStringLiteral("type")) == QLatin1String("blob") && path.startsWith(folder))
                                                job->oldFiles.append(path);
                                            if (path == entry)
                                                job->inCatalog = true;
                                        }
                                        lookAtEntry();
                                    }));
                        }));
            }));
}
