/*
   SPDX-FileCopyrightText: 2013-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/
#include "sieveactiondeleteheader.h"

#include "autocreatescripts/autocreatescriptutil_p.h"
#include "autocreatescripts/commonwidgets/selectmatchtypecombobox.h"
#include "editor/sieveeditorutil.h"

#include <KLineEditEventHandler>
#include <KLocalizedString>
#include <QLineEdit>

#include "libksieveui_debug.h"
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QWidget>
#include <QXmlStreamReader>

using namespace KSieveUi;
using namespace Qt::Literals::StringLiterals;

SieveActionDeleteHeader::SieveActionDeleteHeader(SieveEditorGraphicalModeWidget *sieveGraphicalModeWidget, QObject *parent)
    : SieveActionAbstractEditHeader(sieveGraphicalModeWidget, u"deleteheader"_s, i18n("Delete header"), parent)
{
}

QWidget *SieveActionDeleteHeader::createParamWidget(QWidget *parent) const
{
    auto w = new QWidget(parent);
    auto grid = new QGridLayout;
    grid->setContentsMargins({});
    w->setLayout(grid);

    auto matchType = new SelectMatchTypeComboBox(mSieveGraphicalModeWidget);
    matchType->setObjectName(QLatin1StringView("matchtype"));
    connect(matchType, &SelectMatchTypeComboBox::valueChanged, this, &SieveActionDeleteHeader::valueChanged);
    grid->addWidget(matchType, 0, 0);

    auto lab = new QLabel(i18nc("@label:textbox", "header:"));
    grid->addWidget(lab, 0, 1);

    auto headerEdit = new QLineEdit;
    KLineEditEventHandler::catchReturnKey(headerEdit);
    headerEdit->setObjectName(QLatin1StringView("headeredit"));
    connect(headerEdit, &QLineEdit::textChanged, this, &SieveActionDeleteHeader::valueChanged);
    grid->addWidget(headerEdit, 0, 2);

    auto hasValue = new QCheckBox(i18nc("@option:check", "value:"));
    hasValue->setObjectName(QLatin1StringView("hasvalue"));
    hasValue->setToolTip(i18nc("@info:tooltip", "If unchecked, all the headers with this name are deleted, whatever their value."));
    hasValue->setChecked(true);
    connect(hasValue, &QCheckBox::toggled, this, &SieveActionDeleteHeader::valueChanged);
    grid->addWidget(hasValue, 1, 1);

    auto valueEdit = new QLineEdit;
    KLineEditEventHandler::catchReturnKey(valueEdit);
    valueEdit->setObjectName(QLatin1StringView("valueedit"));
    connect(valueEdit, &QLineEdit::textChanged, this, &SieveActionDeleteHeader::valueChanged);
    connect(hasValue, &QCheckBox::toggled, valueEdit, &QLineEdit::setEnabled);
    grid->addWidget(valueEdit, 1, 2);
    return w;
}

void SieveActionDeleteHeader::parseValue(QXmlStreamReader &element, QWidget *w, QString &error, bool isNegative)
{
    int index = 0;
    while (element.readNextStartElement()) {
        const QStringView tagName = element.name();
        if (tagName == QLatin1StringView("test")) {
            QString nameValue;
            if (element.attributes().hasAttribute(QLatin1StringView("name"))) {
                nameValue = element.attributes().value(QLatin1StringView("name")).toString();
            }
            const bool isNot = (nameValue == QLatin1StringView("not"));
            parseValue(element, w, error, isNot);
            element.skipCurrentElement();
            return;
        } else if (tagName == QLatin1StringView("tag")) {
            auto combo = w->findChild<SelectMatchTypeComboBox *>(u"matchtype"_s);
            combo->setCode(AutoCreateScriptUtil::tagValueWithCondition(element.readElementText(), isNegative), name(), error);
        } else if (tagName == QLatin1StringView("str")) {
            if (index == 0) {
                auto edit = w->findChild<QLineEdit *>(u"headeredit"_s);
                edit->setText(element.readElementText());
            } else if (index == 1) {
                auto value = w->findChild<QLineEdit *>(u"valueedit"_s);
                value->setText(element.readElementText());
                w->findChild<QCheckBox *>(u"hasvalue"_s)->setChecked(true);
            } else {
                tooManyArguments(tagName, index, 2, error);
                qCDebug(LIBKSIEVEUI_LOG) << " SieveActionAddHeader::setParamWidgetValue too many argument :" << index;
            }
            ++index;
        } else if (tagName == QLatin1StringView("crlf")) {
            element.skipCurrentElement();
            // nothing
        } else if (tagName == QLatin1StringView("comment")) {
            element.skipCurrentElement();
            // implement in the future ?
        } else {
            unknownTag(tagName, error);
            qCDebug(LIBKSIEVEUI_LOG) << "SieveActionAddHeader::setParamWidgetValue unknown tag " << tagName;
        }
    }
}

void SieveActionDeleteHeader::setParamWidgetValue(QXmlStreamReader &element, QWidget *w, QString &error)
{
    w->findChild<QCheckBox *>(u"hasvalue"_s)->setChecked(false);
    parseValue(element, w, error, false);
}

QString SieveActionDeleteHeader::code(QWidget *w) const
{
    const SelectMatchTypeComboBox *combo = w->findChild<SelectMatchTypeComboBox *>(u"matchtype"_s);
    bool isNegative = false;
    const QString matchTypeStr = combo->code(isNegative);

    const QLineEdit *edit = w->findChild<QLineEdit *>(u"headeredit"_s);
    const QString headerStr = edit->text();

    QString result =
        u"deleteheader %1 \"%2\""_s.arg((isNegative ? QLatin1StringView("not ") + matchTypeStr : matchTypeStr), AutoCreateScriptUtil::quoteStr(headerStr));
    if (w->findChild<QCheckBox *>(u"hasvalue"_s)->isChecked()) {
        const QLineEdit *value = w->findChild<QLineEdit *>(u"valueedit"_s);
        result += u" \"%1\""_s.arg(AutoCreateScriptUtil::quoteStr(value->text()));
    }
    return result + u';';
}

QString SieveActionDeleteHeader::help() const
{
    return i18n("By default, the deleteheader action deletes all occurrences of the named header field.");
}

QUrl SieveActionDeleteHeader::href() const
{
    return SieveEditorUtil::helpUrl(SieveEditorUtil::strToVariableName(name()));
}

QStringList SieveActionDeleteHeader::needRequires(QWidget *w) const
{
    const SelectMatchTypeComboBox *combo = w->findChild<SelectMatchTypeComboBox *>(u"matchtype"_s);
    return SieveActionAbstractEditHeader::needRequires(w) + combo->needRequires();
}

#include "moc_sieveactiondeleteheader.cpp"
