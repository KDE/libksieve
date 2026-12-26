/*
   SPDX-FileCopyrightText: 2017-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "sieveeditorgraphicalmodewidgettest.h"

#include "../sieveeditorgraphicalmodewidget.h"
#include "scriptsparsing/parsingutil.h"
#include "tests/capability.h"
#include <KSieveCore/ParsingUtil>
#include <QLineEdit>
#include <QProcess>
#include <QStandardPaths>
#include <QTest>

#include <algorithm>

using namespace Qt::Literals::StringLiterals;

#ifndef Q_OS_WIN
void initLocale()
{
    setenv("LC_ALL", "en_US.utf-8", 1);
}

Q_CONSTRUCTOR_FUNCTION(initLocale)
#endif

SieveEditorGraphicalModeWidgetTest::SieveEditorGraphicalModeWidgetTest(QObject *parent)
    : QObject(parent)
{
    QStandardPaths::setTestModeEnabled(true);
}

QString readSieveFile(const QString &sieveFile)
{
    QFile file(sieveFile);
    bool result = file.open(QIODevice::ReadOnly);
    Q_ASSERT(result);
    Q_ASSERT(file.isOpen());
    const QString data = QString::fromUtf8(file.readAll());
    return data;
}

void diffFile(const QString &refFile, const QString &generatedFile)
{
    QProcess proc;
#ifdef _WIN32
    QStringList args = QStringList() << u"Compare-Object"_s << QString(u"(Get-Content %1)"_s).arg(refFile) << QString(u"(Get-Content %1)"_s).arg(generatedFile);

    proc.start(u"powershell"_s, args);
    QVERIFY(proc.waitForFinished());

    QEXPECT_FAIL("regexp", "Expected failure on regexp file. Problem with header + comparator", Continue);
    QEXPECT_FAIL("delete-headers-with-index", "Expected failure on delete-headers-with-index file. We depend against \"index\" feature", Continue);
    QEXPECT_FAIL("foreverypart", "Expected failure on foreverypart file. A lot of parsing errors.", Continue);

    QEXPECT_FAIL("failed-1", "Expected failure on failed-1 file. anyof + allof.", Continue);
    QEXPECT_FAIL("failed-if-in-if", "Expected failure on failed-if-in-if file. Problem with if in another if.", Continue);
    QEXPECT_FAIL("test-comment2", "Expected failure on test-comment2 file. Problem with # and /* .", Continue);
    QEXPECT_FAIL("wierd-script", "Missing ';' at the end of requires => invalid script", Continue);

    auto pStdOut = proc.readAllStandardOutput();
    if (pStdOut.size()) {
        qDebug() << "Files are different, diff output message:\n" << pStdOut.toStdString().c_str();
    }

    QCOMPARE(pStdOut.size(), 0);
#else
    // compare to reference file
    const QStringList args = QStringList() << u"-u"_s << refFile << generatedFile;

    proc.setProcessChannelMode(QProcess::ForwardedChannels);
    proc.start(u"diff"_s, args);
    QVERIFY(proc.waitForFinished());
    QEXPECT_FAIL("regexp", "Expected failure on regexp file. Problem with header + comparator", Continue);
    QEXPECT_FAIL("delete-headers-with-index", "Expected failure on delete-headers-with-index file. We depend against \"index\" feature", Continue);
    QEXPECT_FAIL("foreverypart", "Expected failure on foreverypart file. A lot of parsing errors.", Continue);

    QEXPECT_FAIL("failed-1", "Expected failure on failed-1 file. anyof + allof.", Continue);
    QEXPECT_FAIL("failed-if-in-if", "Expected failure on failed-if-in-if file. Problem with if in another if.", Continue);
    QEXPECT_FAIL("test-comment2", "Expected failure on test-comment2 file. Problem with # and /* .", Continue);
    QEXPECT_FAIL("wierd-script", "Missing ';' at the end of requires => invalid script", Continue);

    QCOMPARE(proc.exitCode(), 0);
#endif
}
void SieveEditorGraphicalModeWidgetTest::shouldLoadScripts()
{
    QFETCH(QString, input);
    QFETCH(bool, hasError);
    QFETCH(bool, success);

    KSieveUi::SieveEditorGraphicalModeWidget w;
    const QStringList capabilities = KSieveUi::Test::fullCapabilitiesList();

    w.setSieveCapabilities(capabilities);
    const QString originalFile = QLatin1StringView(KSIEVEUI_DATA_DIR) + u'/' + input + u".siv"_s;
    const QString refFile = QLatin1StringView(KSIEVEUI_DATA_DIR) + u'/' + input + u"-ref.siv"_s;
    const QString generatedFile = QLatin1StringView(KSIEVEUI_BINARY_DATA_DIR) + u'/' + input + u"-generated.siv"_s;
    QDir().mkpath(QStringLiteral(KSIEVEUI_BINARY_DATA_DIR));
    QString script = readSieveFile(originalFile);
    // First parsing
    bool result = false;
    QString doc = KSieveCore::ParsingUtil::parseScript(script, result);
    QCOMPARE(success, result);
    if (success) {
        QString error;
        w.loadScript(doc, error);
        QCOMPARE(hasError, !error.isEmpty());

        QString generatedScript = w.currentscript();

        doc = KSieveCore::ParsingUtil::parseScript(generatedScript, result);
        QCOMPARE(success, result);

        // second parsing
        w.loadScript(doc, error);
        QCOMPARE(hasError, !error.isEmpty());
        generatedScript = w.currentscript();

        // Create generated file
        QFile f(generatedFile);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(generatedScript.toUtf8());
        f.close();

        // qDebug() << " generatedScript" << generatedScript;

        // compare to reference file
        diffFile(refFile, generatedFile);
    }
}

void SieveEditorGraphicalModeWidgetTest::shouldLoadScripts_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<bool>("hasError");
    QTest::addColumn<bool>("success");
    QTest::newRow("test-vacation") << u"test-vacation"_s << true << true;

    QTest::newRow("test-foreach") << u"test-foreach"_s << false << true;
    QTest::newRow("not-condition") << u"not-condition"_s << false << true;
    QTest::newRow("test-envelop-without-part") << u"test-envelop-without-part"_s << false << true;
    QTest::newRow("include") << u"include"_s << false << true;
    QTest::newRow("notify") << u"notify"_s << true << true;
    QTest::newRow("test-exists") << u"test-exists"_s << false << true;
    QTest::newRow("vacation") << u"vacation"_s << false << true;
    QTest::newRow("test-metadataexists") << u"test-metadataexists"_s << false << true;
    QTest::newRow("test-date") << u"test-date"_s << false << true;
    QTest::newRow("redirect") << u"redirect"_s << false << true;
    QTest::newRow("test-forwarding") << u"test-forwarding"_s << false << true;
    QTest::newRow("test-elseif") << u"test-elseif"_s << false << true;
    QTest::newRow("test-address-order") << u"test-address-order"_s << false << true;
    QTest::newRow("test-regexp") << u"test-regexp"_s << false << true;
    QTest::newRow("emptyscript") << u"empty"_s << false << true;
    QTest::newRow("simplescript") << u"simple"_s << false << true;
    QTest::newRow("bodywithlist") << u"body"_s << false << true;
    QTest::newRow("add-flags") << u"add-flags"_s << false << true;
    QTest::newRow("test-virus") << u"test-virus"_s << false << true;
    QTest::newRow("replace") << u"replace"_s << false << true;
    QTest::newRow("test-envelop") << u"test-envelop"_s << false << true;
    QTest::newRow("test-servermetadataexists") << u"test-servermetadataexists"_s << false << true;

    QTest::newRow("test-vacation") << u"test-vacation"_s << true << true;
    QTest::newRow("test-forwarding") << u"test-forwarding"_s << false << true;
    QTest::newRow("test-elseif") << u"test-elseif"_s << false << true;
    QTest::newRow("test-address-order") << u"test-address-order"_s << false << true;
    QTest::newRow("test-regexp") << u"test-regexp"_s << false << true;
    QTest::newRow("test-envelop-without-part") << u"test-envelop-without-part"_s << false << true;
    QTest::newRow("test-anti-slash") << u"test-anti-slash"_s << false << true;
    QTest::newRow("test-current-date") << u"test-current-date"_s << false << true;

    QTest::newRow("delete-headers") << u"delete-headers"_s << false << true;
    QTest::newRow("mailboxexist") << u"mailboxexist"_s << false << true;
    QTest::newRow("extract-text") << u"extract-text"_s << false << true;
    QTest::newRow("enclose") << u"enclose"_s << false << true;
    QTest::newRow("add-single-flag") << u"add-single-flag"_s << false << true;
    QTest::newRow("fileinfo") << u"fileinfo"_s << false << true;

    QTest::newRow("variable-lower") << u"variable-lower"_s << false << true;
    QTest::newRow("test-environnement") << u"test-environnement"_s << false << true;
    QTest::newRow("test-has-flags") << u"test-has-flags"_s << false << true;
    QTest::newRow("test-spam-plus") << u"test-spam-plus"_s << false << true;
    QTest::newRow("remove-flags") << u"remove-flags"_s << false << true;
    QTest::newRow("variable") << u"variable"_s << false << true;
    QTest::newRow("break") << u"break"_s << false << true;

    QTest::newRow("test-exists") << u"test-exists"_s << false << true;
    QTest::newRow("vacation") << u"vacation"_s << false << true;
    QTest::newRow("test-metadataexists") << u"test-metadataexists"_s << false << true;
    QTest::newRow("test-date") << u"test-date"_s << false << true;
    QTest::newRow("redirect") << u"redirect"_s << false << true;
    QTest::newRow("convert-action") << u"convert-action"_s << false << true;
    QTest::newRow("address-with-default-all-parameter") << u"address-with-default-all-parameter"_s << false << true;
    QTest::newRow("not-condition2") << u"not-condition2"_s << false << true;
    QTest::newRow("address-with-default-is-parameter") << u"address-with-default-is-parameter"_s << false << true;
    QTest::newRow("test-spam") << u"test-spam"_s << false << true;
    QTest::newRow("reject") << u"reject"_s << false << true;
    QTest::newRow("keep") << u"keep"_s << false << true;
    QTest::newRow("test-headers") << u"test-headers"_s << false << true;
    QTest::newRow("vacation-active-discard") << u"vacation-active-discard"_s << false << true;
    QTest::newRow("vacation-multiple") << u"vacation-multiple"_s << false << true;
    QTest::newRow("vacation-multiple-with-undefined-command") << u"vacation-multiple-with-undefined-command"_s << true << true;
    QTest::newRow("full-example1") << u"full-example1"_s << false << true;
    // We need to fix it.
    QTest::newRow("regexp") << u"regexp"_s << true << true;
    QTest::newRow("comparator") << u"comparator"_s << false << true;
    QTest::newRow("test-comment") << u"test-comment"_s << false << true;
    QTest::newRow("hasflag") << u"hasflag"_s << false << true;
    QTest::newRow("setflag") << u"setflag"_s << false << true;
    QTest::newRow("add-header") << u"add-header"_s << false << true;
    QTest::newRow("problem-with-inferior-char") << u"problem-with-inferior-char"_s << false << true;

    // We need to implement index support
    QTest::newRow("delete-headers-with-index") << u"delete-headers-with-index"_s << true << true;

    QTest::newRow("notify-2") << u"notify-2"_s << false << true;

    // Need to fix it
    QTest::newRow("foreverypart") << u"foreverypart"_s << true << true;

    QTest::newRow("test-foreverypart-complex") << u"test-foreverypart-complex"_s << false << true;
    QTest::newRow("test-envelop-subadress") << u"test-envelop-subadress"_s << false << true;
    QTest::newRow("test-current-date-custom") << u"test-current-date-custom"_s << false << true;

    // Failed
    QTest::newRow("failed-1") << u"failed-1"_s << true << true;
    QTest::newRow("failed-2") << u"failed-2"_s << false << true;
    QTest::newRow("failed-if-in-if") << u"failed-if-in-if"_s << true << true;

    QTest::newRow("test-comment2") << u"test-comment2"_s << false << true;
    QTest::newRow("test-comment3") << u"test-comment3"_s << false << true;
    QTest::newRow("test-comment4") << u"test-comment4"_s << false << true;

    QTest::newRow("test-value-as-list-quoted") << u"test-value-as-list-quoted"_s << false << true;
    QTest::newRow("test-header-value") << u"test-header-value"_s << false << true;

    QTest::newRow("test-comment5") << u"test-comment5"_s << false << true;
    QTest::newRow("test-comment6") << u"test-comment6"_s << false << true;
    QTest::newRow("test-comment7") << u"test-comment7"_s << false << true;
    QTest::newRow("test-comment8") << u"test-comment8"_s << false << true;
    QTest::newRow("test-comment9") << u"test-comment9"_s << false << true;

    QTest::newRow("test-date1") << u"test-date1"_s << false << true;

    QTest::newRow("test-header-multilist") << u"test-header-multilist"_s << false << true;
    QTest::newRow("test-header-multilist-comment") << u"test-header-multilist-comment"_s << true << true;

    QTest::newRow("wierd-script") << u"wierd-script"_s << true << true;

    QTest::newRow("test-text-with-backslash") << u"test-text-with-backslash"_s << false << true;
    // Bug 383756
    QTest::newRow("body-without-bodytype") << u"body-without-bodytype"_s << false << true;
}

void SieveEditorGraphicalModeWidgetTest::shouldEscapeTypedText_data()
{
    QTest::addColumn<QString>("test");
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("expected");

    const QStringList tests{
        u"header :is \"subject\" "_s,
        u"address :all :is \"from\" "_s,
        u"envelope :all :is \"from\" "_s,
        u"body :text :is "_s,
        u"metadata :is \"INBOX\" \"a\" "_s,
        u"servermetadata :is \"INBOX\" \"a\" "_s,
        u"hasflag :is "_s,
    };
    for (const QString &test : tests) {
        const QByteArray name = test.section(u' ', 0, 0).toLatin1();
        QTest::addRow("%s-quote", name.constData()) << test << u"a \"b\" c\\d"_s << u"\"a \\\"b\\\" c\\\\d\""_s;
        QTest::addRow("%s-bracket", name.constData()) << test << u"[a \"b]"_s << u"\"[a \\\"b]\""_s;
    }
    QTest::newRow("header-list") << tests.at(0) << u"[ \"a\", \"b\" ]"_s << u"[ \"a\", \"b\" ]"_s;
    QTest::newRow("body-separator") << tests.at(3) << u"a\"b; c"_s << u"[ \"a\\\"b\", \"c\" ]"_s;
}

void SieveEditorGraphicalModeWidgetTest::shouldEscapeTypedText()
{
    QFETCH(QString, test);
    QFETCH(QString, text);
    QFETCH(QString, expected);

    // Given
    KSieveUi::SieveEditorGraphicalModeWidget w;
    w.setSieveCapabilities(KSieveUi::Test::fullCapabilitiesList());
    bool result = false;
    QString error;
    w.loadScript(KSieveCore::ParsingUtil::parseScript(u"if %1\"placeholder\" { stop; }"_s.arg(test), result), error);
    QVERIFY(result);
    QVERIFY(error.isEmpty());

    // When
    const QList<QLineEdit *> edits = w.findChildren<QLineEdit *>();
    const auto it = std::ranges::find_if(edits, [](const QLineEdit *edit) {
        return edit->text() == "placeholder"_L1;
    });
    QVERIFY(it != edits.end());
    (*it)->setText(text);

    // Then
    const QString generatedScript = w.currentscript();
    QVERIFY2(generatedScript.contains(test + expected), qPrintable(generatedScript));
    (void)KSieveCore::ParsingUtil::parseScript(generatedScript, result);
    QVERIFY(result);
}

void SieveEditorGraphicalModeWidgetTest::shouldGenerateTypedVariable()
{
    // Given
    KSieveUi::SieveEditorGraphicalModeWidget w;
    w.setSieveCapabilities(KSieveUi::Test::fullCapabilitiesList());
    bool result = false;
    QString error;
    w.loadScript(KSieveCore::ParsingUtil::parseScript(u"if true { set \"a\" \"b\"; }"_s, result), error);
    QVERIFY(result);
    QVERIFY(error.isEmpty());

    // When
    auto variable = w.findChild<QLineEdit *>(u"variable"_s);
    QVERIFY(variable);
    variable->setText(u"name"_s);
    auto value = w.findChild<QLineEdit *>(u"value"_s);
    QVERIFY(value);
    value->setText(u"text"_s);

    // Then
    const QString generatedScript = w.currentscript();
    QVERIFY2(generatedScript.contains(u"set \"name\" \"text\";"_s), qPrintable(generatedScript));
}

void SieveEditorGraphicalModeWidgetTest::shouldNotLoseRules()
{
    QFETCH(QString, script);
    QFETCH(QStringList, missingCapabilities);
    QFETCH(bool, hasError);
    QFETCH(QStringList, expected);

    // Given
    KSieveUi::SieveEditorGraphicalModeWidget w;
    QStringList capabilities = KSieveUi::Test::fullCapabilitiesList();
    for (const QString &capability : std::as_const(missingCapabilities)) {
        capabilities.removeAll(capability);
    }
    w.setSieveCapabilities(capabilities);
    bool result = false;
    const QString doc = KSieveCore::ParsingUtil::parseScript(script, result);
    QVERIFY(result);

    // When
    QString error;
    w.loadScript(doc, error);

    // Then
    QCOMPARE(!error.isEmpty(), hasError);
    const QString generatedScript = w.currentscript();
    (void)KSieveCore::ParsingUtil::parseScript(generatedScript, result);
    QVERIFY2(result, qPrintable(generatedScript));
    qsizetype position = 0;
    for (const QString &str : std::as_const(expected)) {
        position = generatedScript.indexOf(str, position);
        QVERIFY2(position != -1, qPrintable(str + u" not found in "_s + generatedScript));
        position += str.length();
    }
}

void SieveEditorGraphicalModeWidgetTest::shouldNotLoseRules_data()
{
    QTest::addColumn<QString>("script");
    QTest::addColumn<QStringList>("missingCapabilities");
    QTest::addColumn<bool>("hasError");
    QTest::addColumn<QStringList>("expected");

    const QString lastRule = u"if header :contains \"subject\" \"last\" { discard; }"_s;
    const QString lastRuleGenerated = u"if header :contains \"subject\" \"last\"\n{\n    discard;"_s;

    QTest::newRow("foreverypart-with-name") << u"foreverypart :name \"a\" { if true { keep; } }\n"_s + lastRule << QStringList() << false
                                            << QStringList{u"foreverypart :name \"a\" {"_s, u"if true"_s, u"\n}\n"_s, lastRuleGenerated};
    QTest::newRow("foreverypart-without-name") << u"foreverypart { if true { keep; } }\n"_s + lastRule << QStringList() << false
                                               << QStringList{u"foreverypart {"_s, u"if true"_s, u"\n}\n"_s, lastRuleGenerated};
    QTest::newRow("foreverypart-after-if") << u"if false { stop; }\nforeverypart { if true { keep; } }\n"_s + lastRule << QStringList() << false
                                           << QStringList{u"if false"_s, u"foreverypart {"_s, u"if true"_s, u"\n}\n"_s, lastRuleGenerated};
    QTest::newRow("foreverypart-two-rules") << u"foreverypart { if true { keep; } if false { stop; } }\n"_s + lastRule << QStringList() << true
                                            << QStringList{lastRuleGenerated};
    QTest::newRow("foreverypart-break") << u"foreverypart { if true { keep; } break; }\n"_s + lastRule << QStringList() << true
                                        << QStringList{lastRuleGenerated};
    QTest::newRow("foreverypart-not-supported") << u"foreverypart { if true { keep; } }\n"_s + lastRule << QStringList{u"foreverypart"_s} << true
                                                << QStringList{lastRuleGenerated};
    QTest::newRow("include-not-supported") << u"include \"a\";\n"_s + lastRule << QStringList{u"include"_s} << true << QStringList{lastRuleGenerated};
    QTest::newRow("global-not-supported") << u"global \"a\";\nset \"a\" \"b\";\n"_s + lastRule << QStringList{u"include"_s} << true
                                          << QStringList{lastRuleGenerated};
    QTest::newRow("global-list") << u"global [\"a\", \"b\"];\n"_s + lastRule << QStringList() << true << QStringList{lastRuleGenerated};
    QTest::newRow("global-set-modifier") << u"global \"a\";\nset :lower \"a\" \"B\";\n"_s + lastRule << QStringList() << true << QStringList{lastRuleGenerated};
    QTest::newRow("keep-without-flags-support") << u"if true { keep; stop; }\n"_s + lastRule << QStringList{u"imap4flags"_s, u"imapflags"_s} << false
                                                << QStringList{u"keep;"_s, u"stop;"_s, lastRuleGenerated};
    QTest::newRow("keep-flags-not-supported") << u"if true { keep :flags \"\\\\Seen\"; stop; }\n"_s + lastRule << QStringList{u"imap4flags"_s, u"imapflags"_s}
                                              << true << QStringList{u"keep;"_s, u"stop;"_s, lastRuleGenerated};

    QTest::newRow("body-without-tag") << u"if body \"x\" { stop; }"_s << QStringList() << false << QStringList{u"if body :raw :is \"x\""_s, u"stop;"_s};
    QTest::newRow("body-only-type") << u"if body :text \"x\" { stop; }"_s << QStringList() << false << QStringList{u"if body :text :is \"x\""_s};
    QTest::newRow("body-content") << u"if body :content \"text/plain\" \"x\" { stop; }"_s << QStringList() << false
                                  << QStringList{u"if body :content \"text/plain\" :is \"x\""_s};
    QTest::newRow("body-content-list") << u"if body :contains :content \"text\" [\"x\", \"y\"] { stop; }"_s << QStringList() << false
                                       << QStringList{u"if body :content \"text\" :contains [ \"x\", \"y\" ]"_s};
    QTest::newRow("body-content-with-several-types") << u"if body :content [\"text\", \"image\"] \"x\" { stop; }"_s << QStringList() << true
                                                     << QStringList{u"stop;"_s};
    QTest::newRow("not-body") << u"if not body :contains \"x\" { stop; }"_s << QStringList() << false << QStringList{u"if not body :raw :contains \"x\""_s};

    // Tests, and what is generated for them when it is different
    const QList<std::pair<QString, QString>> negatedTests{
        {u"size :over 1M"_s, {}},
        {u"mailboxexists \"a\""_s, {}},
        {u"spamtest :value \"ge\" :comparator \"i;ascii-numeric\" \"3\""_s, u"spamtest"_s},
        {u"virustest :value \"ge\" :comparator \"i;ascii-numeric\" \"3\""_s, u"virustest"_s},
        {u"environment \"name\" \"x\""_s, {}},
        {u"ihave \"fileinto\""_s, {}},
        {u"true"_s, {}},
        {u"false"_s, {}},
        {u"metadataexists \"INBOX\" \"a\""_s, {}},
        {u"servermetadataexists \"a\""_s, {}},
        {u"convert \"image/tiff\" \"image/jpeg\" [\"pix-x=320\",\"pix-y=240\"]"_s, {}},
        {u"exists \"X-A\""_s, {}},
        {u"header \"subject\" \"x\""_s, u"header :is \"subject\" \"x\""_s},
        {u"hasflag \"x\""_s, u"hasflag :is \"x\""_s},
        {u"address \"from\" \"x\""_s, u"address :all :is \"from\" \"x\""_s},
        {u"address :domain \"from\" \"x\""_s, u"address :domain :is \"from\" \"x\""_s},
        {u"address :contains \"from\" \"x\""_s, u"address :all :contains \"from\" \"x\""_s},
        {u"envelope \"from\" \"x\""_s, u"envelope :all :is \"from\" \"x\""_s},
        {u"envelope :domain \"from\" \"x\""_s, u"envelope :domain :is \"from\" \"x\""_s},
        {u"date \"date\" \"hour\" \"09\""_s, u"date :is \"date\" \"hour\" \"09\""_s},
        {u"currentdate \"hour\" \"09\""_s, u"currentdate :is \"hour\" \"09\""_s},
        {u"metadata \"INBOX\" \"a\" \"x\""_s, u"metadata :is \"INBOX\" \"a\" \"x\""_s},
        {u"servermetadata \"INBOX\" \"a\" \"x\""_s, u"servermetadata :is \"INBOX\" \"a\" \"x\""_s},
    };
    for (const auto &[test, generated] : negatedTests) {
        const QString generatedTest = generated.isEmpty() ? test : generated;
        QTest::addRow("not-%s", qPrintable(test)) << u"if not %1 { stop; }\n"_s.arg(test) + lastRule << QStringList() << false
                                                  << QStringList{u"if not "_s + generatedTest, u"stop;"_s, lastRuleGenerated};
        QTest::addRow("anyof-not-%s", qPrintable(test))
            << u"if anyof (not %1, %1) { stop; }\n"_s.arg(test) + lastRule << QStringList() << false
            << QStringList{u"if anyof (not "_s + generatedTest, u"\n, "_s + generatedTest, u"stop;"_s, lastRuleGenerated};
    }
    QTest::newRow("not-newline") << u"if not\ntrue { stop; }\n"_s + lastRule << QStringList() << false
                                 << QStringList{u"if not true"_s, u"stop;"_s, lastRuleGenerated};
    QTest::newRow("anyof-not-newline") << u"if anyof (not\ntrue, not /* a */ false) { stop; }\n"_s + lastRule << QStringList() << false
                                       << QStringList{u"if anyof (not true"_s, u", not false # a "_s, u"stop;"_s, lastRuleGenerated};

    // Statements which must be generated without any change
    const QStringList unchangedStatements{
        u"if size :over 500000"_s,
        u"if size :over 0"_s,
        u"if size :over 200000K"_s,
        u"if currentdate :is \"date\" \"2026-12-24\""_s,
        u"if currentdate :matches \"date\" \"2026-*\""_s,
        u"if currentdate :is \"time\" \"10:07:30\""_s,
        u"if currentdate :matches \"hour\" \"1*\""_s,
        u"if currentdate :is \"julian\" \"61398\""_s,
        u"if currentdate :is \"zone\" \"+0100\""_s,
        u"if date :is \"date\" \"iso8601\" \"2026-12-24T10:00:00Z\""_s,
        u"if ihave [ \"fileinto\", \"copy\" ]"_s,
        u"if environment \"name\" \"a\\\"b\\\\c\""_s,
        u"if mailboxexists \"a\\\"b\\\\c\""_s,
        u"if servermetadata :is \"INBOX\" \"a\\\"b\" \"c\\\\d\""_s,
        u"if hasflag :is \"\\\\Seen\""_s,
        u"if body :content \"a\\\"b\" :is \"x\""_s,
        u"extracttext \"v\";"_s,
        u"extracttext :first 200000 \"v\";"_s,
        u"set \"a\" \"b\\\"c\\\\d\";"_s,
        u"fileinto \"a\\\"b\\\\c\";"_s,
        u"redirect \"\\\"a b\\\"@example.org\";"_s,
        u"addheader \"X-A\" \"b\\\"c\\\\d\";"_s,
        u"deleteheader :is \"X-A\" \"b\\\"c\\\\d\";"_s,
        u"vacation :seconds 86400 :subject \"a \\\"b\\\" c\\\\d\" text:\n..\n..a\nb\n.\n;"_s,
        u"reject text:\na\n..\n...b\n.\n;"_s,
        u"extracttext :first 0 \"v\";"_s,
        u"if currentdate :contains \"hour\" \"1\""_s,
        u"if currentdate :is \"year\" \"26\""_s,
        u"if currentdate :is \"month\" \"08\""_s,
        u"deleteheader :is \"X-A\" \"\";"_s,
        u"enclose :headers [ \"X: a\\\"b\", \"Y: c\" ] text:\na\n.\n;"_s,
        u"enclose :subject \"a\" :headers \"X: a\\\"b\" text:\na\n.\n;"_s,
        u"set :lower \"a\" \"b\";"_s,
        u"set :lower :quoteregex \"a\" \"b\";"_s,
        u"vacation text:\na\n.\n;"_s,
        u"vacation :days 0 text:\na\n.\n;"_s,
        u"vacation :addresses [ \"\\\"a; b\\\" <a@example.org>\" ] text:\na\n.\n;"_s,
        u"if header :contains \"subject\" \"a \\\"b\\\" c\\\\d\""_s,
        u"if header :contains \"subject\" \"[a]\""_s,
        u"if header :contains \"subject\" [ \"a\\\"b\", \"c\\\\d\" ]"_s,
        u"if header :is \"X-\\\"A\" \"a\""_s,
        u"if address :all :is \"from\" \"\\\"a\\\\b\\\"@example.org\""_s,
        u"if address :all :is \"from\" [ \"a\\\"b\", \"c\\\\d\" ]"_s,
        u"if envelope :all :is \"from\" \"\\\"a\\\\b\\\"@example.org\""_s,
        u"if body :text :contains \"a \\\"b\\\" c\\\\d\""_s,
        u"if body :text :contains \"[a]\""_s,
        u"if body :text :contains [ \"a; b\" ]"_s,
        u"if body :text :contains [ \" a \" ]"_s,
        u"if metadata :is \"INBOX\" \"a\" \"b\\\"c\\\\d\""_s,
    };
    for (const QString &statement : unchangedStatements) {
        const bool isTest = statement.startsWith("if "_L1);
        const QString script = isTest ? statement + u" { stop; }\n"_s : u"if true { %1 }\n"_s.arg(statement);
        QTest::addRow("unchanged-%s", qPrintable(statement)) << script + lastRule << QStringList() << false << QStringList{statement, lastRuleGenerated};
    }
    QTest::newRow("body-with-separator") << u"if body :text :contains \"a; b\" { stop; }"_s << QStringList() << false
                                         << QStringList{u"if body :text :contains [ \"a; b\" ]"_s};
    QTest::newRow("header-like-a-list") << u"if header :is \"subject\" \"[ \\\"a\\\" ]\" { stop; }"_s << QStringList() << false
                                        << QStringList{u"if header :is \"subject\" [ \"[ \\\"a\\\" ]\" ]"_s};
    QTest::newRow("size-too-big") << u"if size :over 3000000000 { stop; }"_s << QStringList() << true << QStringList{u"stop;"_s};
    QTest::newRow("date-unknown-part") << u"if currentdate :is \"other\" \"1\" { stop; }"_s << QStringList() << true << QStringList{u"stop;"_s};
    QTest::newRow("extracttext-modifier") << u"if true { extracttext :lower \"v\"; }"_s << QStringList() << true << QStringList{u"extracttext \"v\";"_s};
    QTest::newRow("global-set-local") << u"global \"a\";\nset \"b\" \"c\";\n"_s << QStringList() << false << QStringList{u"set \"b\" \"c\";"_s};
    QTest::newRow("set-two-modifiers") << u"if true { set :quotewildcard :lower \"a\" \"b\"; }"_s << QStringList() << true
                                       << QStringList{u"set :quotewildcard \"a\" \"b\";"_s};
    QTest::newRow("deleteheader-without-value") << u"if true { deleteheader \"X-A\"; }"_s << QStringList() << false
                                                << QStringList{u"deleteheader :is \"X-A\";"_s};
    QTest::newRow("comment-after-not") << u"if not /* a */ true # b\n { stop; }"_s << QStringList() << false
                                       << QStringList{u"if not true # a \n # b\n"_s, u"stop;"_s};
    QTest::newRow("comment-in-foreverypart") << u"# a\nforeverypart {\n# b\nif true { stop; }\n# c\n}\n"_s + lastRule << QStringList() << false
                                             << QStringList{u"# a\n"_s, u"# b\n"_s, u"# c\n"_s, u"foreverypart {"_s, u"if true"_s, lastRuleGenerated};
    QTest::newRow("comment-between-actions") << u"keep;\n# a\nstop;\n"_s << QStringList() << false << QStringList{u"# a\n"_s, u"keep;"_s, u"stop;"_s};
    QTest::newRow("comment-at-the-end") << lastRule + u"\n# a\n# b\n"_s << QStringList() << false << QStringList{u"# a\n"_s, u"# b\n"_s, lastRuleGenerated};
    QTest::newRow("action-before-include") << u"keep;\ninclude \"a\";\n"_s + lastRule << QStringList() << false
                                           << QStringList{u"keep;"_s, u"include :personal \"a\";"_s, lastRuleGenerated};
    QTest::newRow("action-before-global") << u"fileinto \"a\";\nglobal \"b\";\n"_s + lastRule << QStringList() << false
                                          << QStringList{u"fileinto \"a\";"_s, u"global \"b\";"_s, lastRuleGenerated};
    const QStringList unsupportedStatements{
        u"if mailboxexists [ \"a\", \"b\" ]"_s,
        u"if header :comparator \"i;ascii-casemap\" :contains \"a\" \"b\""_s,
        u"if anyof (not mailboxexists [ \"a\", \"b\" ], true)"_s,
        u"if currentdate :value \"ge\" \"date\" \"2026-01-01\""_s,
        u"if metadata :is \"INBOX\" \"a\" [ \"b\", \"c\" ]"_s,
        u"redirect [ \"a\", \"b\" ];"_s,
        u"deleteheader :is \"X-A\" [ \"b\", \"c\" ];"_s,
    };
    for (const QString &statement : unsupportedStatements) {
        const QString script = statement.startsWith("if "_L1) ? statement + u" { stop; }\n"_s : u"if true { %1 stop; }\n"_s.arg(statement);
        QTest::addRow("unsupported-%s", qPrintable(statement)) << script + lastRule << QStringList() << true << QStringList{u"stop;"_s, lastRuleGenerated};
    }
    QTest::newRow("vacation-too-big") << u"if true { vacation :seconds 3000000000 \"a\"; }\n"_s + lastRule << QStringList() << true
                                      << QStringList{lastRuleGenerated};
    QTest::newRow("extracttext-too-big") << u"if true { extracttext :first 3000000000 \"v\"; }\n"_s + lastRule << QStringList() << true
                                         << QStringList{lastRuleGenerated};
    QTest::newRow("global-set-empty") << u"global \"a\";\nset \"a\" \"\";\n"_s << QStringList() << false << QStringList{u"set \"a\" \"\";"_s};
    QTest::newRow("comment-before-local-variable") << u"global \"a\";\n# b\nset \"c\" \"1\";\n"_s << QStringList() << false
                                                   << QStringList{u"# b\n"_s, u"global \"a\";"_s, u"set \"c\" \"1\";"_s};
    QTest::newRow("comment-between-tests") << u"if /* a */ anyof /* b */ (true, # c\n not false, /* d */ not /* e */ true) /* f */ { stop; }"_s << QStringList()
                                           << false
                                           << QStringList{u"if anyof (true # a \n # b \n # c\n, not false\n, not true # d \n # e \n"_s,
                                                          u"# f \n"_s,
                                                          u"stop;"_s};
    QTest::newRow("comment-before-test") << u"if /* a */ true { stop; }"_s << QStringList() << false << QStringList{u"if true # a \n"_s, u"stop;"_s};
    QTest::newRow("comment-after-last-action") << u"if true {\n# a\nkeep;\nstop; # b\n# c\n}\n"_s + lastRule << QStringList() << false
                                               << QStringList{u"# a\n"_s, u"keep;"_s, u"# b\n"_s, u"# c\n"_s, u"stop;"_s, lastRuleGenerated};
    QTest::newRow("comment-before-else") << u"# a\nif true { stop; }\n# b\nelsif false { keep; }\n# c\nelse { keep; }\n"_s + lastRule << QStringList() << false
                                         << QStringList{u"# a\n"_s, u"# b\n"_s, u"# c\n"_s, u"if true"_s, lastRuleGenerated};
    QTest::newRow("require-without-semicolon") << u"require \"fileinto\"\nif true { stop; }"_s << QStringList() << true << QStringList();
    QTest::newRow("notify-without-method") << u"if true { notify :message \"a\"; }"_s << QStringList() << true << QStringList{u":message \"a\""_s};
    QTest::newRow("global-before-include") << u"global \"a\";\ninclude \"b\";\n"_s + lastRule << QStringList() << false
                                           << QStringList{u"global \"a\";"_s, u"include :personal \"b\";"_s, lastRuleGenerated};
    QTest::newRow("comment-only") << u"# a\n# b\n"_s << QStringList() << false << QStringList{u"# a\n"_s, u"# b\n"_s};
    QTest::newRow("comment-without-action") << u"if true {\n# a\n}\nelse {\n# b\n}\n"_s + lastRule << QStringList() << false
                                            << QStringList{u"# a\n"_s, u"# b\n"_s, u"if true"_s, lastRuleGenerated};
    QTest::newRow("comment-before-foreverypart-block") << u"foreverypart /* a */ { if true { stop; } }\n"_s + lastRule << QStringList() << false
                                                       << QStringList{u"# a \n"_s, u"foreverypart {"_s, lastRuleGenerated};
    QTest::newRow("comment-between-includes") << u"include \"a\";\n# b\ninclude \"c\";\nforeverypart { if true { stop; } }\n"_s << QStringList() << false
                                              << QStringList{u"# b\n"_s, u"include :personal \"a\";"_s, u"include :personal \"c\";"_s, u"foreverypart {"_s};
    QTest::newRow("comment-between-globals") << u"global \"a\";\n# b\nglobal \"c\";\nforeverypart { if true { stop; } }\n"_s << QStringList() << false
                                             << QStringList{u"# b\n"_s, u"global \"a\";"_s, u"global \"c\";"_s, u"foreverypart {"_s};
    QTest::newRow("comment-in-argument") << u"if header :is \"subject\" [\"a\", # b\n \"c\"] { stop; }"_s << QStringList() << true
                                         << QStringList{u"if header :is \"subject\" [ \"a\", \"c\" ]"_s, u"stop;"_s};
    QTest::newRow("comment-before-global-variable") << u"global \"a\";\n# b\nset \"a\" \"1\";\ninclude \"c\";\n"_s << QStringList() << false
                                                    << QStringList{u"# b\nglobal \"a\";\nset \"a\" \"1\";"_s, u"include :personal \"c\";"_s};
    const QStringList namedStatements{
        u"global \"a\";"_s,
        u"include :personal \"a\";"_s,
        u"keep;"_s,
        u"if true\n{\n    stop;\n} "_s,
    };
    for (const QString &first : namedStatements) {
        for (const QString &second : namedStatements) {
            const QString rules = u"# rule:[A]\n# a\n%1\n\n# rule:[B]\n# b\n%2\n"_s.arg(first, second);
            QTest::addRow("named-rules-%s-%s", qPrintable(first.section(u' ', 0, 0)), qPrintable(second.section(u' ', 0, 0)))
                << rules << QStringList() << false << QStringList{u"# rule:[A]\n# a\n"_s + first, u"# rule:[B]\n# b\n"_s + second};
        }
    }
    QTest::newRow("named-rule-with-include-and-if") << lastRule + u"\n# rule:[B]\ninclude \"a\";\nif true { stop; }\n"_s << QStringList() << false
                                                    << QStringList{lastRuleGenerated, u"# rule:[B]\ninclude :personal \"a\";\nif true"_s};
    QTest::newRow("named-rule-without-action") << lastRule + u"\n# rule:[B]\n"_s << QStringList() << false << QStringList{lastRuleGenerated, u"# rule:[B]\n"_s};
    QTest::newRow("name-in-foreverypart") << u"foreverypart {\n# rule:[B]\nif true { stop; }\n}\n"_s << QStringList() << true
                                          << QStringList{u"foreverypart {"_s, u"stop;"_s};
    QTest::newRow("comment-on-the-line-of-a-test") << u"if anyof (true, # a\n# b\nfalse) { stop; }"_s << QStringList() << false
                                                   << QStringList{u"if anyof (true # a\n, false # b\n)"_s, u"stop;"_s};
    QTest::newRow("comment-on-the-line-of-an-action") << u"if true {\nkeep; # a\n# b\nstop; # c\n}\n"_s << QStringList() << false
                                                      << QStringList{u"    # a\n    keep;\n    # b\n    # c\n    stop;"_s};
    QTest::newRow("comment-on-the-line-of-a-rule") << u"require \"fileinto\"; # a\nif true { stop; } # b\n# c\nif false { keep; } # d\n"_s << QStringList()
                                                   << false << QStringList{u"# a\n# b\nif true"_s, u"# c\n# d\nif false"_s};
    QTest::newRow("empty-named-rules") << u"# rule:[A]\n# a\n\n# rule:[B]\nstop;\n# rule:[C]\n# c\n# rule:[D]\n# d\nif true { stop; }\n"_s << QStringList()
                                       << false
                                       << QStringList{u"# rule:[A]\n# a\n"_s, u"# rule:[B]\nstop;"_s, u"# rule:[C]\n# c\n"_s, u"# rule:[D]\n# d\nif true"_s};
    QTest::newRow("rule-without-brackets") << u"keep; # rule: a\n# rule: b\nif true { stop; }\n"_s << QStringList() << false
                                           << QStringList{u"# rule: a\nkeep;"_s, u"# rule: b\nif true"_s};
    QTest::newRow("comment-with-rule") << u"include \"a\";\n# This rule: b\ninclude \"c\";\n"_s << QStringList() << false
                                       << QStringList{u"# This rule: b\ninclude :personal \"a\";\ninclude :personal \"c\";"_s};
    for (const QString &name : {u"# rule:[A] "_s, u"# rule: [A]"_s, u"#rule:[ A ]"_s, u"#SCRIPTNAME:A"_s, u"# SCRIPTNAME: A "_s}) {
        QTest::addRow("rule-name-%s", qPrintable(name)) << name + u"\nstop;\n"_s << QStringList() << false << QStringList{u"# rule:[A]\nstop;"_s};
    }
    QTest::newRow("rule-name-on-several-lines") << u"/* rule:[A]\nb */\nstop;\n"_s << QStringList() << false << QStringList{u"# rule:[A]\n#b \n"_s, u"stop;"_s};
}

void SieveEditorGraphicalModeWidgetTest::shouldNotChangeGeneratedScript_data()
{
    QTest::addColumn<QString>("script");

    QTest::newRow("empty-rule-first") << u"# rule:[A]\n# a\n\n# rule:[B]\nstop;\n"_s;
    QTest::newRow("empty-rule-between") << u"stop;\n# rule:[A]\n# a\n\n# b\n\n# rule:[B]\nstop;\n"_s;
    QTest::newRow("empty-rule-last") << u"stop;\n\n# rule:[A]\n# a\n\n"_s;
    QTest::newRow("comment-only") << u"# a\n\n# b\n\n"_s;
    QTest::newRow("empty-line-before-comment") << u"# rule:[A]\n\n# a\n\nstop;\n\n# rule:[B]\n\n# b\n"_s;
}

void SieveEditorGraphicalModeWidgetTest::shouldNotChangeGeneratedScript()
{
    QFETCH(QString, script);

    // Given
    KSieveUi::SieveEditorGraphicalModeWidget w;
    w.setSieveCapabilities(KSieveUi::Test::fullCapabilitiesList());
    const auto load = [&w](const QString &str) {
        bool result = false;
        QString error;
        w.loadScript(KSieveCore::ParsingUtil::parseScript(str, result), error);
        return result && error.isEmpty();
    };
    QVERIFY(load(script));
    const QString generatedScript = w.currentscript();

    // When
    QVERIFY(load(generatedScript));

    // Then
    QCOMPARE(w.currentscript(), generatedScript);
}

QTEST_MAIN(SieveEditorGraphicalModeWidgetTest)

#include "moc_sieveeditorgraphicalmodewidgettest.cpp"
