// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "rulescript.h"

#include <QTest>

using namespace KSieve;
using namespace Qt::Literals::StringLiterals;

class RuleScriptTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void roundTrip_data();
    void roundTrip();
    void generate();
    void roundcubeRules();
    void outOfOffice();
    void customRules_data();
    void customRules();
    void preserveUnmodified();
    void invalidScript();
};

void RuleScriptTest::roundTrip_data()
{
    QTest::addColumn<Rule>("rule");

    for (const auto field :
         {Condition::Anywhere, Condition::From, Condition::Recipient, Condition::Subject, Condition::MailingList, Condition::Body, Condition::Header}) {
        for (const auto match : {Condition::Contains,
                                 Condition::DoesNotContain,
                                 Condition::Is,
                                 Condition::IsNot,
                                 Condition::Matches,
                                 Condition::DoesNotMatch,
                                 Condition::DomainIs,
                                 Condition::DomainIsNot}) {
            const bool domain = match == Condition::DomainIs || match == Condition::DomainIsNot;
            if (domain && field != Condition::From && field != Condition::Recipient && field != Condition::Header) {
                continue;
            }
            for (const bool enabled : {true, false}) {
                Rule rule;
                rule.enabled = enabled;
                rule.conditions = {{field, match, field == Condition::Header ? u"X-Spam-Flag"_s : QString(), u"<a.kde.org> \"q\" \\ é # */"_s}};
                rule.createFolder = enabled;
                rule.folder = u"KDE/Büro \"x\""_s;
                QTest::addRow("field %d match %d enabled %d", field, match, enabled) << rule;
            }
        }
    }

    const QList<Condition> conditions = {{Condition::Anywhere, Condition::Contains, {}, u"a"_s}, {Condition::From, Condition::Is, {}, u"b@kde.org"_s}};
    QTest::newRow("any")
        << Rule{.name = u"List [a] <b>"_s, .matchAll = false, .conditions = conditions, .markRead = true, .flag = true, .continueProcessing = true};
    QTest::newRow("all") << Rule{.conditions = conditions, .flag = true, .discard = true, .copyTo = u"c@kde.org"_s, .comment = "# hello\n/* world */"};
    QTest::newRow("reply") << Rule{.conditions = conditions,
                                   .copyTo = u"c@kde.org"_s,
                                   .keepCopy = false,
                                   .replyMessage = u"Hi \"you\",\n.\n\nbye \\"_s,
                                   .replySubject = u"Away"_s,
                                   .replyAddresses = {u"a@kde.org"_s},
                                   .replyDays = 7};
    for (const bool enabled : {true, false}) {
        const Rule reply{.enabled = enabled, .continueProcessing = true, .replyMessage = u"Away"_s};
        auto limited = reply;
        QTest::addRow("always reply enabled %d", enabled) << reply;
        limited.endDate = QDate(2027, 1, 2);
        QTest::addRow("reply until enabled %d", enabled) << limited;
        limited.startDate = QDate(2026, 12, 24);
        QTest::addRow("reply period enabled %d", enabled) << limited;
    }
    QTest::newRow("all messages") << Rule{.folder = u"Archive"_s};
}

void RuleScriptTest::roundTrip()
{
    QFETCH(Rule, rule);
    RuleScript script;
    script.rules = {rule};
    const auto parsed = RuleScript::fromString(script.toString());
    QCOMPARE(parsed.error, QString());
    QCOMPARE(parsed.rules.size(), 1);
    const auto &result = parsed.rules.first();
    QVERIFY(result.editable);
    QCOMPARE(result.name, rule.name);
    QCOMPARE(result.enabled, rule.enabled);
    QCOMPARE(result.conditions, rule.conditions);
    QCOMPARE(result.startDate, rule.startDate);
    QCOMPARE(result.endDate, rule.endDate);
    QVERIFY(rule.conditions.size() <= 1 || result.matchAll == rule.matchAll);
    QCOMPARE(result.markRead, rule.markRead);
    QCOMPARE(result.flag, rule.flag);
    QCOMPARE(result.discard, rule.discard);
    QCOMPARE(result.continueProcessing, rule.continueProcessing);
    QCOMPARE(result.folder, rule.folder);
    QCOMPARE(result.createFolder, rule.createFolder);
    QCOMPARE(result.copyTo, rule.copyTo);
    QCOMPARE(result.keepCopy, rule.keepCopy);
    QCOMPARE(result.replyMessage, rule.replyMessage);
    QCOMPARE(result.replySubject, rule.replySubject);
    QCOMPARE(result.replyAddresses, rule.replyAddresses);
    QCOMPARE(result.replyDays, rule.replyDays);
    QCOMPARE(result.comment, rule.comment);
}

void RuleScriptTest::generate()
{
    RuleScript script;
    script.rules = {Rule{.name = u"CI"_s, .conditions = {{Condition::Subject, Condition::Contains, {}, u"failed"_s}}, .markRead = true, .folder = u"CI"_s}};
    QCOMPARE(script.toString(),
             u"require [\"fileinto\", \"imap4flags\"];\n\n"
             "# rule:[CI]\nif allof (header :contains \"subject\" \"failed\")\n{\n    addflag \"\\\\Seen\";\n    fileinto \"CI\";\n    stop;\n}\n"_s);
}

void RuleScriptTest::roundcubeRules()
{
    const auto script = RuleScript::fromString(
        u"require [\"fileinto\"];\n"
        "# rule:[Spam]\nif false # anyof (header :contains \"to\" \"x\", not header :contains \"subject\" \"y\")\n{\n\tfileinto \"Junk\";\n\tstop;\n}\n"_s);
    QCOMPARE(script.rules.size(), 1);
    const auto &rule = script.rules.first();
    QVERIFY(rule.editable);
    QVERIFY(!rule.enabled);
    QVERIFY(!rule.matchAll);
    QCOMPARE(rule.name, u"Spam"_s);
    QCOMPARE(rule.conditions,
             (QList<Condition>{{Condition::Header, Condition::Contains, u"to"_s, u"x"_s}, {Condition::Subject, Condition::DoesNotContain, {}, u"y"_s}}));
}

void RuleScriptTest::outOfOffice()
{
    auto script = RuleScript::fromString(
        u"require [\"fileinto\", \"variables\", \"vacation\"];\n\n"
        "if not address :domain \"From\" \"example.com\"\n{\n  redirect \"other@example.com\";\n  stop;\n}\n\n"
        "if address :domain \"From\" \"example.com\"\n{\n    vacation\n      :days 1\n      :subject \"Away: \"\n"
        "      :addresses [\"a@example.com\", \"b@example.com\"]\n    \"Hello,\n\nI am away.\";\n}\n"_s);
    QCOMPARE(script.rules.size(), 2);

    const auto &forward = script.rules.first();
    QVERIFY(forward.editable);
    QCOMPARE(forward.conditions, (QList<Condition>{{Condition::From, Condition::DomainIsNot, {}, u"example.com"_s}}));
    QCOMPARE(forward.copyTo, u"other@example.com"_s);
    QVERIFY(!forward.keepCopy);
    QVERIFY(!forward.continueProcessing);

    auto &reply = script.rules.last();
    QVERIFY(reply.editable);
    QCOMPARE(reply.conditions, (QList<Condition>{{Condition::From, Condition::DomainIs, {}, u"example.com"_s}}));
    QCOMPARE(reply.replyDays, 1);
    QCOMPARE(reply.replySubject, u"Away: "_s);
    QCOMPARE(reply.replyAddresses, (QStringList{u"a@example.com"_s, u"b@example.com"_s}));
    QCOMPARE(reply.replyMessage, u"Hello,\n\nI am away."_s);
    QVERIFY(reply.continueProcessing);

    reply.source.clear();
    const auto changed = RuleScript::fromString(script.toString());
    QCOMPARE(changed.error, QString());
    QVERIFY(changed.rules.last().editable);
    QCOMPARE(changed.rules.last().replyMessage, reply.replyMessage);
    QCOMPARE(changed.rules.first().source, forward.source);
}

void RuleScriptTest::customRules_data()
{
    QTest::addColumn<QString>("script");
    QTest::addColumn<int>("count");

    QTest::newRow("command") << u"vacation \"away\";"_s << 1;
    QTest::newRow("same line") << u"keep; stop;"_s << 2;
    QTest::newRow("else") << u"if header :contains \"subject\" \"a\" { stop; } elsif true { keep; } else { discard; }"_s << 1;
    QTest::newRow("inner comment") << u"if header :contains \"subject\" \"a\" { stop; # why\n }"_s << 1;
    QTest::newRow("nested else") << u"if header :contains \"List-Id\" \"a\" { if header :matches \"Subject\" [\"*b*\", \"*c?d*\"] { "
                                    "fileinto :create \"B\"; } else { fileinto :create \"A\"; } }"_s
                                 << 1;
    QTest::newRow("nested") << u"if header :contains \"subject\" \"a\" { if true { stop; } }"_s << 1;
    QTest::newRow("flag after delivery") << u"if header :contains \"subject\" \"a\" { fileinto \"x\"; addflag \"\\\\Seen\"; }"_s << 1;
    QTest::newRow("after stop") << u"if header :contains \"subject\" \"a\" { stop; discard; }"_s << 1;
    QTest::newRow("vacation tag") << u"if header :contains \"subject\" \"a\" { vacation :handle \"x\" \"away\"; }"_s << 1;
    QTest::newRow("address contains") << u"if address :contains \"from\" \"a\" { stop; }"_s << 1;
    QTest::newRow("localpart") << u"if address :localpart \"from\" \"a\" { stop; }"_s << 1;
    QTest::newRow("set") << u"if header :matches \"Subject\" \"*\" { set \"subjwas\" \": \"; }"_s << 1;
    QTest::newRow("fileinto tag") << u"if header :contains \"subject\" \"a\" { fileinto :copy \"x\"; }"_s << 1;
    QTest::newRow("two values") << u"if header :contains \"subject\" [\"a\", \"b\"] { stop; }"_s << 1;
    QTest::newRow("regex") << u"if header :regex \"subject\" \"a*\" { stop; }"_s << 1;
    QTest::newRow("date without reply") << u"if currentdate :value \"ge\" \"date\" \"2026-12-24\" { stop; }"_s << 1;
    QTest::newRow("date and condition")
        << u"if allof (currentdate :value \"ge\" \"date\" \"2026-12-24\", header :is \"subject\" \"a\") { vacation \"away\"; }"_s << 1;
    QTest::newRow("time zone") << u"if currentdate :zone \"+0100\" :value \"ge\" \"date\" \"2026-12-24\" { vacation \"away\"; }"_s << 1;
    QTest::newRow("invalid date") << u"if currentdate :value \"ge\" \"date\" \"2026-13-24\" { vacation \"away\"; }"_s << 1;
    QTest::newRow("size") << u"if size :over 100K { stop; }"_s << 1;
    QTest::newRow("nested anyof") << u"if allof (anyof (header :is \"subject\" \"a\", header :is \"subject\" \"b\")) { stop; }"_s << 1;
}

void RuleScriptTest::customRules()
{
    QFETCH(QString, script);
    QFETCH(int, count);
    const auto parsed = RuleScript::fromString(script);
    QCOMPARE(parsed.error, QString());
    QCOMPARE(parsed.rules.size(), count);
    for (const auto &rule : parsed.rules) {
        QVERIFY(!rule.editable);
    }
    QCOMPARE(parsed.toString().simplified(), script.simplified());
}

void RuleScriptTest::preserveUnmodified()
{
    const auto custom = u"# rule:[Ünusual]\nif   header :regex \"Subject\"\n  \"é*\" {\n\tfileinto   \"a\"; # why\n}"_s;
    auto script = RuleScript::fromString(u"# Header\nrequire \"fileinto\";\nrequire [\"variables\"];\n\n"_s + custom
                                         + u"\n\n# note\n# rule:[B]\nif header :contains \"Subject\" \"b\" {stop;}\n\n# The end\n"_s);
    QCOMPARE(script.rules.size(), 2);
    QCOMPARE(script.rules.first().name, u"Ünusual"_s);

    auto &rule = script.rules.last();
    QVERIFY(rule.editable);
    QCOMPARE(rule.comment, "# note");
    rule.flag = true;
    rule.source.clear();
    QCOMPARE(script.toString(),
             u"# Header\nrequire [\"fileinto\", \"variables\", \"imap4flags\"];\n\n"_s + custom
                 + u"\n\n# note\n# rule:[B]\nif allof (header :contains \"subject\" \"b\")\n{\n    addflag \"\\\\Flagged\";\n    stop;\n}\n\n# The end\n"_s);
}

void RuleScriptTest::invalidScript()
{
    QVERIFY(RuleScript::fromString(u"keep;\nif {"_s).error.contains(u'2'));
    QVERIFY(RuleScript::fromString(QString()).error.isEmpty());
    QCOMPARE(RuleScript::fromString(u"# only a comment\n"_s).toString(), u"# only a comment\n"_s);
}

QTEST_GUILESS_MAIN(RuleScriptTest)

#include "rulescripttest.moc"
