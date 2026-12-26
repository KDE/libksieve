/*
   SPDX-FileCopyrightText: 2013-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/
#pragma once

#include "sievecondition.h"

namespace KSieveUi
{
class SieveConditionHasFlag : public SieveCondition
{
    Q_OBJECT
public:
    explicit SieveConditionHasFlag(SieveEditorGraphicalModeWidget *sieveGraphicalModeWidget, QObject *parent = nullptr);

    [[nodiscard]] QWidget *createParamWidget(QWidget *parent) const override;

    [[nodiscard]] QString code(QWidget *parent) const override;

    [[nodiscard]] QStringList needRequires(QWidget *parent) const override;

    [[nodiscard]] bool needCheckIfServerHasCapability() const override;

    [[nodiscard]] QString serverNeedsCapability() const override;

    [[nodiscard]] QString help() const override;

    void setParamWidgetValue(QXmlStreamReader &element, QWidget *parent, bool notCondition, QString &error) override;

    [[nodiscard]] bool hasNegation() const override;
    [[nodiscard]] QUrl href() const override;

private:
    bool hasVariableSupport = false;
};
}
