// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include <KManageSieve/SessionUiProxy>
#include <KManageSieve/SieveJob>

#include <KAuthorized>
#include <KIO/SslUi>
#include <KLocalizedString>
#include <KMessageBox>
#include <KPasswordDialog>
#include <KSslErrorUiData>

#include <QCoreApplication>
#include <QPointer>
#include <QSslSocket>

using namespace Qt::Literals::StringLiterals;

namespace
{
class DialogUiProxy : public KManageSieve::SessionUiProxy
{
public:
    bool ignoreSslErrors(const QSslSocket *socket) override
    {
        return KIO::SslUi::askIgnoreSslErrors(KSslErrorUiData(socket));
    }

    bool startTlsNonetheless(const QString &host) override
    {
        return KMessageBox::warningContinueCancel(nullptr,
                                                  i18n("TLS encryption was requested, but your Sieve server does not advertise TLS in its capabilities.\n"
                                                       "You can choose to try to initiate TLS negotiations nonetheless, or cancel the operation."),
                                                  i18nc("@title:window", "Sieve Server Does Not Advertise TLS"),
                                                  KGuiItem(i18nc("@action:button", "&Start TLS nonetheless")),
                                                  KStandardGuiItem::cancel(),
                                                  u"ask_starttls_%1"_s.arg(host))
            == KMessageBox::Continue;
    }

    bool requestCredentials(const QString &host, QString &username, QString &password) override
    {
        QPointer<KPasswordDialog> dialog = new KPasswordDialog(nullptr, KPasswordDialog::ShowUsernameLine | KPasswordDialog::ShowKeepPassword);
        dialog->setRevealPasswordMode(KAuthorized::authorize(u"lineedit_reveal_password"_s) ? KPassword::RevealMode::OnlyNew : KPassword::RevealMode::Never);
        dialog->setUsername(username);
        dialog->setPassword(password);
        dialog->setKeepPassword(true);
        dialog->setWindowTitle(i18nc("@title:window", "Sieve Authentication Details"));
        dialog->addCommentLine(QString(),
                               i18n("Please enter your authentication details for your sieve account \"%1\""
                                    " (usually the same as your email password):",
                                    host));
        const bool accepted = dialog->exec() && dialog;
        if (accepted) {
            username = dialog->username();
            password = dialog->password();
        }
        delete dialog;
        return accepted;
    }

    void showError(const QString &host, const QString &message) override
    {
        KMessageBox::error(nullptr, i18n("The Sieve server on %1 has reported an error:\n%2", host, message), i18nc("@title:window", "Sieve Manager"));
    }
};
}

static void installUiProxy()
{
    KManageSieve::SieveJob::setUiProxy(std::make_unique<DialogUiProxy>());
}
Q_COREAPP_STARTUP_FUNCTION(installUiProxy)
