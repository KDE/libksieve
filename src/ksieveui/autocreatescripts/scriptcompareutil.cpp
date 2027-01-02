/*
   SPDX-FileCopyrightText: 2026-2027 Laurent Montel <montel@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "scriptcompareutil.h"

#include "autocreatescriptutil_p.h"

#include <QStringList>
#include <QXmlStreamReader>

#include <algorithm>
#include <iterator>
#include <vector>

using namespace Qt::Literals::StringLiterals;

namespace
{
struct Node {
    QString type;
    QString text;
    std::vector<Node> children;

    bool operator==(const Node &other) const = default;
};

bool isString(const Node &node)
{
    return node.type == "str"_L1 || node.type == "list"_L1;
}

bool hasStringParameter(const Node &tag)
{
    static const QStringList tags{
        u"addresses"_s,
        u"comparator"_s,
        u"content"_s,
        u"count"_s,
        u"fcc"_s,
        u"flags"_s,
        u"from"_s,
        u"handle"_s,
        u"headers"_s,
        u"importance"_s,
        u"message"_s,
        u"name"_s,
        u"options"_s,
        u"param"_s,
        u"subject"_s,
        u"value"_s,
    };
    return tags.contains(tag.text);
}

void addDefaultTag(std::vector<Node> &tags, const QStringList &alternatives, const QString &defaultTag)
{
    const bool found = std::ranges::any_of(tags, [&alternatives](const Node &tag) {
        return alternatives.contains(tag.text);
    });
    if (!found) {
        tags.push_back({u"tag"_s, defaultTag, {}});
    }
}

void addDefaultTags(const QString &command, std::vector<Node> &tags)
{
    static const QStringList commandsWithMatchType{
        u"address"_s,
        u"body"_s,
        u"currentdate"_s,
        u"date"_s,
        u"deleteheader"_s,
        u"envelope"_s,
        u"environment"_s,
        u"hasflag"_s,
        u"header"_s,
        u"metadata"_s,
        u"servermetadata"_s,
    };
    if (commandsWithMatchType.contains(command)) {
        addDefaultTag(tags, {u"is"_s, u"contains"_s, u"matches"_s, u"regex"_s, u"value"_s, u"count"_s}, u"is"_s);
    }
    if (command == "address"_L1 || command == "envelope"_L1) {
        addDefaultTag(tags, {u"all"_s, u"localpart"_s, u"domain"_s, u"user"_s, u"detail"_s}, u"all"_s);
    } else if (command == "body"_L1) {
        addDefaultTag(tags, {u"raw"_s, u"text"_s, u"content"_s}, u"raw"_s);
    } else if (command == "include"_L1) {
        addDefaultTag(tags, {u"personal"_s, u"global"_s}, u"personal"_s);
    }
}

// The tags of a command can be in any order, contrary to its other arguments
void sortArguments(Node &command)
{
    std::vector<Node> tags;
    std::vector<Node> others;
    for (Node &child : command.children) {
        const bool isParameter =
            !tags.empty() && others.empty() && tags.back().children.empty() && (child.type == "num"_L1 || (isString(child) && hasStringParameter(tags.back())));
        if (child.type == "tag"_L1) {
            tags.push_back(std::move(child));
        } else if (isParameter) {
            tags.back().children.push_back(std::move(child));
        } else {
            others.push_back(std::move(child));
        }
    }
    addDefaultTags(command.text, tags);
    std::ranges::stable_sort(tags, {}, &Node::text);
    command.children = std::move(tags);
    std::ranges::move(others, std::back_inserter(command.children));
}

std::vector<Node> readChildren(QXmlStreamReader &element);

Node readNode(QXmlStreamReader &element)
{
    Node node{element.name().toString(), {}, {}};
    if (node.type == "str"_L1 || node.type == "num"_L1) {
        node.text = element.readElementText();
        return node;
    } else if (node.type == "tag"_L1) {
        node.text = element.readElementText().toLower();
        return node;
    }
    node.text = element.attributes().value("name"_L1).toString().toLower();
    node.children = readChildren(element);

    const bool isTestList = node.type == "test"_L1 && (node.text == "allof"_L1 || node.text == "anyof"_L1);
    if (node.children.size() == 1 && (isTestList || node.type == "list"_L1)) {
        Node child = std::move(node.children.front());
        return child;
    }
    if (!node.text.isEmpty()) {
        sortArguments(node);
    }
    return node;
}

std::vector<Node> readChildren(QXmlStreamReader &element)
{
    std::vector<Node> children;
    while (element.readNextStartElement()) {
        const QStringView type = element.name();
        if (type == "crlf"_L1 || type == "comment"_L1 || element.attributes().value("name"_L1) == "require"_L1) {
            element.skipCurrentElement();
        } else if (type == "testlist"_L1) {
            std::ranges::move(readChildren(element), std::back_inserter(children));
        } else {
            children.push_back(readNode(element));
        }
    }
    return children;
}

std::vector<Node> readDocument(const QString &doc)
{
    QXmlStreamReader reader(doc);
    return reader.readNextStartElement() ? readChildren(reader) : std::vector<Node>();
}

QStringList readComments(const QString &doc)
{
    QStringList comments;
    QXmlStreamReader reader(doc);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() || reader.name() != "comment"_L1) {
            continue;
        }
        const QStringList lines = reader.readElementText().split(u'\n');
        for (const QString &line : lines) {
            QString comment = line.simplified();
            if (const auto name = KSieveUi::AutoCreateScriptUtil::ruleName(comment)) {
                comment = name->isEmpty() ? QString() : u"rule:[%1]"_s.arg(*name);
            }
            if (!comment.isEmpty()) {
                comments.append(comment);
            }
        }
    }
    return comments;
}
}

bool KSieveUi::ScriptCompareUtil::haveSameMeaning(const QString &doc, const QString &otherDoc)
{
    return readDocument(doc) == readDocument(otherDoc);
}

bool KSieveUi::ScriptCompareUtil::hasAllComments(const QString &doc, const QString &otherDoc)
{
    QStringList otherComments = readComments(otherDoc);
    const QStringList comments = readComments(doc);
    return std::ranges::all_of(comments, [&otherComments](const QString &comment) {
        return otherComments.removeOne(comment);
    });
}
