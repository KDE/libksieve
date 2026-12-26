/*
    SPDX-FileCopyrightText: 2010 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
    SPDX-FileContributor: Volker Krause <volker.krause@kdab.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "session.h"

#include "sessionthread_p.h"
#include "sessionuiproxy.h"
#include "sievejob_p.h"

#include "kmanagersieve_debug.h"
#include <KLocalizedString>
#include <QPointer>
#include <QRegularExpression>
#include <QUrlQuery>

using namespace Qt::Literals::StringLiterals;
using namespace KManageSieve;

Q_DECLARE_METATYPE(KManageSieve::AuthDetails)
Q_DECLARE_METATYPE(KManageSieve::Response)

static std::unique_ptr<SessionUiProxy> s_uiProxy = std::make_unique<SessionUiProxy>();

void Session::setUiProxy(std::unique_ptr<SessionUiProxy> proxy)
{
    s_uiProxy = proxy ? std::move(proxy) : std::make_unique<SessionUiProxy>();
}

static std::chrono::milliseconds s_timeout = std::chrono::seconds(30);

void Session::setTimeout(std::chrono::milliseconds timeout)
{
    s_timeout = timeout;
}

Session::Session(QObject *parent)
    : QObject(parent)
    , m_thread(new SessionThread(this))
{
    qRegisterMetaType<KManageSieve::AuthDetails>();
    qRegisterMetaType<KManageSieve::Response>();

    static int counter = 0;
    setObjectName(QLatin1StringView("session") + QString::number(++counter));

    connect(m_thread, &SessionThread::responseReceived, this, &Session::processResponse);
    connect(m_thread, &SessionThread::error, this, &Session::setErrorMessage);
    connect(m_thread, &SessionThread::authenticationDone, this, &Session::authenticationDone);
    connect(m_thread, &SessionThread::sslError, this, &Session::sslError, Qt::BlockingQueuedConnection);
    connect(m_thread, &SessionThread::sslDone, this, &Session::sslDone);
    connect(m_thread, &SessionThread::socketDisconnected, this, [this]() {
        if (m_aborting) {
            return;
        }
        m_timeout.stop();
        m_state = None;
        m_connected = false;
        m_disconnected = true;
        failJobs();
    });
    connect(m_thread, &SessionThread::aborted, this, [this]() {
        m_aborting = false;
        m_disconnected = true;
        if (!m_jobs.isEmpty()) {
            connectToHost(m_url);
        }
    });

    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, &Session::timedOut);
    connect(m_thread, &SessionThread::activity, this, [this]() {
        if (m_timeout.isActive()) {
            startTimeout();
        }
    });
}

Session::~Session()
{
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << Q_FUNC_INFO;
    delete m_thread;
    if (m_currentJob) {
        m_jobs.prepend(m_currentJob);
    }
    for (SieveJob *job : std::as_const(m_jobs)) {
        job->d->mCommands.clear();
        delete job;
    }
}

void Session::connectToHost(const QUrl &url)
{
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << "connect to host url: " << url;
    m_url = url;
    m_disconnected = false;
    m_supportsStartTls = false;
    m_saslMethods.clear();
    m_implementation.clear();
    m_protocolVersion.clear();
    m_thread->connectToHost(url);
    m_state = PreTlsCapabilities;
    startTimeout();
}

void Session::disconnectFromHost(bool sendLogout)
{
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << "sendLogout=" << sendLogout;
    m_state = None;
    // The jobs fail once the socket is disconnected.
    m_thread->disconnectFromHost(sendLogout);
    startTimeout();
}

void Session::startTimeout()
{
    if (!m_disconnected && !m_aborting) {
        m_timeout.start(s_timeout);
    }
}

void Session::timedOut()
{
    qCWarning(KMANAGERSIEVE_LOG) << objectName() << "No reaction from" << m_url.host();
    if (m_currentJob) {
        m_jobs.prepend(m_currentJob);
        m_currentJob = nullptr;
    }
    for (SieveJob *job : std::as_const(m_jobs)) {
        if (job->errorString().isEmpty()) {
            job->setErrorMessage(i18n("The server did not respond in time."));
        }
    }
    abort();
    failJobs();
}

void Session::failJobs()
{
    if (m_currentJob) {
        m_jobs.prepend(m_currentJob);
        m_currentJob = nullptr;
    }
    // Jobs can be killed or scheduled while reporting the errors.
    const QList<QPointer<SieveJob>> jobs(m_jobs.cbegin(), m_jobs.cend());
    for (const auto &job : jobs) {
        if (!job || !m_jobs.removeOne(job)) {
            continue;
        }
        if (job->errorString().isEmpty()) {
            job->setErrorMessage(i18n("The connection to the Sieve server was lost."));
        }
        failJob(job);
    }
}

void Session::failJob(const QPointer<SieveJob> &job)
{
    job->d->killed();
    if (job) {
        job->d->mCommands.clear();
        job->deleteLater();
    }
}

void Session::processResponse(const KManageSieve::Response &response, const QByteArray &data)
{
    if (m_aborting) {
        return;
    }
    if (response.operationResult() == Response::Bye) {
        // Servers also say goodbye to idle clients.
        if (m_currentJob || !m_jobs.isEmpty()) {
            setErrorMessage(QAbstractSocket::UnknownSocketError,
                            i18n("The server closed the connection: %1", QString::fromUtf8(data.isEmpty() ? response.action() : data)));
        }
        return;
    }
    switch (m_state) {
    // should probably be refactored into a capability job
    case PreTlsCapabilities:
    case PostTlsCapabilities:
        if (response.type() == Response::Action) {
            if (response.operationSuccessful()) {
                qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Sieve server ready & awaiting authentication.";
                if (m_state == PreTlsCapabilities) {
                    if (!allowUnencrypted() && !QSslSocket::supportsSsl()) {
                        setErrorMessage(QAbstractSocket::UnknownSocketError, i18n("Cannot use TLS since the underlying Qt library does not support it."));
                        disconnectFromHost();
                        return;
                    }
                    // Don't time out while the user decides.
                    m_timeout.stop();
                    const bool startTls = allowUnencrypted() || m_supportsStartTls || s_uiProxy->startTlsNonetheless(m_url.host());
                    if (m_aborting) {
                        return;
                    }
                    startTimeout();
                    if (!startTls) {
                        setErrorMessage(QAbstractSocket::UnknownSocketError, i18n("TLS encryption requested, but not supported by server."));
                        disconnectFromHost();
                        return;
                    }

                    // Never continue unencrypted if TLS was requested.
                    if (!allowUnencrypted() || (m_supportsStartTls && QSslSocket::supportsSsl())) {
                        m_state = StartTls;
                        sendData("STARTTLS");
                    } else {
                        m_state = Authenticating;
                        m_thread->startAuthentication(requestedSaslMethod());
                    }
                } else {
                    m_state = Authenticating;
                    m_thread->startAuthentication(requestedSaslMethod());
                }
            } else {
                setErrorMessage(QAbstractSocket::UnknownSocketError,
                                i18n("The server refused the connection: %1", QString::fromUtf8(data.isEmpty() ? response.action() : data)));
                disconnectFromHost(false);
            }
        } else if (response.key().compare("IMPLEMENTATION", Qt::CaseInsensitive) == 0) {
            m_implementation = QString::fromLatin1(response.value());
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Connected to Sieve server: " << response.value();
        } else if (response.key().compare("SASL", Qt::CaseInsensitive) == 0) {
            m_saslMethods = QString::fromLatin1(response.value()).split(u' ', Qt::SkipEmptyParts);
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Server SASL authentication methods: " << m_saslMethods;
        } else if (response.key().compare("SIEVE", Qt::CaseInsensitive) == 0) {
            // Save script capabilities
            m_sieveExtensions = QString::fromLatin1(response.value()).split(u' ', Qt::SkipEmptyParts);
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Server script capabilities: " << m_sieveExtensions;
        } else if (response.key().compare("STARTTLS", Qt::CaseInsensitive) == 0) {
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Server supports TLS";
            m_supportsStartTls = true;
        } else if (response.key().compare("VERSION", Qt::CaseInsensitive) == 0) {
            m_protocolVersion = QString::fromLatin1(response.value());
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Server protocol version: " << m_protocolVersion;
        } else {
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Unrecognised key " << response.key();
        }
        break;
    case StartTls:
        if (response.operationSuccessful()) {
            m_thread->startSsl();
            m_state = None;
        } else {
            setErrorMessage(QAbstractSocket::UnknownSocketError,
                            i18n("The server does not seem to support TLS. Disable TLS if you want to connect without encryption."));
            disconnectFromHost();
        }
        break;
    case Authenticating:
        m_thread->continueAuthentication(response, data);
        break;
    default:
        if (m_currentJob) {
            // The result can be shown in a dialog.
            m_timeout.stop();
            if (m_currentJob->d->handleResponse(response, data)) {
                m_currentJob = nullptr;
                QMetaObject::invokeMethod(this, &Session::executeNextJob, Qt::QueuedConnection);
            } else {
                startTimeout();
            }
            break;
        } else {
            // we can get here in the kill current job case
            if (response.operationResult() != Response::Other) {
                QMetaObject::invokeMethod(this, &Session::executeNextJob, Qt::QueuedConnection);
                return;
            }
        }
        qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Unhandled response! state=" << m_state << "response=" << response.key() << response.value()
                                   << response.extra() << data;
    }
}

void Session::scheduleJob(SieveJob *job)
{
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << Q_FUNC_INFO << job;
    m_jobs.enqueue(job);
    QMetaObject::invokeMethod(this, &Session::executeNextJob, Qt::QueuedConnection);
}

void Session::killJob(SieveJob *job, KJob::KillVerbosity verbosity)
{
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << Q_FUNC_INFO << "job " << job << " m_currentJob " << m_currentJob << " verbosity " << verbosity;
    const bool running = m_currentJob == job;
    if (running) {
        m_currentJob = nullptr;
    } else {
        m_jobs.removeAll(job);
    }
    if (verbosity == KJob::EmitResult) {
        job->d->killed();
    }
    job->d->mCommands.clear();
    job->deleteLater();
    // The response could be mistaken for the one of the next job, or never arrive.
    if (running || (!m_connected && !m_disconnected && m_jobs.isEmpty())) {
        abort();
    }
}

void Session::abort()
{
    if (m_aborting) {
        return;
    }
    m_aborting = true;
    m_timeout.stop();
    m_connected = false;
    m_state = None;
    m_thread->abort();
}

void Session::executeNextJob()
{
    if (!m_connected || m_state != None || m_currentJob) {
        return;
    }
    if (m_jobs.isEmpty()) {
        m_timeout.stop();
        return;
    }
    // Servers which know CHECKSCRIPT must announce their version (RFC 5804, section 1.7)
    if (m_protocolVersion.isEmpty() && m_jobs.head()->d->mCommands.top() == SieveJob::Private::Check) {
        // The result can be shown in a dialog.
        m_timeout.stop();
        const QPointer<SieveJob> job(m_jobs.dequeue());
        job->setErrorMessage(i18n("The server does not support checking scripts."));
        failJob(job);
        QMetaObject::invokeMethod(this, &Session::executeNextJob, Qt::QueuedConnection);
        return;
    }
    m_currentJob = m_jobs.dequeue();
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << Q_FUNC_INFO << "running job" << m_currentJob;
    m_currentJob->d->run(this);
    startTimeout();
}

bool Session::disconnected() const
{
    return m_disconnected;
}

QStringList Session::sieveExtensions() const
{
    return m_sieveExtensions;
}

bool Session::requestCapabilitiesAfterStartTls() const
{
    // Cyrus didn't send CAPABILITIES after STARTTLS until 2.3.11, which is
    // not standard conform, but we need to support that anyway.
    // m_implementation looks like this 'Cyrus timsieved v2.2.12' for Cyrus btw.
    QRegularExpression regExp(u"Cyrus\\stimsieved\\sv(\\d+)\\.(\\d+)\\.(\\d+)([-\\w]*)"_s, QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch matchExpression = regExp.match(m_implementation);
    if (matchExpression.hasMatch()) {
        const int major = matchExpression.captured(1).toInt();
        const int minor = matchExpression.captured(2).toInt();
        const int patch = matchExpression.captured(3).toInt();
        const QString vendor = matchExpression.captured(4);
        if (major < 2 || (major == 2 && (minor < 3 || (minor == 3 && patch < 11))) || (vendor == QLatin1StringView("-kolab-nocaps"))) {
            qCDebug(KMANAGERSIEVE_LOG) << objectName() << "Enabling compat mode for Cyrus < 2.3.11 or Cyrus marked as \"kolab-nocaps\"";
            return true;
        }
    }
    return false;
}

void Session::sendData(const QByteArray &data)
{
    m_thread->sendData(data);
}

QStringList Session::requestedSaslMethod() const
{
    const QString m = QUrlQuery(m_url).queryItemValue(u"x-mech"_s);
    if (!m.isEmpty()) {
        return QStringList(m);
    }
    return m_saslMethods;
}

KManageSieve::AuthDetails Session::requestAuthDetails(const QUrl &url)
{
    AuthDetails ad{url.userName(), url.password(), false};
    m_timeout.stop();
    ad.valid = !m_aborting && s_uiProxy->requestCredentials(url.host(), ad.username, ad.password);
    if (!ad.valid) {
        // Not shown, the user knows when canceling the dialog.
        for (SieveJob *job : std::as_const(m_jobs)) {
            job->setErrorMessage(i18n("No username or password was provided."));
        }
    }
    startTimeout();
    return ad;
}

void Session::authenticationDone()
{
    if (m_aborting) {
        return;
    }
    m_state = None;
    m_connected = true;
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << "authentication done, ready to execute jobs";
    QMetaObject::invokeMethod(this, &Session::executeNextJob, Qt::QueuedConnection);
}

void Session::sslError(const QSslSocket *socket)
{
    if (m_aborting) {
        return;
    }
    m_timeout.stop();
    const bool ignore = s_uiProxy->ignoreSslErrors(socket);
    startTimeout();
    if (ignore) {
        sslDone();
        return;
    }
    QStringList messages;
    const auto errors = socket->sslHandshakeErrors();
    for (const auto &error : errors) {
        messages.append(error.errorString());
    }
    // Only for the jobs, the user already knows when rejecting the certificate.
    for (SieveJob *job : std::as_const(m_jobs)) {
        job->setErrorMessage(i18n("The identity of the server could not be verified:\n%1", messages.join(u'\n')));
    }
    m_thread->disconnectFromHost(true);
}

void Session::sslDone()
{
    if (m_aborting) {
        return;
    }
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << "TLS negotiation done.";
    // The capabilities received without encryption can't be trusted.
    m_saslMethods.clear();
    if (requestCapabilitiesAfterStartTls()) {
        sendData("CAPABILITY");
    }
    m_state = PostTlsCapabilities;
    qCDebug(KMANAGERSIEVE_LOG) << objectName() << "TLS negotiation done, m_state=" << m_state;
}

void Session::setErrorMessage(int error, const QString &msg)
{
    if (m_aborting) {
        return;
    }
    if (m_currentJob) {
        m_currentJob->setErrorMessage(msg);
    } else {
        for (SieveJob *job : std::as_const(m_jobs)) {
            job->setErrorMessage(msg);
        }
        // Don't bother the user about idle timeout
        if (error != QAbstractSocket::RemoteHostClosedError && error != QAbstractSocket::SocketTimeoutError) {
            qCWarning(KMANAGERSIEVE_LOG) << objectName() << "No job for reporting this error message!" << msg << "host" << m_url.host() << "error" << error;
            m_timeout.stop();
            s_uiProxy->showError(m_url.host(), msg);
            startTimeout();
        }
    }
}

bool Session::allowUnencrypted() const
{
    return QUrlQuery(m_url).queryItemValue(u"x-allow-unencrypted"_s) == QLatin1StringView("true");
}

#include "moc_session.cpp"
