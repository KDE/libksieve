// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include <KIO/SslUi>
#include <KManageSieve/SieveJob>
#include <KSslErrorUiData>

#include <QCoreApplication>
#include <QSslSocket>

static void installSslErrorHandler()
{
    KManageSieve::SieveJob::setSslErrorHandler([](const QSslSocket *socket) {
        return KIO::SslUi::askIgnoreSslErrors(KSslErrorUiData(socket));
    });
}
Q_COREAPP_STARTUP_FUNCTION(installSslErrorHandler)
