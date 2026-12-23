// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "../response.h"

#include <QTest>

using KManageSieve::Response;

class ResponseTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parse_data();
    void parse();
    void invalid_data();
    void invalid();
};

void ResponseTest::parse_data()
{
    QTest::addColumn<QByteArray>("line");
    QTest::addColumn<int>("type");
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<QByteArray>("extra");
    QTest::addColumn<uint>("quantity");
    QTest::addColumn<int>("result");

    const auto none = QByteArray();
    QTest::newRow("capability") << QByteArray("\"SASL\" \"PLAIN LOGIN\"") << int(Response::KeyValuePair) << QByteArray("SASL") << QByteArray("PLAIN LOGIN")
                                << none << 0U << int(Response::Other);
    QTest::newRow("active") << QByteArray("\"main\" ACTIVE") << int(Response::KeyValuePair) << QByteArray("main") << none << QByteArray("ACTIVE") << 0U
                            << int(Response::Other);
    QTest::newRow("escaped") << QByteArray(R"("a\"b\\c" ACTIVE)") << int(Response::KeyValuePair) << QByteArray(R"(a"b\c)") << none << QByteArray("ACTIVE") << 0U
                             << int(Response::Other);
    QTest::newRow("literal") << QByteArray("{12}") << int(Response::Quantity) << none << none << none << 12U << int(Response::Other);
    QTest::newRow("non synchronizing literal") << QByteArray("{12+}") << int(Response::Quantity) << none << none << none << 12U << int(Response::Other);
    QTest::newRow("ok") << QByteArray("ok") << int(Response::Action) << QByteArray("ok") << none << none << 0U << int(Response::Ok);
    QTest::newRow("no with literal") << QByteArray("NO (QUOTA) {62}") << int(Response::Action) << QByteArray("NO (QUOTA) {62}") << none << none << 62U
                                     << int(Response::No);
    QTest::newRow("no with brace") << QByteArray("NO \"missing {5}\"") << int(Response::Action) << QByteArray("NO \"missing {5}\"") << none << none << 0U
                                   << int(Response::No);
    QTest::newRow("bye") << QByteArray("BYE") << int(Response::Action) << QByteArray("BYE") << none << none << 0U << int(Response::Bye);
    QTest::newRow("unknown") << QByteArray("NOOP") << int(Response::Action) << QByteArray("NOOP") << none << none << 0U << int(Response::Other);
}

void ResponseTest::parse()
{
    QFETCH(QByteArray, line);
    Response response;
    QVERIFY(response.parseResponse(line));
    QTEST(int(response.type()), "type");
    QTEST(response.key(), "key");
    QTEST(response.value(), "value");
    QTEST(response.extra(), "extra");
    QTEST(response.quantity(), "quantity");
    QTEST(int(response.operationResult()), "result");
}

void ResponseTest::invalid_data()
{
    QTest::addColumn<QByteArray>("line");
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("unterminated string") << QByteArray("\"main");
    QTest::newRow("unterminated literal") << QByteArray("{12");
    QTest::newRow("invalid literal") << QByteArray("{a}");
}

void ResponseTest::invalid()
{
    QFETCH(QByteArray, line);
    Response response;
    QVERIFY(!response.parseResponse(line));
}

QTEST_GUILESS_MAIN(ResponseTest)

#include "responsetest.moc"
