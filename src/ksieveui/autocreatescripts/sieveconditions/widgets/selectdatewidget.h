/*
   SPDX-FileCopyrightText: 2013-2026 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/
#pragma once

#include "ksieveui_private_export.h"
#include <QWidget>

class QComboBox;
class QLineEdit;
class QStackedWidget;
class KDateComboBox;
class KTimeComboBox;
namespace KSieveUi
{
class SieveDateSpinBox;
class KSIEVEUI_TESTS_EXPORT SelectDateWidget : public QWidget
{
    Q_OBJECT
public:
    enum DateType : uint8_t {
        Year = 0,
        Month,
        Day,
        Date,
        Julian,
        Hour,
        Minute,
        Second,
        Time,
        Iso8601,
        Std11,
        Zone,
        Weekday
    };
    explicit SelectDateWidget(QWidget *parent = nullptr);
    ~SelectDateWidget() override;

    [[nodiscard]] QString code() const;
    void setCode(const QString &type, const QString &value, const QString &name, QString &error);

Q_SIGNALS:
    void valueChanged();

private:
    KSIEVEUI_NO_EXPORT void slotDateTypeActivated(int);
    KSIEVEUI_NO_EXPORT SelectDateWidget::DateType dateTypeFromString(const QString &str);
    KSIEVEUI_NO_EXPORT void initialize();
    KSIEVEUI_NO_EXPORT QString dateType(DateType type) const;
    KSIEVEUI_NO_EXPORT QString dateValue() const;
    QComboBox *mDateType = nullptr;
    QLineEdit *mDateLineEdit = nullptr;
    SieveDateSpinBox *mDateValue = nullptr;
    KDateComboBox *mDateEdit = nullptr;
    KTimeComboBox *mTimeEdit = nullptr;
    QStackedWidget *mStackWidget = nullptr;
};
}
Q_DECLARE_METATYPE(KSieveUi::SelectDateWidget::DateType)
