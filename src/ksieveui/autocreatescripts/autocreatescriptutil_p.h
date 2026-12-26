/*
   SPDX-FileCopyrightText: 2013-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "ksieveui_private_export.h"

#include <QStringList>

#include <optional>
class QWidget;
class QXmlStreamReader;
namespace KSieveUi
{
class AbstractRegexpEditorLineEdit;
class AbstractMoveImapFolderWidget;
class AbstractSelectEmailLineEdit;
namespace AutoCreateScriptUtil
{
[[nodiscard]] QString createMultiLine(const QString &str);
[[nodiscard]] QString createList(const QString &str, QChar separator, bool addEndSemiColon = true);
[[nodiscard]] QString createList(const QStringList &lst, bool addSemiColon = true, bool protectSlash = false);
[[nodiscard]] QStringList createListFromString(QString str);
[[nodiscard]] QString createAddressList(const QString &str, bool addSemiColon = true);
[[nodiscard]] QString negativeString(bool isNegative);
[[nodiscard]] QString tagValueWithCondition(const QString &tag, bool notCondition);
[[nodiscard]] QString tagValue(const QString &tag);
[[nodiscard]] QString strValue(QXmlStreamReader &element);
[[nodiscard]] QStringList listValue(QXmlStreamReader &element);
/*!
 * Reads the number in the current element. If it is too big, adds a message to \a error and returns the maximum.
 */
[[nodiscard]] int numberValue(QXmlStreamReader &element, const QString &name, QString &error);
/*!
 * Reads the current element up to its end, and returns it as a document of its own.
 */
[[nodiscard]] QString readElement(QXmlStreamReader &element);
[[nodiscard]] QString listValueToStr(QXmlStreamReader &element);
[[nodiscard]] QString fixListValue(const QString &valueStr);
/*!
 * Returns whether \a str is a Sieve list of quoted strings.
 */
[[nodiscard]] bool isList(const QString &str);
/*!
 * Returns the text to show for the string \a str in a field which also accepts a list,
 * either as a Sieve list or as strings separated by \a separator.
 */
[[nodiscard]] QString strToFieldText(const QString &str, QChar separator = {});
[[nodiscard]] QString quoteStr(const QString &str, bool protectSlash = true);
void comboboxItemNotFound(const QString &searchItem, const QString &name, QString &error);
[[nodiscard]] QString createFullWhatsThis(const QString &help, const QString &href);
[[nodiscard]] QString protectSlash(QString str);
[[nodiscard]] QString indentation();
[[nodiscard]] AbstractRegexpEditorLineEdit *createRegexpEditorLineEdit(QWidget *parent = nullptr);
[[nodiscard]] QString generateConditionComment(const QString &comment);
[[nodiscard]] QString loadConditionComment(QString originalComment, const QString &comment);
/*!
 * Returns the name of the rule given by \a comment, or std::nullopt when it is another comment.
 */
[[nodiscard]] std::optional<QString> ruleName(const QString &comment);
KSIEVEUI_TESTS_EXPORT KSieveUi::AbstractMoveImapFolderWidget *createImapFolderWidget();
KSIEVEUI_TESTS_EXPORT KSieveUi::AbstractSelectEmailLineEdit *createSelectEmailsWidget();
}
}
