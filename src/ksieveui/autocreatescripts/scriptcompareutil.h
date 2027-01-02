/*
   SPDX-FileCopyrightText: 2026-2027 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "ksieveui_private_export.h"

class QString;

namespace KSieveUi
{
namespace ScriptCompareUtil
{
/*!
 * Returns whether two scripts, given as the XML documents of KSieveCore::ParsingUtil::parseScript(), do the same thing.
 * Comments, layout and "require" are ignored.
 */
[[nodiscard]] KSIEVEUI_TESTS_EXPORT bool haveSameMeaning(const QString &doc, const QString &otherDoc);
/*!
 * Returns whether all the comments of \a doc are also in \a otherDoc, wherever they are.
 * The names of the rules are comments too, "SCRIPTNAME: a" is the same as "rule:[a]".
 */
[[nodiscard]] KSIEVEUI_TESTS_EXPORT bool hasAllComments(const QString &doc, const QString &otherDoc);
}
}
