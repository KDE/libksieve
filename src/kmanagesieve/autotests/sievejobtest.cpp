// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "../sievejob.h"

#include <KMessageBox>

#include <QApplication>
#include <QHostAddress>
#include <QMap>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>

using KManageSieve::SieveJob;
using namespace Qt::Literals::StringLiterals;

class FakeServer : public QTcpServer
{
    Q_OBJECT

public:
    FakeServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            ++connections;
            auto socket = nextPendingConnection();
            socket->write("\"SASL\" \"PLAIN\"\r\nOK\r\n");
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                while (socket->canReadLine()) {
                    const auto line = socket->readLine().trimmed();
                    requests.append(line);
                    if (line.startsWith("AUTHENTICATE")) {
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

    int connections = 0;
    QList<QByteArray> requests;
    QMap<QByteArray, QByteArray> replies;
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
};

void SieveJobTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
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

    // The session also shows the error in a message box.
    QTimer closeDialogs;
    connect(&closeDialogs, &QTimer::timeout, this, [] {
        if (auto dialog = QApplication::activeModalWidget()) {
            dialog->close();
        }
    });
    closeDialogs.start(50);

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

QTEST_MAIN(SieveJobTest)

#include "sievejobtest.moc"
