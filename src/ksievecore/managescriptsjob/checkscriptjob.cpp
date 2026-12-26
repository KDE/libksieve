/*
  SPDX-FileCopyrightText: 2016-2026 Laurent Montel <montel@kde.org>

  SPDX-License-Identifier: GPL-2.0-only
*/

#include "checkscriptjob.h"
#include <KLocalizedString>

#include "sievejob.h"

using namespace KSieveCore;

class KSieveCore::CheckScriptJobPrivate
{
public:
    QUrl mUrl;
    QString mCurrentScript;
};

CheckScriptJob::CheckScriptJob(QObject *parent)
    : QObject(parent)
    , d(new CheckScriptJobPrivate)
{
}

CheckScriptJob::~CheckScriptJob() = default;

void CheckScriptJob::setOriginalScript([[maybe_unused]] const QString &script)
{
}

void CheckScriptJob::setCurrentScript(const QString &script)
{
    d->mCurrentScript = script;
}

void CheckScriptJob::setUrl(const QUrl &url)
{
    d->mUrl = url;
}

void CheckScriptJob::setIsActive([[maybe_unused]] bool active)
{
}

void CheckScriptJob::start()
{
    if (canStart()) {
        KManageSieve::SieveJob *job = KManageSieve::SieveJob::check(d->mUrl, d->mCurrentScript);
        connect(job, &KManageSieve::SieveJob::result, this, &CheckScriptJob::slotCheckResult);
    } else {
        deleteLater();
    }
}

void CheckScriptJob::slotCheckResult(KManageSieve::SieveJob *job, bool success)
{
    if (success) {
        Q_EMIT finished(i18n("No errors found."), true);
    } else {
        const QString errorMsg = job->errorString();
        Q_EMIT finished(errorMsg.isEmpty() ? i18n("An unknown error was encountered.") : errorMsg, false);
    }
    deleteLater();
}

bool CheckScriptJob::canStart() const
{
    return d->mUrl.isValid() && !d->mCurrentScript.isEmpty();
}

#include "moc_checkscriptjob.cpp"
