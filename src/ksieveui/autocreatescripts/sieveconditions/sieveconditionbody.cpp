/*
   SPDX-FileCopyrightText: 2013-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/
#include "sieveconditionbody.h"

#include "autocreatescripts/autocreatescriptutil_p.h"
#include "autocreatescripts/commonwidgets/selectmatchtypecombobox.h"
#include "editor/sieveeditorutil.h"
#include "widgets/abstractregexpeditorlineedit.h"
#include "widgets/selectbodytypewidget.h"

#include <KLocalizedString>

#include "libksieveui_debug.h"
#include <QHBoxLayout>
#include <QWidget>
#include <QXmlStreamReader>

using namespace Qt::Literals::StringLiterals;
using namespace KSieveUi;
SieveConditionBody::SieveConditionBody(SieveEditorGraphicalModeWidget *sieveGraphicalModeWidget, QObject *parent)
    : SieveCondition(sieveGraphicalModeWidget, u"body"_s, i18n("Body"), parent)
{
}

QWidget *SieveConditionBody::createParamWidget(QWidget *parent) const
{
    auto w = new QWidget(parent);
    auto lay = new QHBoxLayout;
    lay->setContentsMargins({});
    w->setLayout(lay);

    auto bodyType = new SelectBodyTypeWidget;
    bodyType->setObjectName(QLatin1StringView("bodytype"));
    connect(bodyType, &SelectBodyTypeWidget::valueChanged, this, &SieveConditionBody::valueChanged);
    lay->addWidget(bodyType);

    auto matchType = new SelectMatchTypeComboBox(mSieveGraphicalModeWidget);
    lay->addWidget(matchType);
    matchType->setObjectName(QLatin1StringView("matchtype"));
    connect(matchType, &SelectMatchTypeComboBox::valueChanged, this, &SieveConditionBody::valueChanged);

    AbstractRegexpEditorLineEdit *edit = AutoCreateScriptUtil::createRegexpEditorLineEdit();
    connect(edit, &AbstractRegexpEditorLineEdit::textChanged, this, &SieveConditionBody::valueChanged);
    connect(matchType, &SelectMatchTypeComboBox::switchToRegexp, edit, &AbstractRegexpEditorLineEdit::switchToRegexpEditorLineEdit);
    edit->setClearButtonEnabled(true);
    lay->addWidget(edit);
    edit->setObjectName(QLatin1StringView("edit"));

    return w;
}

QString SieveConditionBody::code(QWidget *w) const
{
    const SelectBodyTypeWidget *bodyType = w->findChild<SelectBodyTypeWidget *>(u"bodytype"_s);
    const QString bodyValue = bodyType->code();
    const SelectMatchTypeComboBox *matchType = w->findChild<SelectMatchTypeComboBox *>(u"matchtype"_s);
    bool isNegative = false;
    const QString matchValue = matchType->code(isNegative);

    const AbstractRegexpEditorLineEdit *edit = w->findChild<AbstractRegexpEditorLineEdit *>(u"edit"_s);
    const QString editValue = AutoCreateScriptUtil::createAddressList(edit->code().trimmed(), false);
    return AutoCreateScriptUtil::negativeString(isNegative) + u"body %1 %2 %3"_s.arg(bodyValue, matchValue, editValue)
        + AutoCreateScriptUtil::generateConditionComment(comment());
}

QStringList SieveConditionBody::needRequires(QWidget *w) const
{
    const SelectMatchTypeComboBox *matchType = w->findChild<SelectMatchTypeComboBox *>(u"matchtype"_s);

    return QStringList() << u"body"_s << matchType->needRequires();
}

bool SieveConditionBody::needCheckIfServerHasCapability() const
{
    return true;
}

QString SieveConditionBody::serverNeedsCapability() const
{
    return u"body"_s;
}

QString SieveConditionBody::help() const
{
    return i18n(
        "The body test matches content in the body of an email message, that is, anything following the first empty line after the header.  (The empty line "
        "itself, if present, is not considered to be part of the body.)");
}

bool SieveConditionBody::hasNegation() const
{
    return true;
}

void SieveConditionBody::setParamWidgetValue(QXmlStreamReader &element, QWidget *w, bool notCondition, QString &error)
{
    // Both tags are optional and can be in any order
    QString bodyTypeTag;
    QString matchTypeTag;
    QString content;
    QString keys;
    bool waitingForContent = false;
    int numberOfKeys = 0;
    QString commentStr;
    while (element.readNextStartElement()) {
        const QStringView tagName = element.name();
        if (tagName == QLatin1StringView("tag")) {
            const QString tagValue = element.readElementText();
            const bool isBodyType = tagValue == QLatin1StringView("raw") || tagValue == QLatin1StringView("content") || tagValue == QLatin1StringView("text");
            QString &tag = isBodyType ? bodyTypeTag : matchTypeTag;
            if (tag.isEmpty()) {
                tag = tagValue;
                if (isBodyType) {
                    waitingForContent = (tagValue == QLatin1StringView("content"));
                }
            } else {
                tooManyArguments(tagName, 2, 1, error);
                qCDebug(LIBKSIEVEUI_LOG) << " SieveConditionBody::setParamWidgetValue too many argument " << tagValue;
            }
        } else if (tagName == QLatin1StringView("str") && waitingForContent) {
            content = element.readElementText();
            waitingForContent = false;
        } else if (tagName == QLatin1StringView("list") && waitingForContent) {
            unknownTag(tagName, error);
            element.skipCurrentElement();
            waitingForContent = false;
        } else if (tagName == QLatin1StringView("str") || tagName == QLatin1StringView("list")) {
            if (++numberOfKeys > 1) {
                tooManyArguments(tagName, numberOfKeys, 1, error);
            }
            keys = (tagName == QLatin1StringView("list")) ? AutoCreateScriptUtil::listValueToStr(element)
                                                          : AutoCreateScriptUtil::strToFieldText(element.readElementText(), u';');
        } else if (tagName == QLatin1StringView("crlf")) {
            element.skipCurrentElement();
            // nothing
        } else if (tagName == QLatin1StringView("comment")) {
            commentStr = AutoCreateScriptUtil::loadConditionComment(commentStr, element.readElementText());
        } else {
            unknownTag(tagName, error);
            qCDebug(LIBKSIEVEUI_LOG) << " SieveConditionBody::setParamWidgetValue unknown tagName " << tagName;
            element.skipCurrentElement();
        }
    }
    if (!commentStr.isEmpty()) {
        setComment(commentStr);
    }
    if (!bodyTypeTag.isEmpty()) {
        auto bodyType = w->findChild<SelectBodyTypeWidget *>(u"bodytype"_s);
        bodyType->setCode(AutoCreateScriptUtil::tagValue(bodyTypeTag), content, name(), error);
    }
    if (matchTypeTag.isEmpty()) {
        matchTypeTag = u"is"_s;
    }
    auto matchType = w->findChild<SelectMatchTypeComboBox *>(u"matchtype"_s);
    matchType->setCode(AutoCreateScriptUtil::tagValueWithCondition(matchTypeTag, notCondition), name(), error);
    auto edit = w->findChild<AbstractRegexpEditorLineEdit *>(u"edit"_s);
    edit->setCode(keys);
}

QUrl SieveConditionBody::href() const
{
    return SieveEditorUtil::helpUrl(SieveEditorUtil::strToVariableName(name()));
}

#include "moc_sieveconditionbody.cpp"
