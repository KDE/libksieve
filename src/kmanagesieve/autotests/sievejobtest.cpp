// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "../sievejob.h"
#include "../sessionuiproxy.h"

#include <QHostAddress>
#include <QMap>
#include <QSignalSpy>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using KManageSieve::SieveJob;
using namespace Qt::Literals::StringLiterals;
using namespace std::chrono_literals;

static const QByteArray certificate = R"(-----BEGIN CERTIFICATE-----
MIIBjzCCATWgAwIBAgIUX2TRsOKjWWw7fgiaRX00iGuDsxMwCgYIKoZIzj0EAwIw
HDEaMBgGA1UEAwwRc2lldmUuZXhhbXBsZS5vcmcwIBcNMjYxMjIzMDg0NDAwWhgP
MjEyNjExMjkwODQ0MDBaMBwxGjAYBgNVBAMMEXNpZXZlLmV4YW1wbGUub3JnMFkw
EwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEzkD7T4sur6nwmI2ZsxPpe58ZjathNqes
u/0zPHYiSIblUGrf2I41mt3UJ50S4gPgcKHgcai8umFJz3JuRzZtzqNTMFEwHQYD
VR0OBBYEFBgapeS3wjpd6nURwBIXTFnbCqx1MB8GA1UdIwQYMBaAFBgapeS3wjpd
6nURwBIXTFnbCqx1MA8GA1UdEwEB/wQFMAMBAf8wCgYIKoZIzj0EAwIDSAAwRQIg
DIe7HZWwi9Zb7No5HZ8wOVRXm54+PQ9T0hDtSizxSB0CIQD/XdFIkJNyjbjOK/WK
ImuzWcwleDTRazV6Lqh4O1T8pQ==
-----END CERTIFICATE-----
)";

static const QByteArray privateKey = R"(-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgXBdW+xfzWjQDvl2W
vb4vh2w6O8t0h66ChmQAhXWbwiChRANCAATOQPtPiy6vqfCYjZmzE+l7nxmNq2E2
p6y7/TM8diJIhuVQat/YjjWa3dQnnRLiA+BwoeBxqLy6YUnPcm5HNm3O
-----END PRIVATE KEY-----
)";

class FakeServer : public QTcpServer
{
    Q_OBJECT

public:
    FakeServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            ++connections;
            auto socket = static_cast<QSslSocket *>(nextPendingConnection());
            if (silent) {
                return;
            }
            socket->write(tls ? "\"STARTTLS\"\r\nOK\r\n"_ba : QByteArray(version + "\"SASL\" \"PLAIN\"\r\nOK\r\n"));
            connect(socket, &QSslSocket::encrypted, this, [socket] {
                socket->write("\"SASL\" \"PLAIN\"\r\nOK\r\n");
            });
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                while (socket->canReadLine()) {
                    const auto line = socket->readLine().trimmed();
                    requests.append(line);
                    if (tls && line == "STARTTLS") {
                        socket->write("OK\r\n");
                        socket->setLocalCertificate(QSslCertificate(certificate));
                        socket->setPrivateKey(QSslKey(privateKey, QSsl::Ec));
                        socket->startServerEncryption();
                    } else if (line.startsWith("AUTHENTICATE")) {
                        socket->write("OK\r\n");
                    } else if (replies.contains(line)) {
                        socket->write(replies.value(line));
                    } else {
                        socket->disconnectFromHost();
                    }
                }
            });
        });
    }

    QUrl url(const QString &script = {}, bool allowUnencrypted = true) const
    {
        QUrl url(u"sieve://test:password@127.0.0.1/"_s);
        url.setPort(serverPort());
        url = SieveJob::scriptUrl(url, script);
        if (allowUnencrypted) {
            url.setQuery(u"x-allow-unencrypted=true&x-mech=PLAIN"_s);
        }
        return url;
    }

    QByteArray version = "\"VERSION\" \"1.0\"\r\n"_ba;
    bool tls = false;
    bool silent = false;
    int connections = 0;
    QList<QByteArray> requests;
    QMap<QByteArray, QByteArray> replies;

protected:
    void incomingConnection(qintptr handle) override
    {
        auto socket = new QSslSocket(this);
        socket->setSocketDescriptor(handle);
        addPendingConnection(socket);
    }
};

struct Answers {
    bool ignoreSslErrors = false;
    bool startTls = false;
    QString password;
    int delay = 0;
    int sslErrors = 0;
    int credentials = 0;
    QStringList errors;
};

class TestUiProxy : public KManageSieve::SessionUiProxy
{
public:
    explicit TestUiProxy(Answers &answers)
        : m_answers(answers)
    {
    }

    bool ignoreSslErrors(const QSslSocket *socket) override
    {
        ++m_answers.sslErrors;
        return m_answers.ignoreSslErrors && socket->peerName() == "127.0.0.1"_L1 && socket->peerCertificate() == QSslCertificate(certificate)
            && !socket->sslHandshakeErrors().isEmpty();
    }

    bool startTlsNonetheless(const QString &) override
    {
        return m_answers.startTls;
    }

    bool requestCredentials(const QString &, QString &username, QString &password) override
    {
        ++m_answers.credentials;
        QTest::qWait(m_answers.delay);
        password = m_answers.password;
        return !username.isEmpty() && !password.isEmpty();
    }

    void showError(const QString &, const QString &message) override
    {
        m_answers.errors.append(message);
    }

private:
    Answers &m_answers;
};

class SieveJobTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanup();
    void listAndGet();
    void connectionRefused();
    void connectionLost_data();
    void connectionLost();
    void neverSkipsTls();
    void certificateErrors();
    void credentials();
    void killRunningJob();
    void warnings();
    void slashInName();
    void timeout_data();
    void timeout();
    void noTimeoutInDialogs();
    void noTimeoutWhenCheckIsNotSupported();
    void scriptUrl_data();
    void scriptUrl();
};

void SieveJobTest::initTestCase()
{
    // Load the CA certificates now, as it is slow with ASAN and could make the first connection time out.
    QSslConfiguration::defaultConfiguration();
}

void SieveJobTest::cleanup()
{
    SieveJob::setUiProxy(nullptr);
    SieveJob::setTimeout(30s);
}

void SieveJobTest::listAndGet()
{
    FakeServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    server.replies = {
        {"LISTSCRIPTS", "{4}\r\nmain active\r\n\"a \\\"b\\\"\"\r\nOK\r\n"},
        {R"(GETSCRIPT "a \"b\"")", "{7}\r\nkeep;\r\n\r\nOK\r\n"},
        {R"(GETSCRIPT "main")", "\"stop;\"\r\nOK\r\n"},
    };

    QSignalSpy list(SieveJob::list(server.url()), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(list.first().at(1).toBool());
    QCOMPARE(list.first().at(2).toStringList(), (QStringList{u"main"_s, u"a \"b\""_s}));
    QCOMPARE(list.first().at(3).toString(), u"main"_s);

    QSignalSpy literal(SieveJob::get(server.url(u"a \"b\""_s)), &SieveJob::gotScript);
    QVERIFY(literal.wait());
    QVERIFY(literal.first().at(1).toBool());
    QCOMPARE(literal.first().at(2).toString(), u"keep;\r\n"_s);

    QSignalSpy quoted(SieveJob::get(server.url(u"main"_s)), &SieveJob::gotScript);
    QVERIFY(quoted.wait());
    QCOMPARE(quoted.first().at(2).toString(), u"stop;"_s);
    QVERIFY(quoted.first().at(3).toBool());
    QCOMPARE(server.connections, 1);
}

void SieveJobTest::connectionRefused()
{
    FakeServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const auto url = server.url();
    server.close();

    Answers answers;
    SieveJob::setUiProxy(std::make_unique<TestUiProxy>(answers));
    QSignalSpy list(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(!list.first().at(1).toBool());
    QCOMPARE(answers.errors.size(), 1);
}

void SieveJobTest::connectionLost_data()
{
    QTest::addColumn<QByteArray>("reply");
    QTest::addColumn<QString>("message");
    QTest::newRow("bye") << QByteArray("BYE \"Too busy\"\r\n") << u"Too busy"_s;
    QTest::newRow("invalid") << QByteArray("{a}\r\n") << u"invalid"_s;
}

void SieveJobTest::connectionLost()
{
    QFETCH(QByteArray, reply);
    QFETCH(QString, message);
    FakeServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    server.replies = {{"LISTSCRIPTS", reply}};

    auto job = SieveJob::list(server.url());
    QSignalSpy destroyed(job, &QObject::destroyed);
    QString error;
    int failures = 0;
    connect(job, &SieveJob::gotList, this, [&](SieveJob *failed, bool success) {
        QVERIFY(!success);
        error = failed->errorString();
        ++failures;
    });
    QTRY_COMPARE(failures, 1);
    QVERIFY2(error.contains(message), qPrintable(error));
    QTRY_COMPARE(destroyed.size(), 1);

    // The next job connects again.
    server.replies = {{"LISTSCRIPTS", "OK\r\n"}};
    QSignalSpy list(SieveJob::list(server.url()), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(list.first().at(1).toBool());
    QCOMPARE(server.connections, 2);
}

void SieveJobTest::neverSkipsTls()
{
    FakeServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    server.replies = {{"STARTTLS", QByteArray()}};

    // Rejected without a proxy
    QSignalSpy list(SieveJob::list(server.url({}, false)), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(!list.first().at(1).toBool());
    QVERIFY(!server.requests.contains("STARTTLS"));
    server.requests.clear();

    Answers answers;
    answers.startTls = true;
    SieveJob::setUiProxy(std::make_unique<TestUiProxy>(answers));
    SieveJob::list(server.url({}, false));
    QTRY_VERIFY(!server.requests.isEmpty());
    QCOMPARE(server.requests, QList<QByteArray>{"STARTTLS"});
}

void SieveJobTest::certificateErrors()
{
    FakeServer server;
    server.tls = true;
    server.replies = {{"LISTSCRIPTS", "\"main\"\r\nOK\r\n"}};
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const auto url = server.url({}, false);

    // Rejected without a proxy
    QString error;
    bool finished = false;
    connect(SieveJob::list(url), &SieveJob::gotList, this, [&](SieveJob *job, bool success) {
        QVERIFY(!success);
        error = job->errorString();
        finished = true;
    });
    QTRY_VERIFY(finished);
    QVERIFY2(error.contains(u"identity"_s), qPrintable(error));
    QVERIFY(!server.requests.contains("LISTSCRIPTS"));

    Answers answers;
    SieveJob::setUiProxy(std::make_unique<TestUiProxy>(answers));
    QSignalSpy rejected(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(rejected.wait());
    QVERIFY(!rejected.first().at(1).toBool());
    QCOMPARE(answers.sslErrors, 1);
    QVERIFY(answers.errors.isEmpty());
    QVERIFY(!server.requests.contains("LISTSCRIPTS"));

    answers.ignoreSslErrors = true;
    QSignalSpy accepted(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(accepted.wait());
    QVERIFY(accepted.first().at(1).toBool());
    QCOMPARE(accepted.first().at(2).toStringList(), QStringList{u"main"_s});
    QCOMPARE(answers.sslErrors, 2);
}

void SieveJobTest::credentials()
{
    FakeServer server;
    server.replies = {{"LISTSCRIPTS", "OK\r\n"}};
    QVERIFY(server.listen(QHostAddress::LocalHost));
    auto url = server.url();
    url.setPassword({});

    // Fails without a proxy
    QSignalSpy failed(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(failed.wait());
    QVERIFY(!failed.first().at(1).toBool());
    QVERIFY(!server.requests.contains("LISTSCRIPTS"));

    // Canceled by the user
    Answers answers;
    SieveJob::setUiProxy(std::make_unique<TestUiProxy>(answers));
    QString error;
    connect(SieveJob::list(url), &SieveJob::gotList, this, [&](SieveJob *job) {
        error = job->errorString();
    });
    QTRY_VERIFY(!error.isEmpty());
    QVERIFY2(error.contains(u"password"_s), qPrintable(error));
    QVERIFY(answers.errors.isEmpty());

    answers.password = u"secret"_s;
    QSignalSpy list(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(list.first().at(1).toBool());
    QCOMPARE(answers.credentials, 2);
    QVERIFY(server.requests.contains("AUTHENTICATE \"PLAIN\" \"" + QByteArray("test\0test\0secret", 16).toBase64() + '"'));
}

void SieveJobTest::killRunningJob()
{
    FakeServer server;
    server.replies = {{"LISTSCRIPTS", QByteArray()}};
    QVERIFY(server.listen(QHostAddress::LocalHost));

    // Without waiting for the connection
    auto connecting = SieveJob::list(server.url());
    QSignalSpy connectingDestroyed(connecting, &QObject::destroyed);
    connecting->kill();
    QTRY_COMPARE(connectingDestroyed.size(), 1);

    auto running = SieveJob::list(server.url());
    QSignalSpy destroyed(running, &QObject::destroyed);
    QTRY_VERIFY(server.requests.contains("LISTSCRIPTS"));
    const int connections = server.connections;
    running->kill();

    // The next job must not wait for the response of the previous one.
    server.replies = {{"LISTSCRIPTS", "\"main\"\r\nOK\r\n"}};
    QSignalSpy list(SieveJob::list(server.url()), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(list.first().at(1).toBool());
    QCOMPARE(destroyed.size(), 1);
    QCOMPARE(server.connections, connections + 1);
}

void SieveJobTest::warnings()
{
    FakeServer server;
    server.replies = {{"CHECKSCRIPT {5+}", QByteArray()}, {"keep;", "OK (WARNINGS) \"line 1: \\\"keep\\\"\"\r\n"}};
    QVERIFY(server.listen(QHostAddress::LocalHost));

    QString warning;
    connect(SieveJob::check(server.url(), u"keep;"_s), &SieveJob::result, this, [&](SieveJob *job, bool success) {
        QVERIFY(success);
        warning = job->warningString();
    });
    QTRY_COMPARE(warning, u"line 1: \"keep\""_s);
}

void SieveJobTest::slashInName()
{
    FakeServer server;
    server.replies = {{R"(DELETESCRIPT "a/b%2F")", "OK\r\n"}};
    QVERIFY(server.listen(QHostAddress::LocalHost));

    QSignalSpy result(SieveJob::del(server.url(u"a/b%2F"_s)), &SieveJob::result);
    QVERIFY(result.wait());
    QVERIFY(result.first().at(1).toBool());
}

void SieveJobTest::timeout_data()
{
    QTest::addColumn<bool>("silent");
    QTest::newRow("connecting") << true;
    QTest::newRow("running") << false;
}

void SieveJobTest::timeout()
{
    QFETCH(bool, silent);
    FakeServer server;
    server.silent = silent;
    server.replies = {{"LISTSCRIPTS", QByteArray()}};
    QVERIFY(server.listen(QHostAddress::LocalHost));

    SieveJob::setTimeout(500ms);
    QStringList errors;
    for (int i = 0; i < 2; ++i) {
        connect(SieveJob::list(server.url()), &SieveJob::gotList, this, [&](SieveJob *job, bool success) {
            QVERIFY(!success);
            errors.append(job->errorString());
        });
    }
    QTRY_COMPARE(errors.size(), 2);
    QVERIFY2(errors.first().contains(u"respond"_s), qPrintable(errors.first()));
    QCOMPARE(errors.last(), errors.first());

    // The next job connects again.
    SieveJob::setTimeout(30s);
    server.silent = false;
    server.replies = {{"LISTSCRIPTS", "OK\r\n"}};
    QSignalSpy list(SieveJob::list(server.url()), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(list.first().at(1).toBool());
    QCOMPARE(server.connections, 2);
}

void SieveJobTest::noTimeoutInDialogs()
{
    FakeServer server;
    server.replies = {{"LISTSCRIPTS", "OK\r\n"}};
    QVERIFY(server.listen(QHostAddress::LocalHost));
    auto url = server.url();
    url.setPassword({});

    SieveJob::setTimeout(500ms);
    Answers answers;
    answers.password = u"secret"_s;
    answers.delay = 1000;
    SieveJob::setUiProxy(std::make_unique<TestUiProxy>(answers));
    QSignalSpy list(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(list.first().at(1).toBool());

    // An idle connection doesn't time out either.
    QTest::qWait(1000);
    QSignalSpy again(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(again.wait());
    QVERIFY(again.first().at(1).toBool());
    QCOMPARE(server.connections, 1);
}

void SieveJobTest::noTimeoutWhenCheckIsNotSupported()
{
    FakeServer server;
    server.version.clear();
    server.replies = {{"LISTSCRIPTS", "\"main\"\r\nOK\r\n"}};
    QVERIFY(server.listen(QHostAddress::LocalHost));
    SieveJob::setTimeout(500ms);

    QString error;
    connect(SieveJob::check(server.url(), u"keep;"_s), &SieveJob::result, this, [&](SieveJob *job, bool success) {
        QVERIFY(!success);
        error = job->errorString();
        QTest::qWait(1s);
    });
    QSignalSpy list(SieveJob::list(server.url()), &SieveJob::gotList);
    QTRY_COMPARE(list.size(), 1);
    QVERIFY(list.first().at(1).toBool());
    QVERIFY(!error.isEmpty());
    QVERIFY(!server.requests.contains("CHECKSCRIPT {5+}"));
}

void SieveJobTest::scriptUrl_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("simple") << u"main"_s;
    QTest::newRow("slash") << u"a/b"_s;
    QTest::newRow("trailing slash") << u"a/"_s;
    QTest::newRow("percent") << u"100%2F"_s;
    QTest::newRow("special") << u"a b?c#d;\u00e9"_s;
    QTest::newRow("dots") << u".."_s;
}

void SieveJobTest::scriptUrl()
{
    QFETCH(QString, name);
    const QUrl server(u"sieve://test@example.org:4190?x-mech=PLAIN"_s);
    const auto url = SieveJob::scriptUrl(server, name);
    QCOMPARE(SieveJob::scriptName(url), name);
    QCOMPARE(url.host(), server.host());
    QCOMPARE(url.query(), server.query());
    // Replaces the name of another script
    QCOMPARE(SieveJob::scriptUrl(SieveJob::scriptUrl(server, u"other/script"_s), name), url);
}

QTEST_GUILESS_MAIN(SieveJobTest)

#include "sievejobtest.moc"
