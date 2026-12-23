// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "../sievejob.h"

#include <KMessageBox>

#include <QApplication>
#include <QHostAddress>
#include <QMap>
#include <QSignalSpy>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>

using KManageSieve::SieveJob;
using namespace Qt::Literals::StringLiterals;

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
            socket->write(tls ? "\"STARTTLS\"\r\nOK\r\n" : "\"SASL\" \"PLAIN\"\r\nOK\r\n");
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
        url.setPath(u'/' + script);
        if (allowUnencrypted) {
            url.setQuery(u"x-allow-unencrypted=true&x-mech=PLAIN"_s);
        }
        return url;
    }

    bool tls = false;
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

class SieveJobTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void listAndGet();
    void connectionRefused();
    void connectionLost_data();
    void connectionLost();
    void neverSkipsTls();
    void certificateErrors();
};

void SieveJobTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);

    // The session also shows errors in a message box.
    auto closeDialogs = new QTimer(this);
    connect(closeDialogs, &QTimer::timeout, this, [] {
        if (auto dialog = QApplication::activeModalWidget()) {
            qInfo() << "Closing" << dialog->windowTitle();
            dialog->close();
        }
    });
    closeDialogs->start(50);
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

    QSignalSpy list(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(!list.first().at(1).toBool());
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

    // Choose to start TLS although the server doesn't advertise it.
    KMessageBox::saveDontShowAgainContinue(u"ask_starttls_127.0.0.1"_s);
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

    // Rejected without a handler
    QSignalSpy list(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(list.wait());
    QVERIFY(!list.first().at(1).toBool());
    QVERIFY(!server.requests.contains("LISTSCRIPTS"));

    bool accept = false;
    int calls = 0;
    SieveJob::setSslErrorHandler([&](const QSslSocket *socket) {
        ++calls;
        return accept && socket->peerName() == "127.0.0.1"_L1 && socket->peerCertificate() == QSslCertificate(certificate)
            && !socket->sslHandshakeErrors().isEmpty();
    });
    QSignalSpy rejected(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(rejected.wait());
    QVERIFY(!rejected.first().at(1).toBool());
    QCOMPARE(calls, 1);
    QVERIFY(!server.requests.contains("LISTSCRIPTS"));

    accept = true;
    QSignalSpy accepted(SieveJob::list(url), &SieveJob::gotList);
    QVERIFY(accepted.wait());
    QVERIFY(accepted.first().at(1).toBool());
    QCOMPARE(accepted.first().at(2).toStringList(), QStringList{u"main"_s});
    QCOMPARE(calls, 2);
    SieveJob::setSslErrorHandler({});
}

QTEST_MAIN(SieveJobTest)

#include "sievejobtest.moc"
