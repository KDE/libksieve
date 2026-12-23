// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include "kmanagesieve_export.h"

#include <QString>

class QSslSocket;

namespace KManageSieve
{
/*!
 * \class KManageSieve::SessionUiProxy
 * \inmodule KManageSieve
 * \inheaderfile KManageSieve/SessionUiProxy
 *
 * \brief Lets the connections to the servers interact with the user.
 *
 * All the methods are called in the main thread. The default implementations
 * reject everything. KSieveUi installs a proxy that shows dialogs.
 *
 * \sa SieveJob::setUiProxy()
 */
class KMANAGESIEVE_EXPORT SessionUiProxy
{
public:
    SessionUiProxy();
    virtual ~SessionUiProxy();

    /*!
     * Returns whether to use the connection of \a socket despite its TLS handshake errors.
     *
     * The thread of the socket is blocked meanwhile, so the socket can be read safely.
     */
    [[nodiscard]] virtual bool ignoreSslErrors(const QSslSocket *socket);

    /*!
     * Returns whether to try TLS although \a host doesn't advertise it.
     */
    [[nodiscard]] virtual bool startTlsNonetheless(const QString &host);

    /*!
     * Asks for the missing credentials for \a host. \a username and \a password contain
     * the known values.
     *
     * Returns false to cancel.
     */
    [[nodiscard]] virtual bool requestCredentials(const QString &host, QString &username, QString &password);

    /*!
     * Shows an error of \a host that happened while no job was running.
     */
    virtual void showError(const QString &host, const QString &message);

private:
    Q_DISABLE_COPY_MOVE(SessionUiProxy)
};
}
