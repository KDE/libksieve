/*
    SPDX-FileCopyrightText: 2010 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
    SPDX-FileContributor: Volker Krause <volker.krause@kdab.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "response.h"

void KManageSieve::Response::clear()
{
    m_type = None;
    m_key.clear();
    m_value.clear();
    m_extra.clear();
    m_quantity = 0;
}

QByteArray KManageSieve::Response::action() const
{
    return m_key;
}

QByteArray KManageSieve::Response::extra() const
{
    return m_extra;
}

QByteArray KManageSieve::Response::key() const
{
    return m_key;
}

QByteArray KManageSieve::Response::value() const
{
    return m_value;
}

uint KManageSieve::Response::quantity() const
{
    return m_quantity;
}

KManageSieve::Response::Type KManageSieve::Response::type() const
{
    return m_type;
}

void KManageSieve::Response::setExtra(const QByteArray &extra)
{
    m_extra = extra;
}

static uint parseQuantity(const QByteArray &line, qsizetype start, bool *ok = nullptr)
{
    const auto end = line.indexOf('}', start + 1);
    if (end < 0) {
        if (ok) {
            *ok = false;
        }
        return 0;
    }
    auto size = line.sliced(start + 1, end - start - 1);
    if (size.endsWith('+')) {
        size.chop(1);
    }
    return size.toUInt(ok);
}

static qsizetype readQuotedString(const QByteArray &line, qsizetype start, QByteArray &value)
{
    for (auto index = start + 1; index < line.size(); ++index) {
        const auto character = line.at(index);
        if (character == '"') {
            return index + 1;
        }
        if (character == '\\' && index + 1 < line.size()) {
            value.append(line.at(++index));
        } else {
            value.append(character);
        }
    }
    return -1;
}

bool KManageSieve::Response::parseResponse(const QByteArray &line)
{
    clear();
    if (line.isEmpty()) {
        return false;
    }

    if (line.startsWith('{')) {
        m_type = Quantity;
        bool ok = false;
        m_quantity = parseQuantity(line, 0, &ok);
        return ok;
    }

    if (line.startsWith('"')) {
        m_type = KeyValuePair;
        const auto end = readQuotedString(line, 0, m_key);
        if (end < 0) {
            return false;
        }
        const auto remainder = line.sliced(end).trimmed();
        if (remainder.startsWith('"')) {
            return readQuotedString(remainder, 0, m_value) >= 0;
        }
        m_extra = remainder;
        return true;
    }

    m_type = Action;
    m_key = line;
    // A literal error message starts after the status and optional response code.
    const auto brace = line.lastIndexOf(" {");
    if (brace > 0 && line.endsWith('}') && !line.contains('"')) {
        m_quantity = parseQuantity(line, brace + 1);
    }
    return true;
}

KManageSieve::Response::Result KManageSieve::Response::operationResult() const
{
    if (m_type == Action) {
        const auto separator = m_key.indexOf(' ');
        const auto response = (separator < 0 ? m_key : m_key.first(separator)).toUpper();
        if (response == "OK") {
            return Ok;
        } else if (response == "NO") {
            return No;
        } else if (response == "BYE") {
            return Bye;
        }
    }
    return Other;
}

bool KManageSieve::Response::operationSuccessful() const
{
    return operationResult() == Ok;
}
