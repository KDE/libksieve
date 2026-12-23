// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "sessionuiproxy.h"

using namespace KManageSieve;

SessionUiProxy::SessionUiProxy() = default;

SessionUiProxy::~SessionUiProxy() = default;

bool SessionUiProxy::ignoreSslErrors(const QSslSocket *socket)
{
    Q_UNUSED(socket)
    return false;
}

bool SessionUiProxy::startTlsNonetheless(const QString &host)
{
    Q_UNUSED(host)
    return false;
}

bool SessionUiProxy::requestCredentials(const QString &host, QString &username, QString &password)
{
    Q_UNUSED(host)
    Q_UNUSED(username)
    Q_UNUSED(password)
    return false;
}

void SessionUiProxy::showError(const QString &host, const QString &message)
{
    Q_UNUSED(host)
    Q_UNUSED(message)
}
