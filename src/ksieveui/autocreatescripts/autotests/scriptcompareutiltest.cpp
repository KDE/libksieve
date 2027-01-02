/*
   SPDX-FileCopyrightText: 2026-2027 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "scriptcompareutiltest.h"
#include "../scriptcompareutil.h"

#include <KSieveCore/ParsingUtil>
#include <QTest>

using namespace Qt::Literals::StringLiterals;

ScriptCompareUtilTest::ScriptCompareUtilTest(QObject *parent)
    : QObject(parent)
{
}

void ScriptCompareUtilTest::shouldCompareScripts_data()
{
    QTest::addColumn<QString>("script");
    QTest::addColumn<QString>("otherScript");
    QTest::addColumn<bool>("same");

    QTest::newRow("layout") << u"require \"fileinto\";\n# a\nif true { stop; }"_s << u"if true\n{\n    stop; /* b */\n}\n"_s << true;
    QTest::newRow("tag-order") << u"vacation :addresses [\"a\", \"b\"] :days 7 :subject \"c\" \"d\";"_s
                               << u"vacation :days 7 :subject \"c\" :addresses [\"a\", \"b\"] \"d\";"_s << true;
    QTest::newRow("multiline") << u"reject \"a\";"_s << u"reject text:\na\n.\n;"_s << true;
    QTest::newRow("default-match-type") << u"if header \"a\" \"b\" { stop; }"_s << u"if header :is \"a\" \"b\" { stop; }"_s << true;
    QTest::newRow("default-address-part") << u"if address :is \"a\" \"b\" { stop; }"_s << u"if address :all :is \"a\" \"b\" { stop; }"_s << true;
    QTest::newRow("list-of-one-string") << u"if header :is [\"a\"] \"b\" { stop; }"_s << u"if header :is \"a\" \"b\" { stop; }"_s << true;
    QTest::newRow("only-one-test") << u"if anyof (true) { stop; }"_s << u"if true { stop; }"_s << true;

    QTest::newRow("missing-action") << u"keep; stop;"_s << u"stop;"_s << false;
    QTest::newRow("action-order") << u"keep; stop;"_s << u"stop; keep;"_s << false;
    QTest::newRow("argument-order") << u"set \"a\" \"b\";"_s << u"set \"b\" \"a\";"_s << false;
    QTest::newRow("missing-argument") << u"deleteheader \"a\";"_s << u"deleteheader \"a\" \"\";"_s << false;
    QTest::newRow("missing-tag") << u"vacation :days 7 \"a\";"_s << u"vacation \"a\";"_s << false;
    QTest::newRow("tag-value") << u"vacation :seconds 7 \"a\";"_s << u"vacation :seconds 0 \"a\";"_s << false;
    QTest::newRow("tag-string") << u"vacation :subject \"a\" \"b\";"_s << u"vacation :subject \"b\" \"a\";"_s << false;
    QTest::newRow("match-type") << u"if header \"a\" \"b\" { stop; }"_s << u"if header :contains \"a\" \"b\" { stop; }"_s << false;
    QTest::newRow("negation") << u"if not true { stop; }"_s << u"if true { stop; }"_s << false;
    QTest::newRow("allof-anyof") << u"if allof (true, false) { stop; }"_s << u"if anyof (true, false) { stop; }"_s << false;
    QTest::newRow("spaces") << u"reject \" a\";"_s << u"reject \"a\";"_s << false;
}

void ScriptCompareUtilTest::shouldCompareScripts()
{
    QFETCH(QString, script);
    QFETCH(QString, otherScript);
    QFETCH(bool, same);

    // Given
    bool result = false;
    const QString doc = KSieveCore::ParsingUtil::parseScript(script, result);
    QVERIFY(result);
    const QString otherDoc = KSieveCore::ParsingUtil::parseScript(otherScript, result);
    QVERIFY(result);

    // Then
    QCOMPARE(KSieveUi::ScriptCompareUtil::haveSameMeaning(doc, otherDoc), same);
    QCOMPARE(KSieveUi::ScriptCompareUtil::haveSameMeaning(otherDoc, doc), same);
}

void ScriptCompareUtilTest::shouldFindMissingComments_data()
{
    QTest::addColumn<QString>("script");
    QTest::addColumn<QString>("otherScript");
    QTest::addColumn<bool>("found");

    QTest::newRow("moved") << u"# a\nkeep;\n# b\n"_s << u"# b\n# a\nkeep;"_s << true;
    QTest::newRow("multiline") << u"/* a\n   b */ keep;"_s << u"# a\n# b\nkeep;"_s << true;
    QTest::newRow("rule-name") << u"# SCRIPTNAME: a\nkeep;"_s << u"# rule:[a]\nkeep;"_s << true;
    QTest::newRow("missing-rule-name") << u"# rule:[a]\nkeep;\n# rule:[b]\nstop;"_s << u"# rule:[a]\nkeep;\nstop;"_s << false;
    QTest::newRow("added") << u"keep;"_s << u"# a\nkeep;"_s << true;
    QTest::newRow("missing") << u"# a\n# b\nkeep;"_s << u"# a\nkeep;"_s << false;
    QTest::newRow("missing-duplicate") << u"# a\n# a\nkeep;"_s << u"# a\nkeep;"_s << false;
    QTest::newRow("in-argument") << u"fileinto /* a */ \"b\";"_s << u"fileinto \"b\";"_s << false;
}

void ScriptCompareUtilTest::shouldFindMissingComments()
{
    QFETCH(QString, script);
    QFETCH(QString, otherScript);
    QFETCH(bool, found);

    // Given
    bool result = false;
    const QString doc = KSieveCore::ParsingUtil::parseScript(script, result);
    QVERIFY(result);
    const QString otherDoc = KSieveCore::ParsingUtil::parseScript(otherScript, result);
    QVERIFY(result);

    // Then
    QCOMPARE(KSieveUi::ScriptCompareUtil::hasAllComments(doc, otherDoc), found);
}

QTEST_MAIN(ScriptCompareUtilTest)

#include "moc_scriptcompareutiltest.cpp"
