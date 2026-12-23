/*
  SPDX-FileCopyrightText: 2016-2026 Laurent Montel <montel@kde.org>

  SPDX-License-Identifier: GPL-2.0-only
*/

#include "renamescriptjobtest.h"

#include "managescriptsjob/renamescriptjob.h"
#include <QTest>

using namespace Qt::Literals::StringLiterals;

RenameScriptJobTest::RenameScriptJobTest(QObject *parent)
    : QObject(parent)
{
}

RenameScriptJobTest::~RenameScriptJobTest() = default;

void RenameScriptJobTest::canNotStartByDefault()
{
    const KSieveCore::RenameScriptJob job;
    QVERIFY(!job.canStart());
}

void RenameScriptJobTest::shouldBeStart_data()
{
    QTest::addColumn<QString>("newName");
    QTest::addColumn<QUrl>("url");
    QTest::addColumn<bool>("canStart");
    QTest::newRow("empty") << QString() << QUrl() << false;
    QTest::newRow("hasNewName") << u"foo"_s << QUrl() << false;
    QTest::newRow("hasUrl") << QString() << QUrl(u"http://www.kde.org"_s) << false;
    QTest::newRow("canStart") << u"foo"_s << QUrl(u"http://www.kde.org"_s) << true;

    QTest::newRow("samefilename") << u"foo1"_s << QUrl(u"http://www.kde.org/foo1"_s) << false;

    QTest::newRow("sameEndAfterSlash") << u"foo1"_s << QUrl(u"http://www.kde.org/bar%2Ffoo1"_s) << true;
    QTest::newRow("sameNameWithSlash") << u"bar/foo1"_s << QUrl(u"http://www.kde.org/bar%2Ffoo1"_s) << false;

    QTest::newRow("cannotStartHasEmptyName") << u" "_s << QUrl(u"http://www.kde.org"_s) << false;
    // QTest::newRow("cannotStartHasInvalidUrl") <<  u"foo"_s << QUrl(u" "_s) << false;
}

void RenameScriptJobTest::shouldBeStart()
{
    QFETCH(QString, newName);
    QFETCH(QUrl, url);
    QFETCH(bool, canStart);
    KSieveCore::RenameScriptJob job;
    job.setNewName(newName);
    job.setOldUrl(url);
    QCOMPARE(job.canStart(), canStart);
}

QTEST_MAIN(RenameScriptJobTest)

#include "moc_renamescriptjobtest.cpp"
