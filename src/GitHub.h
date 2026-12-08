#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

/// Signing in to GitHub, and talking to its API as the person signed in.
///
/// Sign-in uses GitHub's device flow: GitHub gives a short code, the person
/// enters it on github.com/login/device and approves; meanwhile the publisher
/// asks every few seconds whether that happened. It goes through Musica
/// Plugin Publisher's OAuth App (owned by musica-org; its client ID is public,
/// there's no secret) and asks for `public_repo` only: making public
/// repositories, releases, forks and pull requests. The token is kept in
/// memory, for this session.
class GitHub : public QObject
{
    Q_OBJECT
    /// "signedOut", "starting" (asking GitHub for a code), "waiting" (for the
    /// person to enter `userCode`), "signedIn", or "failed" (see `error`).
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    /// The code to enter on `verificationUri`, while waiting.
    Q_PROPERTY(QString userCode READ userCode NOTIFY stateChanged)
    Q_PROPERTY(QString verificationUri READ verificationUri NOTIFY stateChanged)
    /// Who is signed in: their GitHub login, display name and picture.
    Q_PROPERTY(QString login READ login NOTIFY stateChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY stateChanged)
    Q_PROPERTY(QString avatarUrl READ avatarUrl NOTIFY stateChanged)
    /// Why signing in failed, for the UI.
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    explicit GitHub(QObject *parent = nullptr);

    QString state() const { return m_state; }
    QString userCode() const { return m_userCode; }
    QString verificationUri() const { return m_verificationUri; }
    QString login() const { return m_login; }
    QString displayName() const { return m_displayName; }
    QString avatarUrl() const { return m_avatarUrl; }
    QString error() const { return m_error; }

    /// Starts signing in: asks GitHub for a code, opens the page to enter it
    /// in the browser and copies it to the clipboard.
    Q_INVOKABLE void signIn();
    /// Stops waiting for the code to be entered.
    Q_INVOKABLE void cancel();
    /// Forgets the token.
    Q_INVOKABLE void signOut();
    /// Opens the page to enter the code again, and copies the code again.
    Q_INVOKABLE void openVerificationPage() const;

    /// GitHub's answer to an API call: `status` is the HTTP status (0 when
    /// GitHub couldn't be reached), `json` the body, `error` what went wrong
    /// (GitHub's message, or the network's) when the status isn't 2xx.
    struct Reply
    {
        int status = 0;
        QJsonDocument json;
        QByteArray body;
        QString error;
        bool ok() const { return status >= 200 && status < 300; }
    };
    using Callback = std::function<void(const Reply &)>;
    /// Calls the REST API as the person signed in: `path` is relative to
    /// https://api.github.com/ (or a full URL, e.g. for uploads), `body` JSON
    /// or raw bytes with `contentType`.
    void api(const QByteArray &method, const QString &path, const QByteArray &body, const Callback &done,
             const QByteArray &contentType = "application/json");

signals:
    void stateChanged();

private:
    void setState(const QString &state, const QString &error = {});
    void poll();
    void fetchUser();
    QNetworkReply *post(const QString &url, const QByteArray &form);

    QNetworkAccessManager *m_network;
    QTimer m_pollTimer;
    QString m_state = QStringLiteral("signedOut");
    QString m_deviceCode, m_userCode, m_verificationUri;
    QString m_token, m_login, m_displayName, m_avatarUrl, m_error;
    int m_generation = 0; ///< bumped by cancel() and signOut(): late answers are dropped
};
