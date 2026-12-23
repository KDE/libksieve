// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include "ksieve_export.h"

#include <QByteArray>
#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>

namespace KSieve
{
/*!
 * \brief A single test on an incoming message.
 */
struct KSIEVE_EXPORT Condition {
    enum Field {
        Anywhere,
        From,
        Recipient,
        Subject,
        MailingList,
        Body,
        Header,
    };
    enum Match {
        Contains,
        DoesNotContain,
        Is,
        IsNot,
        /*! Compares with the wildcards * and ?. */
        Matches,
        DoesNotMatch,
        DomainIs,
        DomainIsNot,
    };

    Field field = Anywhere;
    Match match = Contains;
    /*! Only used by Header. */
    QString header;
    QString value;

    bool operator==(const Condition &) const = default;
};

/*!
 * \brief A top-level block of a Sieve script.
 *
 * Blocks which can't be expressed with conditions and actions are not editable and
 * only carry their source.
 */
struct KSIEVE_EXPORT Rule {
    QString name = {};
    bool editable = true;
    bool enabled = true;
    bool matchAll = true;
    /*! The rule applies to all messages if empty. */
    QList<Condition> conditions = {};

    bool markRead = false;
    bool flag = false;
    bool discard = false;
    bool continueProcessing = false;
    QString folder = {};
    /*! Whether to create the folder if it does not exist. */
    bool createFolder = false;
    /*! Address the message is forwarded to. */
    QString copyTo = {};
    /*! Whether forwarding also leaves the message in the mailbox. */
    bool keepCopy = true;

    /*! Text of the automatic reply, no reply is sent if empty. */
    QString replyMessage = {};
    QString replySubject = {};
    QStringList replyAddresses = {};
    /*! Minimum number of days between two replies to the same sender, 0 for the default of the server. */
    int replyDays = 0;
    /*!
     * First and last day of the automatic reply, in the time zone of the server. Null if unlimited,
     * only used by rules without conditions.
     */
    QDate startDate = {};
    QDate endDate = {};

    /*! Comments preceding the rule, without the name. */
    QByteArray comment = {};
    /*! Original code, empty once the rule was modified. */
    QByteArray source = {};

    [[nodiscard]] QStringList requiredExtensions() const;
    [[nodiscard]] QByteArray toSieve() const;
};

/*!
 * \brief A Sieve script split into rules.
 *
 * Rules are named with the "# rule:[name]" comments also used by Roundcube. Everything
 * that wasn't modified is written back verbatim.
 */
struct KSIEVE_EXPORT RuleScript {
    QByteArray header;
    QStringList extensions;
    QList<Rule> rules;
    QByteArray trailer;
    QString error;

    [[nodiscard]] static RuleScript fromString(const QString &text);
    [[nodiscard]] QString toString() const;
};
} // namespace KSieve
