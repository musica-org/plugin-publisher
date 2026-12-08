#include "src/GitHub.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

namespace {

// Musica Plugin Publisher's OAuth App, owned by musica-org, with the device
// flow turned on. A client ID is public by design; the device flow needs no
// secret.
const QString kClientId = QStringLiteral("Ov23ligZhSZYTUQkFRLU");
const QString kScope = QStringLiteral("public_repo");
const QString kApi = QStringLiteral("https://api.github.com/");
constexpr int kTimeout = 60 * 1000;

QByteArray userAgent()
{
    return QStringLiteral("MusicaPluginPublisher/%1").arg(QCoreApplication::applicationVersion()).toUtf8();
}

} // namespace

GitHub::GitHub(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this))
{
    m_pollTimer.setSingleShot(true);
    connect(&m_pollTimer, &QTimer::timeout, this, &GitHub::poll);
}

void GitHub::setState(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    emit stateChanged();
}

QNetworkReply *GitHub::post(const QString &url, const QByteArray &form)
{
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(kTimeout);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", userAgent());
    return m_network->post(request, form);
}

void GitHub::signIn()
{
    if (m_state == QLatin1String("starting") || m_state == QLatin1String("waiting"))
        return;
    const int generation = ++m_generation;
    setState(QStringLiteral("starting"));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), kClientId);
    form.addQueryItem(QStringLiteral("scope"), kScope);
    QNetworkReply *reply = post(QStringLiteral("https://github.com/login/device/code"),
                                form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || !json.contains(QStringLiteral("device_code"))) {
            const QString why = json.value(QStringLiteral("error_description")).toString(reply->errorString());
            setState(QStringLiteral("failed"), tr("GitHub didn't give a code: %1").arg(why));
            return;
        }
        m_deviceCode = json.value(QStringLiteral("device_code")).toString();
        m_userCode = json.value(QStringLiteral("user_code")).toString();
        m_verificationUri = json.value(QStringLiteral("verification_uri")).toString();
        m_pollTimer.setInterval(json.value(QStringLiteral("interval")).toInt(5) * 1000);
        setState(QStringLiteral("waiting"));
        openVerificationPage();
        m_pollTimer.start();
    });
}

void GitHub::openVerificationPage() const
{
    if (m_userCode.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(m_userCode);
    QDesktopServices::openUrl(QUrl(m_verificationUri));
}

void GitHub::poll()
{
    const int generation = m_generation;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), kClientId);
    form.addQueryItem(QStringLiteral("device_code"), m_deviceCode);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("urn:ietf:params:oauth:grant-type:device_code"));
    QNetworkReply *reply = post(QStringLiteral("https://github.com/login/oauth/access_token"),
                                form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
        const QString token = json.value(QStringLiteral("access_token")).toString();
        const QString error = json.value(QStringLiteral("error")).toString();
        if (!token.isEmpty()) {
            m_token = token;
            m_deviceCode.clear();
            m_userCode.clear();
            fetchUser();
        } else if (error == QLatin1String("authorization_pending") || reply->error() != QNetworkReply::NoError) {
            m_pollTimer.start(); // not entered yet (or a hiccup on the way): ask again
        } else if (error == QLatin1String("slow_down")) {
            m_pollTimer.setInterval(json.value(QStringLiteral("interval")).toInt(m_pollTimer.interval() / 1000 + 5) * 1000);
            m_pollTimer.start();
        } else if (error == QLatin1String("expired_token")) {
            setState(QStringLiteral("failed"), tr("The code expired before it was entered. Sign in again for a new one."));
        } else if (error == QLatin1String("access_denied")) {
            setState(QStringLiteral("failed"), tr("Signing in was cancelled on GitHub."));
        } else {
            setState(QStringLiteral("failed"),
                     tr("GitHub said: %1").arg(json.value(QStringLiteral("error_description")).toString(error)));
        }
    });
}

void GitHub::fetchUser()
{
    const int generation = m_generation;
    api("GET", QStringLiteral("user"), {}, [this, generation](const Reply &r) {
        if (generation != m_generation)
            return;
        if (!r.ok()) {
            m_token.clear();
            setState(QStringLiteral("failed"), tr("Signed in, but GitHub didn't say who you are: %1").arg(r.error));
            return;
        }
        const QJsonObject user = r.json.object();
        m_login = user.value(QStringLiteral("login")).toString();
        m_displayName = user.value(QStringLiteral("name")).toString();
        m_avatarUrl = user.value(QStringLiteral("avatar_url")).toString();
        setState(QStringLiteral("signedIn"));
    });
}

void GitHub::cancel()
{
    if (m_state != QLatin1String("starting") && m_state != QLatin1String("waiting"))
        return;
    ++m_generation;
    m_pollTimer.stop();
    m_deviceCode.clear();
    m_userCode.clear();
    setState(QStringLiteral("signedOut"));
}

void GitHub::signOut()
{
    ++m_generation;
    m_pollTimer.stop();
    m_token.clear();
    m_login.clear();
    m_displayName.clear();
    m_avatarUrl.clear();
    setState(QStringLiteral("signedOut"));
}

void GitHub::api(const QByteArray &method, const QString &path, const QByteArray &body, const Callback &done,
                 const QByteArray &contentType)
{
    QNetworkRequest request{QUrl(path.startsWith(QLatin1String("https://")) ? path : kApi + path)};
    request.setTransferTimeout(kTimeout);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setRawHeader("User-Agent", userAgent());
    if (!m_token.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    if (!body.isEmpty())
        request.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    QNetworkReply *reply = m_network->sendCustomRequest(request, method, body);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        Reply r;
        r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        r.body = reply->readAll();
        r.json = QJsonDocument::fromJson(r.body);
        if (!r.ok()) {
            const QString message = r.json.object().value(QStringLiteral("message")).toString();
            r.error = !message.isEmpty() ? message : reply->errorString();
        }
        done(r);
    });
}
