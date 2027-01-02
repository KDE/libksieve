/*
  SPDX-FileCopyrightText: 2016-2027 Laurent Montel <montel@kde.org>

  SPDX-License-Identifier: GPL-2.0-only
*/

#pragma once

#include <QObject>

class CheckScriptJobTest : public QObject
{
    Q_OBJECT
public:
    explicit CheckScriptJobTest(QObject *parent = nullptr);
    ~CheckScriptJobTest() override;

private Q_SLOTS:
    void initTestCase();
    void canBeStarted();
    void shouldOnlyCheckScript_data();
    void shouldOnlyCheckScript();
};
