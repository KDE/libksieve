/*
  SPDX-FileCopyrightText: 2016-2027 Laurent Montel <montel@kde.org>

  SPDX-License-Identifier: GPL-2.0-only
*/

#include "checkscriptjobtest.h"
#include "managescriptsjob/checkscriptjob.h"
#include <KManageSieve/SieveJob>
#include <QHostAddress>
#include <QSignalSpy>
#include <QSslConfiguration>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace Qt::Literals::StringLiterals;

CheckScriptJobTest::CheckScriptJobTest(QObject *parent)
    : QObject(parent)
{
}

CheckScriptJobTest::~CheckScriptJobTest() = default;

void CheckScriptJobTest::initTestCase()
{
    // Load the CA certificates now, as it is slow with ASAN and could make the first connection time out.
    QSslConfiguration::defaultConfiguration();
}

void CheckScriptJobTest::canBeStarted()
{
    KSieveCore::CheckScriptJob job;
    QVERIFY(!job.canStart());
}

void CheckScriptJobTest::shouldOnlyCheckScript_data()
{
    QTest::addColumn<QByteArray>("capabilities");
    QTest::addColumn<QByteArray>("reply");
    QTest::addColumn<bool>("success");
    QTest::addColumn<QString>("message");
    QTest::addColumn<QList<QByteArray>>("expectedRequests");

    const QByteArray version = "\"VERSION\" \"1.0\"\r\n"_ba;
    const QList<QByteArray> checkRequests{"CHECKSCRIPT {5+}", "keep;"};

    QTest::newRow("valid") << version << "OK\r\n"_ba << true << QString() << checkRequests;
    QTest::newRow("invalid") << version << "NO \"line 1: error\"\r\n"_ba << false << u"line 1: error"_s << checkRequests;
    QTest::newRow("invalid-multiline") << version << "NO {15}\r\nline 1: error\r\n\r\n"_ba << false << u"line 1: error"_s << checkRequests;
    QTest::newRow("not-supported") << QByteArray() << "OK\r\n"_ba << false << u"not support"_s << QList<QByteArray>();
}

void CheckScriptJobTest::shouldOnlyCheckScript()
{
    QFETCH(QByteArray, capabilities);
    QFETCH(QByteArray, reply);
    QFETCH(bool, success);
    QFETCH(QString, message);
    QFETCH(QList<QByteArray>, expectedRequests);

    // Given
    QTcpServer server;
    QList<QByteArray> requests;
    connect(&server, &QTcpServer::newConnection, this, [&] {
        QTcpSocket *socket = server.nextPendingConnection();
        socket->write(capabilities + "\"SASL\" \"PLAIN\"\r\nOK\r\n");
        connect(socket, &QTcpSocket::readyRead, &server, [&requests, reply, socket] {
            while (socket->canReadLine()) {
                const QByteArray line = socket->readLine().trimmed();
                if (line.startsWith("AUTHENTICATE")) {
                    socket->write("OK\r\n");
                    continue;
                }
                requests.append(line);
                if (line == "keep;") {
                    socket->write(reply);
                }
            }
        });
    });
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QUrl url(u"sieve://test:password@127.0.0.1/"_s);
    url.setPort(server.serverPort());
    url = KManageSieve::SieveJob::scriptUrl(url, u"script"_s);
    url.setQuery(u"x-allow-unencrypted=true&x-mech=PLAIN"_s);

    auto job = new KSieveCore::CheckScriptJob(this);
    job->setUrl(url);
    job->setCurrentScript(u"keep;"_s);
    QSignalSpy finished(job, &KSieveCore::CheckScriptJob::finished);
    QSignalSpy destroyed(job, &QObject::destroyed);

    // When
    job->start();

    // Then
    QTRY_COMPARE(destroyed.count(), 1);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.at(0).at(1).toBool(), success);
    QVERIFY(finished.at(0).at(0).toString().contains(message));
    QCOMPARE(requests, expectedRequests);
}

QTEST_MAIN(CheckScriptJobTest)

#include "moc_checkscriptjobtest.cpp"
