/*
   SPDX-FileCopyrightText: 2013-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "autocreatescriptutil_p.h"

#include <KLocalizedString>

#include <KPluginFactory>
#include <KPluginMetaData>
#include <QRegularExpression>
#include <QStringList>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include "autocreatescripts/sieveconditions/widgets/regexpeditorlineedit.h"

#include <KSieveUi/AbstractMoveImapFolderWidget>
#include <KSieveUi/AbstractSelectEmailLineEdit>

#include "widgets/moveimapfolderwidget.h"

#include "autocreatescripts/sieveactions/widgets/addresslineedit.h"

#include <limits>

using namespace KSieveUi;
using namespace Qt::Literals::StringLiterals;
QString AutoCreateScriptUtil::createMultiLine(const QString &str)
{
    // A line which starts with a dot must be escaped, a lone dot ends the text
    QString text = str;
    text.replace("\n."_L1, "\n.."_L1);
    if (text.startsWith(u'.')) {
        text.prepend(u'.');
    }
    return u"\n%1\n.\n;\n"_s.arg(text);
}

QString AutoCreateScriptUtil::createList(const QString &str, QChar separator, bool addEndSemiColon)
{
    QStringList list = str.split(separator);
    for (QString &value : list) {
        value = value.trimmed();
    }
    const int count = list.count();
    switch (count) {
    case 1:
        return QLatin1StringView("\"") + quoteStr(list.first()) + QLatin1StringView("\"");
    default: {
        const QString result = createList(list, addEndSemiColon, true);
        return result;
    }
    }
}

QString AutoCreateScriptUtil::quoteStr(const QString &str, bool protectSlash)
{
    QString st = str;
    if (protectSlash) {
        st = AutoCreateScriptUtil::protectSlash(str);
    }
    return st.replace(QLatin1StringView("\""), u"\\\""_s);
}

QString AutoCreateScriptUtil::protectSlash(QString str)
{
    return str.replace(u'\\', u"\\\\"_s);
}

QString AutoCreateScriptUtil::createList(const QStringList &lst, bool addSemiColon, bool protectSlash)
{
    QString result;
    result = u'[';
    bool wasFirst = true;
    for (QString str : lst) {
        if (protectSlash) {
            str = AutoCreateScriptUtil::protectSlash(std::move(str));
        }
        result += (wasFirst ? QString() : u","_s) + u" \"%1\""_s.arg(quoteStr(str, false));
        wasFirst = false;
    }
    result += QLatin1StringView(" ]");
    if (addSemiColon) {
        result += u';';
    }

    return result;
}

QStringList AutoCreateScriptUtil::createListFromString(QString str)
{
    QStringList lst;
    if (str.startsWith(u'[') && str.endsWith(QLatin1StringView("];"))) {
        str.remove(0, 1);
        str.remove(str.length() - 2, 2);
    } else if (str.startsWith(u'[') && str.endsWith(QLatin1StringView("]"))) {
        str.remove(0, 1);
        str.remove(str.length() - 1, 1);
    } else {
        return lst;
    }
    lst = str.split(u", "_s);
    QStringList resultLst;
    resultLst.reserve(lst.count());
    for (QString s : std::as_const(lst)) {
        s.remove(u'"');
        resultLst << s.trimmed();
    }
    lst = std::move(resultLst);
    return lst;
}

QString AutoCreateScriptUtil::createAddressList(const QString &str, bool addSemiColon)
{
    if (isList(str)) {
        return str;
    }
    return createList(str, u';', addSemiColon);
}

QString AutoCreateScriptUtil::negativeString(bool isNegative)
{
    return isNegative ? u"not "_s : QString();
}

QString AutoCreateScriptUtil::tagValueWithCondition(const QString &tag, bool notCondition)
{
    return (notCondition ? u"[NOT]"_s : QString()) + u':' + tag;
}

QString AutoCreateScriptUtil::tagValue(const QString &tag)
{
    return u':' + tag;
}

QString AutoCreateScriptUtil::strValue(QXmlStreamReader &element)
{
    if (element.readNextStartElement()) {
        const QStringView textElementTagName = element.name();
        if (textElementTagName == QLatin1StringView("str")) {
            return element.readElementText();
        } else {
            element.skipCurrentElement();
        }
    }
    return {};
}

QString AutoCreateScriptUtil::listValueToStr(QXmlStreamReader &element)
{
    const QStringList lst = AutoCreateScriptUtil::listValue(element);
    // Don't add semicolon
    return createList(lst, false, true);
}

QStringList AutoCreateScriptUtil::listValue(QXmlStreamReader &element)
{
    QStringList lst;
    while (element.readNextStartElement()) {
        const QStringView tagName = element.name();
        if (tagName == QLatin1StringView("str")) {
            lst << element.readElementText();
        } else {
            element.skipCurrentElement();
        }
    }
    return lst;
}

QString AutoCreateScriptUtil::readElement(QXmlStreamReader &element)
{
    QString result;
    QXmlStreamWriter writer(&result);
    writer.writeCurrentToken(element);
    int depth = 1;
    while (depth > 0 && !element.atEnd()) {
        element.readNext();
        if (element.isStartElement()) {
            ++depth;
        } else if (element.isEndElement()) {
            --depth;
        }
        writer.writeCurrentToken(element);
    }
    return result;
}

int AutoCreateScriptUtil::numberValue(QXmlStreamReader &element, const QString &name, QString &error)
{
    const QString str = element.readElementText();
    bool ok = false;
    const int number = str.toInt(&ok);
    if (!ok) {
        error += i18n("The number %1 is too big for \"%2\"", str, name) + u'\n';
        return std::numeric_limits<int>::max();
    }
    return number;
}

QString AutoCreateScriptUtil::fixListValue(const QString &valueStr)
{
    return isList(valueStr) ? valueStr : u"\"%1\""_s.arg(quoteStr(valueStr));
}

bool AutoCreateScriptUtil::isList(const QString &str)
{
    static const QRegularExpression reg(uR"(^\s*\[\s*"(?:[^"\\]|\\.)*+"(?:\s*,\s*"(?:[^"\\]|\\.)*+")*+\s*\]\s*$)"_s,
                                        QRegularExpression::DotMatchesEverythingOption);
    return reg.match(str).hasMatch();
}

QString AutoCreateScriptUtil::strToFieldText(const QString &str, QChar separator)
{
    const bool wouldBeSplit = !separator.isNull() && (str.contains(separator) || str != str.trimmed());
    return (wouldBeSplit || isList(str)) ? createList(QStringList{str}, false, true) : str;
}

void AutoCreateScriptUtil::comboboxItemNotFound(const QString &searchItem, const QString &name, QString &error)
{
    error += i18n("Cannot find item \"%1\" in widget \"%2\"", searchItem, name) + u'\n';
}

QString AutoCreateScriptUtil::createFullWhatsThis(const QString &help, const QString &href)
{
    if (href.isEmpty()) {
        return help;
    }
    const QString fullWhatsThis = QLatin1StringView("<qt>") + help + u"<br><a href=\'%1\'>%2</a></qt>"_s.arg(href, i18n("More information"));
    return fullWhatsThis;
}

QString AutoCreateScriptUtil::indentation()
{
    return u"    "_s;
}

KSieveUi::AbstractMoveImapFolderWidget *AutoCreateScriptUtil::createImapFolderWidget()
{
    KSieveUi::AbstractMoveImapFolderWidget *edit = nullptr;
    const KPluginMetaData editWidgetPlugin(u"pim6/libksieve/imapfoldercompletionplugin"_s);

    const auto result = KPluginFactory::instantiatePlugin<KSieveUi::AbstractMoveImapFolderWidget>(editWidgetPlugin);
    if (result) {
        edit = result.plugin;
    } else {
        edit = new KSieveUi::MoveImapFolderWidget;
    }
    return edit;
}

KSieveUi::AbstractSelectEmailLineEdit *AutoCreateScriptUtil::createSelectEmailsWidget()
{
    KSieveUi::AbstractSelectEmailLineEdit *edit = nullptr;
    const KPluginMetaData editWidgetPlugin(u"pim6/libksieve/emaillineeditplugin"_s);

    const auto result = KPluginFactory::instantiatePlugin<KSieveUi::AbstractSelectEmailLineEdit>(editWidgetPlugin);
    if (result) {
        edit = result.plugin;
    } else {
        edit = new AddressLineEdit;
    }
    return edit;
}

AbstractRegexpEditorLineEdit *AutoCreateScriptUtil::createRegexpEditorLineEdit(QWidget *parent)
{
    auto edit = new KSieveUi::RegexpEditorLineEdit(parent);
    return edit;
}

QString AutoCreateScriptUtil::generateConditionComment(const QString &comment)
{
    QString strComment;
    if (!comment.trimmed().isEmpty()) {
        const QList<QStringView> commentList = QStringView(comment).split(u'\n');
        for (const QStringView str : commentList) {
            if (str.isEmpty()) {
                strComment += u'\n';
            } else {
                if (!strComment.isEmpty()) {
                    strComment += u'\n';
                }
                strComment += QLatin1StringView(" #") + str;
            }
        }
    }
    return strComment;
}

QString AutoCreateScriptUtil::loadConditionComment(QString originalComment, const QString &comment)
{
    if (originalComment.isEmpty()) {
        originalComment = comment;
    } else {
        originalComment += u'\n' + comment;
    }
    return originalComment;
}

std::optional<QString> AutoCreateScriptUtil::ruleName(const QString &comment)
{
    const QStringView text = QStringView(comment).trimmed();
    if (text.contains(u'\n')) {
        return std::nullopt;
    }
    constexpr auto scriptName = "SCRIPTNAME:"_L1;
    if (text.startsWith(scriptName)) {
        return text.sliced(scriptName.size()).trimmed().toString();
    }
    constexpr auto rule = "rule:"_L1;
    if (text.startsWith(rule)) {
        const QStringView name = text.sliced(rule.size()).trimmed();
        if (name.startsWith(u'[') && name.endsWith(u']')) {
            return name.sliced(1).chopped(1).trimmed().toString();
        }
    }
    return std::nullopt;
}
