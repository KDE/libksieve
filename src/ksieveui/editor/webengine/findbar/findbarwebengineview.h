/* SPDX-FileCopyrightText: 2016-2026 Laurent Montel <montel@kde.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include "findbarbase.h"
#include "ksieveui_private_export.h"
#include <memory>

class QWebEngineView;

namespace KSieveUi
{
class FindBarWebEngineViewPrivate;
/*!
 * \class KSieveUi::FindBarWebEngineView
 * \inmodule KSieveUi
 * \inheaderfile findbarwebengineview.h
 *
 * \brief The FindBarWebEngineView class
 * \author Laurent Montel <montel@kde.org>
 */
class KSIEVEUI_TESTS_EXPORT FindBarWebEngineView : public FindBarBase
{
    Q_OBJECT
public:
    /*!
     * Constructs a FindBarWebEngineView with the given web engine view and parent widget.
     * \param view The QWebEngineView to search in.
     * \param parent The parent widget.
     */
    explicit FindBarWebEngineView(QWebEngineView *view, QWidget *parent = nullptr);
    /*!
     * Destroys the FindBarWebEngineView.
     */
    ~FindBarWebEngineView() override;

private:
    KSIEVEUI_NO_EXPORT void clearSelections() override;
    KSIEVEUI_NO_EXPORT void searchText(bool backward, bool isAutoSearch) override;
    KSIEVEUI_NO_EXPORT void updateSensitivity(bool sensitivity) override;

private:
    std::unique_ptr<FindBarWebEngineViewPrivate> const d;
};
}
