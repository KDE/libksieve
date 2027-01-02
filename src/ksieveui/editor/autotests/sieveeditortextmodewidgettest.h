/*
   SPDX-FileCopyrightText: 2026-2027 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <QObject>

class SieveEditorTextModeWidgetTest : public QObject
{
    Q_OBJECT
public:
    explicit SieveEditorTextModeWidgetTest(QObject *parent = nullptr);
    ~SieveEditorTextModeWidgetTest() override = default;
private Q_SLOTS:
    void shouldWarnBeforeEditingRule_data();
    void shouldWarnBeforeEditingRule();
    void shouldKeepRequiresWhenEditingRule_data();
    void shouldKeepRequiresWhenEditingRule();
};
