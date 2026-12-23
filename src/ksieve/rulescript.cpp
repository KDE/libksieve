// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "rulescript.h"

#include "error.h"
#include "parser.h"
#include "scriptbuilder.h"

#include <KLocalizedString>

#include <algorithm>
#include <optional>
#include <utility>

using namespace KSieve;
using namespace Qt::Literals::StringLiterals;

namespace
{
struct Argument {
    enum Type {
        Tag,
        Number,
        Strings,
    };
    Type type;
    QStringList values;
};

struct Node {
    QString identifier;
    int begin = 0;
    int end = 0;
    QList<Argument> arguments = {};
    QStringList comments = {};
    QList<Node> tests = {};
    QList<Node> block = {};
};

class TreeBuilder : public ScriptBuilder
{
public:
    TreeBuilder(const Parser &parser, const QByteArray &source)
        : m_parser(parser)
        , m_source(source)
    {
    }

    QList<Node> commands;

    void taggedArgument(const QString &tag) override
    {
        m_stack.last().arguments.append({Argument::Tag, {tag.toLower()}});
    }
    void stringArgument(const QString &string, bool, const QString &) override
    {
        m_stack.last().arguments.append({Argument::Strings, {string}});
    }
    void numberArgument(unsigned long number, char) override
    {
        m_stack.last().arguments.append({Argument::Number, {QString::number(number)}});
    }
    void stringListArgumentStart() override
    {
        m_stack.last().arguments.append(Argument{Argument::Strings, {}});
    }
    void stringListEntry(const QString &string, bool, const QString &) override
    {
        m_stack.last().arguments.last().values.append(string);
    }
    void stringListArgumentEnd() override
    {
    }
    void commandStart(const QString &identifier, int) override
    {
        m_stack.append(Node{.identifier = identifier.toLower(), .begin = m_parser.offset() - int(identifier.size())});
    }
    void commandEnd(int) override
    {
        auto node = m_stack.takeLast();
        node.end = m_parser.offset();
        (m_stack.isEmpty() ? commands : m_stack.last().block).append(std::move(node));
    }
    void testStart(const QString &identifier) override
    {
        m_stack.append(Node{.identifier = identifier.toLower()});
    }
    void testEnd() override
    {
        auto node = m_stack.takeLast();
        m_stack.last().tests.append(std::move(node));
    }
    void hashComment(const QString &comment) override
    {
        if (m_stack.isEmpty()) {
            return;
        }
        // KSieve replaces < and > in comments, so read the original text.
        auto end = m_parser.offset();
        if (end > 0 && m_source[end - 1] == '\n') {
            --end;
        }
        if (end > 0 && m_source[end - 1] == '\r') {
            --end;
        }
        const auto length = comment.toUtf8().size();
        m_stack.last().comments.append(QString::fromUtf8(m_source.sliced(end - length, length)));
    }
    void bracketComment(const QString &comment) override
    {
        if (!m_stack.isEmpty()) {
            m_stack.last().comments.append(comment);
        }
    }
    void testListStart() override
    {
    }
    void testListEnd() override
    {
    }
    void blockStart(int) override
    {
    }
    void blockEnd(int) override
    {
    }
    void lineFeed() override
    {
    }
    void error(const Error &) override
    {
    }
    void finished() override
    {
    }

private:
    const Parser &m_parser;
    const QByteArray &m_source;
    QList<Node> m_stack;
};

struct Tree {
    QList<Node> commands;
    QString error;
};

Tree parseTree(const QByteArray &script)
{
    if (script.isEmpty()) {
        return {};
    }
    Parser parser(script.cbegin(), script.cend());
    TreeBuilder builder(parser, script);
    parser.setScriptBuilder(&builder);
    if (!parser.parse()) {
        const auto error = parser.error();
        return {{}, i18nc("@info", "Line %1: %2", error.line() + 1, error.asString())};
    }
    return {std::move(builder.commands), {}};
}

qsizetype commentCount(const Node &node)
{
    auto count = node.comments.size();
    for (const auto &child : node.tests) {
        count += commentCount(child);
    }
    for (const auto &child : node.block) {
        count += commentCount(child);
    }
    return count;
}

const QStringList anywhereHeaders = {u"from"_s, u"to"_s, u"cc"_s, u"bcc"_s, u"subject"_s};
const QStringList recipientHeaders = {u"to"_s, u"cc"_s};

bool sameHeaders(QStringList left, QStringList right)
{
    for (auto &header : left) {
        header = header.toLower();
    }
    left.sort();
    right.sort();
    return left == right;
}

QByteArray quoted(QString string)
{
    string.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s);
    return '"' + string.toUtf8() + '"';
}

QByteArray quoted(const QStringList &strings)
{
    if (strings.size() == 1) {
        return quoted(strings.first());
    }
    QByteArrayList result;
    for (const auto &string : strings) {
        result.append(quoted(string));
    }
    return '[' + result.join(", ") + ']';
}

/// Returns the values of \a node if it has exactly the given \a tags followed by \a count string arguments.
std::optional<QList<QStringList>> stringArguments(const Node &node, const QStringList &tags, qsizetype count)
{
    if (!node.tests.isEmpty() || !node.block.isEmpty() || node.arguments.size() != tags.size() + count) {
        return std::nullopt;
    }
    QStringList foundTags;
    QList<QStringList> strings;
    for (const auto &argument : node.arguments) {
        if (argument.type == Argument::Tag && strings.isEmpty()) {
            foundTags.append(argument.values);
        } else if (argument.type == Argument::Strings) {
            strings.append(argument.values);
        } else {
            return std::nullopt;
        }
    }
    foundTags.sort();
    auto expectedTags = tags;
    expectedTags.sort();
    if (foundTags != expectedTags || strings.size() != count) {
        return std::nullopt;
    }
    return strings;
}

struct TestArguments {
    QStringList tags;
    QList<QStringList> strings;
};

/// Returns the arguments of a test, with the default tags made explicit.
std::optional<TestArguments> testArguments(const Node &node)
{
    if (!node.tests.isEmpty()) {
        return std::nullopt;
    }
    TestArguments result;
    for (const auto &argument : node.arguments) {
        if (argument.type == Argument::Tag && result.strings.isEmpty()) {
            result.tags.append(argument.values);
        } else if (argument.type == Argument::Strings) {
            result.strings.append(argument.values);
        } else {
            return std::nullopt;
        }
    }
    if (node.identifier == "address"_L1) {
        result.tags.removeAll(u"all"_s);
    }
    if (std::ranges::all_of(result.tags, [](const QString &tag) {
            return tag == "domain"_L1 || tag == "text"_L1;
        })) {
        result.tags.append(u"is"_s);
    }
    result.tags.sort();
    return result;
}

std::optional<Condition::Match> matchFromTag(const QString &tag)
{
    if (tag == "contains"_L1) {
        return Condition::Contains;
    }
    if (tag == "is"_L1) {
        return Condition::Is;
    }
    if (tag == "matches"_L1) {
        return Condition::Matches;
    }
    return std::nullopt;
}

std::optional<Condition> parseHeaderCondition(const Node &node)
{
    const auto arguments = testArguments(node);
    if (!arguments || arguments->strings.size() != 2 || arguments->strings[0].isEmpty() || arguments->strings[1].size() != 1) {
        return std::nullopt;
    }
    const auto &headers = arguments->strings[0];
    Condition condition;
    condition.value = arguments->strings[1].first();
    if (sameHeaders(headers, {u"from"_s})) {
        condition.field = Condition::From;
    } else if (sameHeaders(headers, recipientHeaders)) {
        condition.field = Condition::Recipient;
    } else if (sameHeaders(headers, {u"subject"_s})) {
        condition.field = Condition::Subject;
    } else if (sameHeaders(headers, {u"list-id"_s})) {
        condition.field = Condition::MailingList;
    } else if (headers.size() == 1) {
        condition.field = Condition::Header;
        condition.header = headers.first();
    } else {
        return std::nullopt;
    }

    const bool address = node.identifier == "address"_L1;
    const bool sender = condition.field == Condition::From || condition.field == Condition::Recipient;
    const auto match = arguments->tags.size() == 1 ? matchFromTag(arguments->tags.first()) : std::nullopt;
    if (match && address == (sender && match == Condition::Is)) {
        condition.match = *match;
    } else if (arguments->tags == QStringList{u"domain"_s, u"is"_s} && address && (sender || condition.field == Condition::Header)) {
        condition.match = Condition::DomainIs;
    } else {
        return std::nullopt;
    }
    return condition;
}

std::optional<Condition> parseBodyCondition(const Node &node)
{
    const auto arguments = testArguments(node);
    if (!arguments || arguments->strings.size() != 1 || arguments->strings[0].size() != 1) {
        return std::nullopt;
    }
    Condition condition;
    condition.field = Condition::Body;
    condition.value = arguments->strings[0].first();
    auto tags = arguments->tags;
    const auto match = tags.removeOne(u"text"_s) && tags.size() == 1 ? matchFromTag(tags.first()) : std::nullopt;
    if (!match) {
        return std::nullopt;
    }
    condition.match = *match;
    return condition;
}

std::optional<Condition> parseAnywhereCondition(const Node &node)
{
    if (!node.arguments.isEmpty() || node.tests.size() != 2 || node.tests.first().identifier != "header"_L1 || node.tests.last().identifier != "body"_L1) {
        return std::nullopt;
    }
    const auto headers = testArguments(node.tests.first());
    auto condition = parseBodyCondition(node.tests.last());
    if (!condition || !headers || headers->strings.size() != 2 || !sameHeaders(headers->strings[0], anywhereHeaders)
        || headers->strings[1] != QStringList{condition->value} || headers->tags.size() != 1 || matchFromTag(headers->tags.first()) != condition->match) {
        return std::nullopt;
    }
    condition->field = Condition::Anywhere;
    return condition;
}

std::optional<Condition> parseCondition(const Node &node)
{
    if (node.identifier == "header"_L1 || node.identifier == "address"_L1) {
        return parseHeaderCondition(node);
    }
    if (node.identifier == "body"_L1) {
        return parseBodyCondition(node);
    }
    if (node.identifier == "anyof"_L1) {
        return parseAnywhereCondition(node);
    }
    if (node.identifier != "not"_L1 || !node.arguments.isEmpty() || node.tests.size() != 1) {
        return std::nullopt;
    }
    auto condition = parseCondition(node.tests.first());
    if (!condition) {
        return std::nullopt;
    }
    switch (condition->match) {
    case Condition::Contains:
        condition->match = Condition::DoesNotContain;
        return condition;
    case Condition::Is:
        condition->match = Condition::IsNot;
        return condition;
    case Condition::Matches:
        condition->match = Condition::DoesNotMatch;
        return condition;
    case Condition::DomainIs:
        condition->match = Condition::DomainIsNot;
        return condition;
    default:
        return std::nullopt;
    }
}

bool parseReply(const Node &command, Rule &rule)
{
    if (!command.tests.isEmpty() || !command.block.isEmpty() || command.arguments.size() % 2 == 0) {
        return false;
    }
    for (qsizetype i = 0; i + 1 < command.arguments.size(); i += 2) {
        const auto &tag = command.arguments[i];
        const auto &value = command.arguments[i + 1];
        if (tag.type != Argument::Tag) {
            return false;
        }
        const auto name = tag.values.first();
        if (name == "days"_L1 && value.type == Argument::Number) {
            bool ok = false;
            rule.replyDays = value.values.first().toInt(&ok);
            if (!ok || rule.replyDays == 0) {
                return false;
            }
        } else if (name == "subject"_L1 && value.type == Argument::Strings && value.values.size() == 1) {
            rule.replySubject = value.values.first();
        } else if (name == "addresses"_L1 && value.type == Argument::Strings) {
            rule.replyAddresses = value.values;
        } else {
            return false;
        }
    }
    const auto &message = command.arguments.last();
    if (message.type != Argument::Strings || message.values.size() != 1) {
        return false;
    }
    rule.replyMessage = message.values.first();
    return !rule.replyMessage.isEmpty();
}

bool parseDate(const Node &test, Rule &rule)
{
    const auto arguments = test.identifier == "currentdate"_L1 ? testArguments(test) : std::nullopt;
    if (!arguments || arguments->tags != QStringList{u"value"_s} || arguments->strings.size() != 3
        || std::ranges::any_of(arguments->strings, [](const QStringList &values) {
               return values.size() != 1;
           })) {
        return false;
    }
    const auto comparison = arguments->strings[0].first().toLower();
    const auto date = QDate::fromString(arguments->strings[2].first(), u"yyyy-MM-dd"_s);
    if (arguments->strings[1].first().compare("date"_L1, Qt::CaseInsensitive) != 0 || !date.isValid()) {
        return false;
    }
    if (comparison == "ge"_L1 && rule.startDate.isNull()) {
        rule.startDate = date;
        return true;
    }
    if (comparison == "le"_L1 && rule.endDate.isNull()) {
        rule.endDate = date;
        return true;
    }
    return false;
}

bool parseTests(const Node &test, Rule &rule)
{
    if (test.identifier == "true"_L1) {
        return test.arguments.isEmpty() && test.tests.isEmpty();
    }
    if (test.identifier == "currentdate"_L1) {
        return parseDate(test, rule);
    }
    if (test.identifier == "allof"_L1 && test.arguments.isEmpty() && !test.tests.isEmpty() && test.tests.first().identifier == "currentdate"_L1) {
        return std::ranges::all_of(test.tests, [&rule](const Node &child) {
            return parseDate(child, rule);
        });
    }
    if (const auto condition = parseCondition(test)) {
        rule.conditions = {*condition};
        return true;
    }
    if ((test.identifier != "allof"_L1 && test.identifier != "anyof"_L1) || !test.arguments.isEmpty()) {
        return false;
    }
    rule.matchAll = test.identifier == "allof"_L1;
    for (const auto &child : test.tests) {
        const auto condition = parseCondition(child);
        if (!condition) {
            return false;
        }
        rule.conditions.append(*condition);
    }
    return !rule.conditions.isEmpty();
}

bool parseActions(const QList<Node> &commands, Rule &rule)
{
    rule.continueProcessing = true;
    for (const auto &command : commands) {
        const bool delivered = rule.discard || !rule.folder.isEmpty();
        if (!rule.continueProcessing) {
            return false;
        }
        if (command.identifier == "stop"_L1 && stringArguments(command, {}, 0)) {
            rule.continueProcessing = false;
        } else if (command.identifier == "discard"_L1 && !delivered && stringArguments(command, {}, 0)) {
            rule.discard = true;
        } else if (command.identifier == "fileinto"_L1 && !delivered) {
            rule.createFolder = !command.arguments.isEmpty() && command.arguments.first().type == Argument::Tag;
            const auto arguments = stringArguments(command, rule.createFolder ? QStringList{u"create"_s} : QStringList{}, 1);
            if (!arguments || arguments->first().size() != 1 || arguments->first().first().isEmpty()) {
                return false;
            }
            rule.folder = arguments->first().first();
        } else if (command.identifier == "redirect"_L1 && rule.copyTo.isEmpty()) {
            rule.keepCopy = !command.arguments.isEmpty() && command.arguments.first().type == Argument::Tag;
            const auto arguments = stringArguments(command, rule.keepCopy ? QStringList{u"copy"_s} : QStringList{}, 1);
            if (!arguments || arguments->first().size() != 1 || arguments->first().first().isEmpty()) {
                return false;
            }
            rule.copyTo = arguments->first().first();
        } else if (command.identifier == "vacation"_L1 && rule.replyMessage.isEmpty() && parseReply(command, rule)) {
            continue;
        } else if (command.identifier == "addflag"_L1 && !delivered) {
            // Flags only affect the deliveries that follow.
            const auto arguments = stringArguments(command, {}, 1);
            if (!arguments || arguments->first().isEmpty()) {
                return false;
            }
            for (const auto &flag : arguments->first()) {
                if (flag.compare("\\Seen"_L1, Qt::CaseInsensitive) == 0) {
                    rule.markRead = true;
                } else if (flag.compare("\\Flagged"_L1, Qt::CaseInsensitive) == 0) {
                    rule.flag = true;
                } else {
                    return false;
                }
            }
        } else {
            return false;
        }
    }
    return !rule.replyMessage.isEmpty() || (rule.startDate.isNull() && rule.endDate.isNull());
}

bool parseRule(const Node &command, Rule &rule)
{
    if (command.identifier != "if"_L1 || !command.arguments.isEmpty() || command.tests.size() != 1) {
        return false;
    }
    const auto &test = command.tests.first();
    if (test.identifier == "false"_L1 && test.arguments.isEmpty() && test.tests.isEmpty() && test.comments.size() == 1 && commentCount(command) == 1) {
        rule.enabled = false;
        const auto disabled = parseTree("if " + test.comments.first().toUtf8() + "\n{}\n").commands;
        return disabled.size() == 1 && disabled.first().tests.size() == 1 && commentCount(disabled.first()) == 0
            && parseTests(disabled.first().tests.first(), rule) && parseActions(command.block, rule);
    }
    return commentCount(command) == 0 && parseTests(test, rule) && parseActions(command.block, rule);
}

/// Extracts the name from the last line of the comments preceding a rule.
QString takeName(QByteArray &comment)
{
    const auto lineStart = comment.lastIndexOf('\n') + 1;
    const auto line = comment.sliced(lineStart).trimmed();
    if (!line.startsWith('#') || !line.endsWith(']')) {
        return {};
    }
    const auto marker = line.sliced(1).trimmed();
    if (!marker.startsWith("rule:[")) {
        return {};
    }
    comment = comment.first(lineStart).trimmed();
    return QString::fromUtf8(marker.sliced(6).chopped(1));
}

}

QStringList Rule::requiredExtensions() const
{
    if (!editable || !source.isEmpty()) {
        return {};
    }
    QStringList result;
    if (std::ranges::any_of(conditions, [](const Condition &condition) {
            return condition.field == Condition::Body || condition.field == Condition::Anywhere;
        })) {
        result.append(u"body"_s);
    }
    if (!folder.isEmpty()) {
        result.append(u"fileinto"_s);
        if (createFolder) {
            result.append(u"mailbox"_s);
        }
    }
    if (markRead || flag) {
        result.append(u"imap4flags"_s);
    }
    if (!copyTo.isEmpty() && keepCopy) {
        result.append(u"copy"_s);
    }
    if (!replyMessage.isEmpty()) {
        result.append(u"vacation"_s);
    }
    if (conditions.isEmpty() && (!startDate.isNull() || !endDate.isNull())) {
        result.append({u"date"_s, u"relational"_s});
    }
    return result;
}

QByteArray Rule::toSieve() const
{
    if (!source.isEmpty()) {
        return source;
    }

    QByteArrayList tests;
    for (const auto &condition : conditions) {
        QStringList headers;
        switch (condition.field) {
        case Condition::Anywhere:
            headers = anywhereHeaders;
            break;
        case Condition::From:
            headers = {u"from"_s};
            break;
        case Condition::Recipient:
            headers = recipientHeaders;
            break;
        case Condition::Subject:
            headers = {u"subject"_s};
            break;
        case Condition::MailingList:
            headers = {u"list-id"_s};
            break;
        case Condition::Header:
            headers = {condition.header};
            break;
        case Condition::Body:
            break;
        }
        const bool domain = condition.match == Condition::DomainIs || condition.match == Condition::DomainIsNot;
        const bool is = condition.match == Condition::Is || condition.match == Condition::IsNot;
        const bool wildcard = condition.match == Condition::Matches || condition.match == Condition::DoesNotMatch;
        const bool negated = condition.match == Condition::DoesNotContain || condition.match == Condition::IsNot || condition.match == Condition::DoesNotMatch
            || condition.match == Condition::DomainIsNot;
        const bool address = domain || (is && (condition.field == Condition::From || condition.field == Condition::Recipient));
        const QByteArray match = domain ? " :domain :is " : is ? " :is " : wildcard ? " :matches " : " :contains ";
        // The tests of disabled rules are stored in a single line comment.
        const auto value = quoted(QString(condition.value).replace(u'\n', u' ').remove(u'\r'));

        const QByteArray bodyTest = "body :text" + match + value;
        const QByteArray headerTest = (address ? "address" : "header") + match + quoted(headers) + ' ' + value;
        QByteArray test;
        if (condition.field == Condition::Body) {
            test = bodyTest;
        } else if (condition.field == Condition::Anywhere) {
            test = "anyof (" + headerTest + ", " + bodyTest + ')';
        } else {
            test = headerTest;
        }
        tests.append(negated ? "not " + test : test);
    }
    if (conditions.isEmpty()) {
        if (!startDate.isNull()) {
            tests.append("currentdate :value \"ge\" \"date\" " + quoted(startDate.toString(Qt::ISODate)));
        }
        if (!endDate.isNull()) {
            tests.append("currentdate :value \"le\" \"date\" " + quoted(endDate.toString(Qt::ISODate)));
        }
    }
    const QByteArray test = tests.isEmpty() ? "true"_ba : (matchAll || conditions.isEmpty() ? "allof (" : "anyof (") + tests.join(", ") + ')';

    QByteArray result;
    if (!comment.isEmpty()) {
        result += comment + '\n';
    }
    if (!name.isEmpty()) {
        result += "# rule:[" + QString(name).replace(u'\n', u' ').remove(u'\r').toUtf8() + "]\n";
    }
    result += (enabled ? "if " : "if false # ") + test + "\n{\n";
    QStringList flags;
    if (markRead) {
        flags.append(u"\\Seen"_s);
    }
    if (flag) {
        flags.append(u"\\Flagged"_s);
    }
    if (!flags.isEmpty()) {
        result += "    addflag " + quoted(flags) + ";\n";
    }
    if (!replyMessage.isEmpty()) {
        result += "    vacation";
        if (replyDays > 0) {
            result += " :days " + QByteArray::number(replyDays);
        }
        if (!replySubject.isEmpty()) {
            result += " :subject " + quoted(replySubject);
        }
        if (!replyAddresses.isEmpty()) {
            result += " :addresses " + quoted(replyAddresses);
        }
        result += ' ' + quoted(replyMessage) + ";\n";
    }
    if (!copyTo.isEmpty()) {
        result += (keepCopy ? "    redirect :copy " : "    redirect ") + quoted(copyTo) + ";\n";
    }
    if (discard) {
        result += "    discard;\n";
    } else if (!folder.isEmpty()) {
        result += (createFolder ? "    fileinto :create " : "    fileinto ") + quoted(folder) + ";\n";
    }
    if (!continueProcessing) {
        result += "    stop;\n";
    }
    return result + '}';
}

RuleScript RuleScript::fromString(const QString &text)
{
    const auto source = text.toUtf8();
    const auto tree = parseTree(source);
    RuleScript script;
    script.error = tree.error;
    if (!script.error.isEmpty()) {
        return script;
    }

    int previousEnd = 0;
    for (const auto &command : tree.commands) {
        const auto comment = source.sliced(previousEnd, command.begin - previousEnd).trimmed();
        const auto code = source.sliced(previousEnd, command.end - previousEnd).trimmed();
        previousEnd = command.end;

        if (command.identifier == "require"_L1) {
            for (const auto &argument : command.arguments) {
                script.extensions.append(argument.values);
            }
            if (!comment.isEmpty()) {
                script.header += comment + '\n';
            }
            continue;
        }
        if ((command.identifier == "elsif"_L1 || command.identifier == "else"_L1) && !script.rules.isEmpty()) {
            auto &previous = script.rules.last();
            const auto name = previous.name;
            previous = Rule{.name = name, .editable = false, .source = previous.source + '\n' + code};
            continue;
        }

        Rule rule;
        rule.comment = comment;
        rule.name = takeName(rule.comment);
        if (!parseRule(command, rule)) {
            rule = Rule{.name = rule.name, .editable = false};
        }
        rule.source = code;
        script.rules.append(std::move(rule));
    }
    script.extensions.removeDuplicates();
    script.trailer = source.sliced(previousEnd).trimmed();
    return script;
}

QString RuleScript::toString() const
{
    auto required = extensions;
    for (const auto &rule : rules) {
        required.append(rule.requiredExtensions());
    }
    required.removeDuplicates();

    QByteArrayList blocks;
    const QByteArray require = required.isEmpty() ? QByteArray() : QByteArray("require " + quoted(required) + ';');
    if (!header.isEmpty() || !require.isEmpty()) {
        blocks.append(header + require);
    }
    for (const auto &rule : rules) {
        blocks.append(rule.toSieve());
    }
    if (!trailer.isEmpty()) {
        blocks.append(trailer);
    }
    return blocks.isEmpty() ? QString() : QString::fromUtf8(blocks.join("\n\n") + '\n');
}
