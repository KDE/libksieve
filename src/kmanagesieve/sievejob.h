/*  -*- c++ -*-
    sievejob.h

    SPDX-FileCopyrightText: 2002 Marc Mutz <mutz@kde.org>

    SPDX-License-Identifier: GPL-2.0-only
*/

#pragma once

#include "kmanagesieve_export.h"

#include <QStringList>

#include <KJob>

#include <chrono>
#include <memory>

class QUrl;

namespace KManageSieve
{
class Session;
class SessionUiProxy;

/*!
 * \brief A job to manage sieve scripts.
 *
 * This class provides functionality to manage sieve scripts
 * on an IMAP server.
 *
 * Scripts are identified by the URL returned by scriptUrl().
 */
class KMANAGESIEVE_EXPORT SieveJob : public QObject
{
    Q_OBJECT

public:
    /*!
     * Returns the URL of the script called \a name on the same server as \a url.
     */
    [[nodiscard]] static QUrl scriptUrl(const QUrl &url, const QString &name);

    /*!
     * Returns the name of the script identified by \a url.
     */
    [[nodiscard]] static QString scriptName(const QUrl &url);

    /*!
     * Stores a sieve script on an IMAP server.
     *
     * \a destination The sieve URL that describes the destination.
     * \a script The raw sieve script.
     * \a makeActive If true, the script will be marked as active.
     * \a wasActive If true, the script will be marked as inactive.
     */
    static SieveJob *put(const QUrl &destination, const QString &script, bool makeActive, bool wasActive);

    /*!
     * Gets a sieve script from an IMAP server.
     *
     * \a source The sieve URL that describes the source.
     */
    static SieveJob *get(const QUrl &source);

    /*!
     * Lists all available scripts at the given sieve \a url.
     */
    static SieveJob *list(const QUrl &url);

    /*!
     * Deletes the script with the given sieve \a url.
     */
    static SieveJob *del(const QUrl &url);

    /*!
     * Activates the script with the given sieve \a url.
     */
    static SieveJob *activate(const QUrl &url);

    /*!
     * Deactivates the script with the given sieve \a url.
     */
    static SieveJob *deactivate(const QUrl &url);

    /*!
     * Rename the script with the given sieve \a url and new name \a newName.
     * Not supported by all sieve server
     */
    static SieveJob *rename(const QUrl &url, const QString &newName);

    /*!
     * Check the script with the given sieve \a url.
     * Not supported by all sieve server
     */
    static SieveJob *check(const QUrl &url, const QString &script);

    /*!
     * Sets the \a proxy used by all the connections to interact with the user.
     *
     * Without a proxy, the connections that need a decision of the user fail.
     */
    static void setUiProxy(std::unique_ptr<SessionUiProxy> proxy);

    /*!
     * Sets how long to wait for a server that doesn't react before the jobs fail.
     *
     * The default is 30 seconds.
     */
    static void setTimeout(std::chrono::milliseconds timeout);

    /*!
     * Kills the sieve job. The connection is closed if the job was already running.
     */
    void kill(KJob::KillVerbosity verbosity = KJob::Quietly);

    /*!
     * Returns the sieve capabilities of the IMAP server.
     */
    [[nodiscard]] QStringList sieveCapabilities() const;

    /*!
     * Returns whether the requested sieve script exists on
     * the IMAP server.
     */
    [[nodiscard]] bool fileExists() const;

    /*!
     * A human-readable error message.
     */
    [[nodiscard]] QString errorString() const;

    /*!
     * Returns the warnings of the server about a script that was accepted.
     */
    [[nodiscard]] QString warningString() const;

Q_SIGNALS:
    /*!
     * This signal is emitted when a get job has finished.
     *
     * \a job The job that has finished
     * \a success Whether the job was successfully.
     * \a script The downloaded sieve script.
     * \a active Whether the script is active on the server.
     */
    void gotScript(KManageSieve::SieveJob *job, bool success, const QString &script, bool active);

    /*!
     * This signal is emitted when a list job has finished.
     *
     * \a job The job that has finished.
     * \a success Whether the job was successfully.
     * \a scriptList The list of script filenames on the server.
     * \a activeScript The filename of the active script, or an
     *                     empty string if no script is active.
     */
    void gotList(KManageSieve::SieveJob *job, bool success, const QStringList &scriptList, const QString &activeScript);

    /*!
     * This signal is emitted for all kind of jobs when they have finished.
     *
     * \a job The job that has finished.
     * \a success Whether the job was successfully.
     * \a script The script the action was about.
     * \a active The filename of the active script, or an
     * \a active Whether the script is active on the server.
     */
    void result(KManageSieve::SieveJob *job, bool success, const QString &script, bool active);

    /*!
     * This signal is emitted for each result entry of a list job.
     *
     * \a job The job the result belongs to.
     * \a filename The filename of the sieve script on the server.
     * \a active Whether the script is active on the server.
     */
    void item(KManageSieve::SieveJob *job, const QString &filename, bool active);

private:
    KMANAGESIEVE_NO_EXPORT void setErrorMessage(const QString &str);

    explicit SieveJob(QObject *parent = nullptr);
    ~SieveJob() override;

    class Private;
    Private *const d;
    friend class Session;
};
}
