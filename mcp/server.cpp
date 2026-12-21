// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later

#include "server.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QPointer>
#include <QTimer>

#include <cmath>
#include <utility>

namespace climat::mcp {

namespace {

constexpr int kParseError         = -32700;
constexpr int kInvalidRequest     = -32600;
constexpr int kMethodNotFound     = -32601;
constexpr int kInvalidParams      = -32602;
constexpr int kUnsupportedVersion = -32022;

// Enough for any assistant asking about a few cities at once, and few enough
// that a loop in one cannot open a hundred requests against a free service.
constexpr int kMostCallsAtOnce = 16;

// How long a client may keep the tool list. It changes when Climat is updated,
// and then the process is a new one.
constexpr int kListTtlMs = 3600000;

const QString kMetaVersion      = QStringLiteral("io.modelcontextprotocol/protocolVersion");
const QString kMetaCapabilities = QStringLiteral("io.modelcontextprotocol/clientCapabilities");
const QString kMetaServerInfo   = QStringLiteral("io.modelcontextprotocol/serverInfo");
const QString kMetaSubscription = QStringLiteral("io.modelcontextprotocol/subscriptionId");

QByteArray toLine(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

// An id is a string or a whole number, and null is not one.
bool isId(const QJsonValue &id)
{
    if (id.isString())
        return true;
    return id.isDouble() && std::floor(id.toDouble()) == id.toDouble();
}

QString keyOf(const QJsonValue &id)
{
    return id.isString() ? QLatin1Char('"') + id.toString()
                         : QString::number(id.toInteger());
}

} // namespace

ToolHost::~ToolHost() = default;

Server::Server(ToolHost *tools, Identity identity, QObject *parent)
    : QObject(parent)
    , m_tools(tools)
    , m_identity(std::move(identity))
{
}

Server::~Server() = default;

QStringList Server::handshakeVersions()
{
    return { QStringLiteral("2025-11-25"), QStringLiteral("2025-06-18"),
             QStringLiteral("2025-03-26"), QStringLiteral("2024-11-05") };
}

QStringList Server::statelessVersions()
{
    return { QStringLiteral("2026-07-28") };
}

// ---- in ---------------------------------------------------------------------

void Server::receive(const QByteArray &line)
{
    if (line.trimmed().isEmpty())
        return;

    QJsonParseError     problem{};
    const QJsonDocument document = QJsonDocument::fromJson(line, &problem);
    if (problem.error != QJsonParseError::NoError) {
        sendError(QJsonValue(QJsonValue::Undefined), kParseError,
                  QStringLiteral("Not JSON: %1").arg(problem.errorString()));
        return;
    }

    if (document.isArray()) {
        // Revision 2025-03-26 had batches and no other one does. Each message in
        // one is answered on a line of its own.
        const QJsonArray batch = document.array();
        if (m_handshake != QLatin1String("2025-03-26") || batch.isEmpty()) {
            sendError(QJsonValue(QJsonValue::Undefined), kInvalidRequest,
                      QStringLiteral("Send one message to a line, not a batch"));
            return;
        }
        for (const QJsonValue &message : batch)
            handle(message.toObject());
        return;
    }

    handle(document.object());
}

void Server::handle(const QJsonObject &message)
{
    const QJsonValue id     = message.value(QLatin1String("id"));
    const QJsonValue method = message.value(QLatin1String("method"));

    // An answer to a request. This server never makes one.
    if (method.isUndefined()
        && (message.contains(QLatin1String("result")) || message.contains(QLatin1String("error"))))
        return;

    if (message.value(QLatin1String("jsonrpc")).toString() != QLatin1String("2.0")
        || !method.isString() || (!id.isUndefined() && !isId(id))) {
        sendError(isId(id) ? id : QJsonValue(QJsonValue::Undefined), kInvalidRequest,
                  QStringLiteral("Not a JSON-RPC 2.0 request"));
        return;
    }

    const QJsonObject params = message.value(QLatin1String("params")).toObject();
    if (id.isUndefined())
        handleNotification(method.toString(), params);
    else
        handleRequest(id, method.toString(), params);
}

void Server::handleNotification(const QString &method, const QJsonObject &params)
{
    // `notifications/initialized` needs no action, and one this server does not
    // know gets no answer: a notification never does.
    if (method != QLatin1String("notifications/cancelled"))
        return;

    const QJsonValue id = params.value(QLatin1String("requestId"));
    if (!isId(id))
        return;

    // Nothing may be sent for the request after this, so it is forgotten. The
    // download it started runs on into the cache, where the next call finds it.
    const auto call = m_calls.constFind(keyOf(id));
    if (call != m_calls.cend()) {
        call->timer->deleteLater();
        m_calls.erase(call);
    }
    m_listeners.remove(keyOf(id));
    finishIfIdle();
}

void Server::handleRequest(const QJsonValue &id, const QString &method, const QJsonObject &params)
{
    if (m_calls.contains(keyOf(id)) || m_listeners.contains(keyOf(id))) {
        sendError(id, kInvalidRequest, QStringLiteral("This id is already in use"));
        return;
    }

    if (method == QLatin1String("initialize")) {
        initialize(id, params);
        return;
    }

    // ---- which rules ----------------------------------------------------------
    const QJsonObject meta    = params.value(QLatin1String("_meta")).toObject();
    const QJsonValue  version = meta.value(kMetaVersion);
    const bool        stateless = !version.isUndefined() || meta.contains(kMetaCapabilities)
                        || method == QLatin1String("server/discover");
    if (stateless) {
        if (!version.isString() || !meta.value(kMetaCapabilities).isObject()) {
            sendError(id, kInvalidParams,
                      QStringLiteral("_meta needs %1 and %2").arg(kMetaVersion, kMetaCapabilities));
            return;
        }
        if (!statelessVersions().contains(version.toString())) {
            sendError(id, kUnsupportedVersion, QStringLiteral("Unsupported protocol version"),
                      { { QStringLiteral("supported"),
                          QJsonArray::fromStringList(statelessVersions()) },
                        { QStringLiteral("requested"), version.toString() } });
            return;
        }
    }

    if (method == QLatin1String("tools/list")) {
        listTools(id, params, stateless);
    } else if (method == QLatin1String("tools/call")) {
        callTool(id, params, stateless);
    } else if (stateless && method == QLatin1String("server/discover")) {
        sendResult(id,
                   { { QStringLiteral("supportedVersions"),
                       QJsonArray::fromStringList(statelessVersions()) },
                     { QStringLiteral("capabilities"),
                       QJsonObject{ { QStringLiteral("tools"), QJsonObject() } } },
                     { QStringLiteral("instructions"), m_identity.instructions },
                     { QStringLiteral("ttlMs"), kListTtlMs },
                     { QStringLiteral("cacheScope"), QStringLiteral("public") } },
                   stateless);
    } else if (stateless && method == QLatin1String("subscriptions/listen")) {
        listen(id);
    } else if (!stateless && method == QLatin1String("ping")) {
        sendResult(id, {}, stateless);
    } else {
        sendError(id, kMethodNotFound, QStringLiteral("Method not found: %1").arg(method));
    }
}

// ---- the methods --------------------------------------------------------------

QJsonObject Server::serverInfo() const
{
    return {
        { QStringLiteral("name"), QStringLiteral("climat") },
        { QStringLiteral("title"), QStringLiteral("Climat") },
        { QStringLiteral("version"), m_identity.version },
        { QStringLiteral("description"),
          QStringLiteral("Weather, warnings and air quality for anywhere") },
        { QStringLiteral("websiteUrl"), QStringLiteral("https://github.com/JowiAoun/climat") },
    };
}

void Server::initialize(const QJsonValue &id, const QJsonObject &params)
{
    const QJsonValue asked = params.value(QLatin1String("protocolVersion"));
    if (!asked.isString()) {
        sendError(id, kInvalidParams, QStringLiteral("initialize needs a protocolVersion"));
        return;
    }

    // The client's version if it is one of ours, and our newest if it is not.
    // The client is the one that hangs up when it cannot use the answer.
    m_handshake = handshakeVersions().contains(asked.toString()) ? asked.toString()
                                                                 : handshakeVersions().constFirst();

    sendResult(id,
               { { QStringLiteral("protocolVersion"), m_handshake },
                 { QStringLiteral("capabilities"),
                   QJsonObject{ { QStringLiteral("tools"), QJsonObject() } } },
                 { QStringLiteral("serverInfo"), serverInfo() },
                 { QStringLiteral("instructions"), m_identity.instructions } },
               false);
}

void Server::listTools(const QJsonValue &id, const QJsonObject &params, bool stateless)
{
    // The list is one page, so no cursor was ever handed out.
    if (params.contains(QLatin1String("cursor"))) {
        sendError(id, kInvalidParams, QStringLiteral("Unknown cursor"));
        return;
    }

    QJsonObject result{ { QStringLiteral("tools"), m_tools->tools() } };
    if (stateless) {
        result.insert(QStringLiteral("ttlMs"), kListTtlMs);
        result.insert(QStringLiteral("cacheScope"), QStringLiteral("public"));
    }
    sendResult(id, result, stateless);
}

void Server::callTool(const QJsonValue &id, const QJsonObject &params, bool stateless)
{
    const QString    name      = params.value(QLatin1String("name")).toString();
    const QJsonValue arguments = params.value(QLatin1String("arguments"));

    bool             known = false;
    const QJsonArray tools = m_tools->tools();
    for (const QJsonValue &tool : tools)
        known = known || tool.toObject().value(QLatin1String("name")).toString() == name;
    if (!known) {
        sendError(id, kInvalidParams, QStringLiteral("Unknown tool: %1").arg(name));
        return;
    }
    if (!arguments.isUndefined() && !arguments.isObject()) {
        sendError(id, kInvalidParams, QStringLiteral("arguments must be an object"));
        return;
    }

    const QString key = keyOf(id);
    auto         *timer = new QTimer(this);
    timer->setSingleShot(true);
    m_calls.insert(key, Call{ id, stateless, timer });

    if (m_calls.size() > kMostCallsAtOnce) {
        finishCall(key, ToolResult::failed(QStringLiteral(
                            "Too many calls at once. Wait for the others, then try again.")));
        return;
    }

    connect(timer, &QTimer::timeout, this, [this, key] {
        finishCall(key, ToolResult::failed(QStringLiteral(
                            "The weather service took too long to answer. Try again shortly.")));
    });
    timer->start(m_callTimeoutMs);

    // The timer doubles as the call's identity. A reply that arrives after this
    // call was cancelled must not answer a later one that reused its id.
    m_tools->call(name, arguments.toObject(), [this, key, guard = QPointer<QTimer>(timer)](
                                                  const ToolResult &result) {
        const auto call = m_calls.constFind(key);
        if (guard != nullptr && call != m_calls.cend() && call->timer == guard)
            finishCall(key, result);
    });
}

void Server::finishCall(const QString &key, const ToolResult &result)
{
    const auto found = m_calls.constFind(key);
    if (found == m_calls.cend())
        return;

    const Call call = *found;
    m_calls.erase(found);
    call.timer->deleteLater();

    const bool    failed = !result.failure.isEmpty();
    const QString text   = failed ? result.failure : QString::fromUtf8(toLine(result.data));

    // The object once as structure and once as text, because a client from
    // before structured results shows the model only the text.
    QJsonObject out{
        { QStringLiteral("content"),
          QJsonArray{ QJsonObject{ { QStringLiteral("type"), QStringLiteral("text") },
                                   { QStringLiteral("text"), text } } } },
        { QStringLiteral("isError"), failed },
    };
    if (!failed)
        out.insert(QStringLiteral("structuredContent"), result.data);

    sendResult(call.id, out, call.stateless);
    finishIfIdle();
}

// A stream of changes to a list that never changes. The client is told that none
// of what it asked for will come, and the request stays open, which is what
// keeps it from asking again.
void Server::listen(const QJsonValue &id)
{
    m_listeners.insert(keyOf(id), id);
    sendMessage({
        { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
        { QStringLiteral("method"), QStringLiteral("notifications/subscriptions/acknowledged") },
        { QStringLiteral("params"),
          QJsonObject{ { QStringLiteral("_meta"), QJsonObject{ { kMetaSubscription, id } } },
                       { QStringLiteral("notifications"), QJsonObject() } } },
    });
}

// ---- out ----------------------------------------------------------------------

void Server::sendResult(const QJsonValue &id, QJsonObject result, bool stateless)
{
    if (stateless) {
        QJsonObject meta = result.value(QLatin1String("_meta")).toObject();
        meta.insert(kMetaServerInfo, serverInfo());
        result.insert(QStringLiteral("_meta"), meta);
        result.insert(QStringLiteral("resultType"), QStringLiteral("complete"));
    }
    sendMessage({ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
                  { QStringLiteral("id"), id },
                  { QStringLiteral("result"), result } });
}

void Server::sendError(const QJsonValue &id, int code, const QString &message,
                       const QJsonObject &data)
{
    QJsonObject error{ { QStringLiteral("code"), code }, { QStringLiteral("message"), message } };
    if (!data.isEmpty())
        error.insert(QStringLiteral("data"), data);

    // Left out when the request's own id could not be read.
    QJsonObject out{ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
                     { QStringLiteral("error"), error } };
    if (!id.isUndefined())
        out.insert(QStringLiteral("id"), id);
    sendMessage(out);
}

void Server::sendMessage(const QJsonObject &message)
{
    // Compact JSON escapes a newline inside a string, so a message is one line.
    Q_EMIT send(toLine(message));
}

// ---- the end ------------------------------------------------------------------

void Server::close()
{
    m_closed = true;
    finishIfIdle();
}

void Server::finishIfIdle()
{
    if (!m_closed || m_finished || !m_calls.isEmpty())
        return;

    // A subscription the server ends is answered, so that the client can tell
    // this from a crash.
    const QHash<QString, QJsonValue> listeners = std::exchange(m_listeners, {});
    for (const QJsonValue &id : listeners)
        sendResult(id, { { QStringLiteral("_meta"), QJsonObject{ { kMetaSubscription, id } } } },
                   true);

    m_finished = true;
    Q_EMIT finished();
}

} // namespace climat::mcp
