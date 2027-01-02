/*
   SPDX-FileCopyrightText: 2026-2027 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "sieveeditortextmodewidgettest.h"

#include "autocreatescripts/autocreatescriptdialog.h"
#include "editor/sieveeditortextmodewidget.h"
#include "editor/sievetextedit.h"

#include <QApplication>
#include <QDialog>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTest>
#include <QTimer>

using namespace Qt::Literals::StringLiterals;

SieveEditorTextModeWidgetTest::SieveEditorTextModeWidgetTest(QObject *parent)
    : QObject(parent)
{
    QStandardPaths::setTestModeEnabled(true);
}

void SieveEditorTextModeWidgetTest::shouldWarnBeforeEditingRule_data()
{
    QTest::addColumn<QString>("rule");
    QTest::addColumn<bool>("warning");

    QTest::newRow("supported") << u"if true { stop; }"_s << false;
    QTest::newRow("unsupported") << u"if header :comparator \"i;octet\" \"subject\" \"a\" { stop; }"_s << true;
}

void SieveEditorTextModeWidgetTest::shouldWarnBeforeEditingRule()
{
    QFETCH(QString, rule);
    QFETCH(bool, warning);

    // Given
    KSieveUi::SieveEditorTextModeWidget w;
    w.setScript(rule);
    auto edit = w.findChild<KSieveUi::SieveTextEdit *>();
    QVERIFY(edit);
    edit->selectAll();

    QList<bool> editors;
    QTimer timer;
    connect(&timer, &QTimer::timeout, this, [&editors] {
        if (auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            editors.append(qobject_cast<KSieveUi::AutoCreateScriptDialog *>(dialog) != nullptr);
            dialog->reject();
        }
    });
    timer.start(10);

    // When
    Q_EMIT edit->editRule(rule);

    // Then
    QCOMPARE(editors, QList<bool>{!warning});
    QCOMPARE(w.currentscript(), rule);
}

void SieveEditorTextModeWidgetTest::shouldKeepRequiresWhenEditingRule_data()
{
    QTest::addColumn<QString>("selected");
    QTest::addColumn<QString>("others");
    QTest::addColumn<QStringList>("expectedRequires");

    const QString rule = u"if true { fileinto \"a\"; }\n"_s;
    QTest::newRow("whole-script") << u"require \"fileinto\";\n"_s + rule << QString() << QStringList{u"require \"fileinto\";"_s};
    QTest::newRow("used-by-others") << u"require [\"fileinto\", \"copy\"];\n"_s + rule << u"fileinto :copy \"b\";"_s
                                    << QStringList{u"require \"fileinto\";"_s, u"require \"copy\";"_s};
    QTest::newRow("require-not-selected") << rule << u"require \"copy\";"_s << QStringList{u"require \"fileinto\";"_s, u"require \"copy\";"_s};
    QTest::newRow("require-in-comment") << u"require \"fileinto\";\n"_s + rule << u"# old: require \"fileinto\";\nfileinto \"b\";"_s
                                        << QStringList{u"require \"fileinto\";"_s};
    QTest::newRow("require-list-not-selected") << rule << u"require [\"fileinto\", \"copy\"];"_s << QStringList{u"require [\"fileinto\", \"copy\"];"_s};
    QTest::newRow("invalid-script") << rule << u"require \"fileinto\";\nif {"_s << QStringList{u"require \"fileinto\";"_s};
}

void SieveEditorTextModeWidgetTest::shouldKeepRequiresWhenEditingRule()
{
    QFETCH(QString, selected);
    QFETCH(QString, others);
    QFETCH(QStringList, expectedRequires);

    // Given
    KSieveUi::SieveEditorTextModeWidget w;
    w.setSieveCapabilities({u"fileinto"_s, u"copy"_s});
    w.setScript(selected + others);
    auto edit = w.findChild<KSieveUi::SieveTextEdit *>();
    QVERIFY(edit);
    QTextCursor cursor = edit->textCursor();
    cursor.setPosition(0);
    cursor.setPosition(selected.length(), QTextCursor::KeepAnchor);
    edit->setTextCursor(cursor);

    QTimer timer;
    connect(&timer, &QTimer::timeout, this, [] {
        if (auto dialog = qobject_cast<KSieveUi::AutoCreateScriptDialog *>(QApplication::activeModalWidget())) {
            dialog->accept();
        }
    });
    timer.start(10);

    // When
    Q_EMIT edit->editRule(selected);

    // Then
    const QString script = w.currentscript();
    QVERIFY2(script.contains(u"fileinto \"a\";"_s), qPrintable(script));
    QVERIFY(script.contains(others));
    QStringList requireLines = script.split(u'\n').filter(QRegularExpression(u"^require"_s));
    requireLines.sort();
    expectedRequires.sort();
    QCOMPARE(requireLines, expectedRequires);
}

QTEST_MAIN(SieveEditorTextModeWidgetTest)

#include "moc_sieveeditortextmodewidgettest.cpp"
