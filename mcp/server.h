// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Model Context Protocol, as far as a server with nothing but tools needs it.
//
// JSON-RPC 2.0, one message to a line. This class is handed lines and hands
// lines back. It does not know what a pipe is, and it does not know what weather
// is: the tools are behind `ToolHost`.
//
// ============================================================================
// TWO ERAS OF ONE PROTOCOL
//
// Up to revision 2025-11-25 a client opened with an `initialize` handshake and
// the version agreed there held for the connection. Revision 2026-07-28 removed
// the handshake: every request carries its version and the client's capabilities
// in `_meta`, and the results carry a few more fields.
//
// Clients of both kinds exist, so this answers both, and it decides request by
// request. One with a version in its `_meta` is answered by the new rules, and
// one without is answered by the old ones. The specification allows a server to
// serve both at once on one pipe, and nothing here has to remember which kind of
// client it is talking to.
//
//   https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning

#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QString>

#include <functional>

class QTimer;

namespace climat::mcp {

// What a tool call came back with: a JSON object, or a sentence saying why not.
//
// A failure is not a protocol error. The model reads the sentence and can try
// again with a better argument, which it cannot do with an error it never sees.
struct ToolResult {
    QJsonObject data;
    QString     failure;

    [[nodiscard]] static ToolResult failed(const QString &why)
    {
        ToolResult result;
        result.failure = why;
        return result;
    }
};

class ToolHost
{
public:
    virtual ~ToolHost();

    // The definitions, as `tools/list` returns them. The same on every call.
    [[nodiscard]] virtual QJsonArray tools() const = 0;

    // Answers by calling `reply` once, now or later. A second call is ignored,
    // and so is one that comes after the request was cancelled.
    using Reply = std::function<void(const ToolResult &)>;
    virtual void call(const QString &name, const QJsonObject &arguments, Reply reply) = 0;
};

class Server : public QObject
{
    Q_OBJECT

public:
    struct Identity {
        QString version;
        QString instructions;
    };

    Server(ToolHost *tools, Identity identity, QObject *parent = nullptr);
    ~Server() override;

    // One line of input, without its newline. Blank lines are skipped.
    void receive(const QByteArray &line);

    // No more input is coming. Calls already running are answered first, then
    // `finished` is emitted.
    void close();

    // How long one tool call may take before it is answered with a failure.
    void setCallTimeout(int milliseconds) { m_callTimeoutMs = milliseconds; }

    // The revisions `initialize` agrees to, newest first.
    [[nodiscard]] static QStringList handshakeVersions();
    // The revisions a request may name in its `_meta`.
    [[nodiscard]] static QStringList statelessVersions();

Q_SIGNALS:
    // One line of output, without its newline.
    void send(const QByteArray &line);
    void finished();

private:
    struct Call {
        QJsonValue id;
        bool       stateless = false;
        QTimer    *timer     = nullptr;
    };

    void handle(const QJsonObject &message);
    void handleRequest(const QJsonValue &id, const QString &method, const QJsonObject &params);
    void handleNotification(const QString &method, const QJsonObject &params);

    void initialize(const QJsonValue &id, const QJsonObject &params);
    void listTools(const QJsonValue &id, const QJsonObject &params, bool stateless);
    void callTool(const QJsonValue &id, const QJsonObject &params, bool stateless);
    void listen(const QJsonValue &id);
    void finishCall(const QString &key, const ToolResult &result);

    void sendResult(const QJsonValue &id, QJsonObject result, bool stateless);
    void sendError(const QJsonValue &id, int code, const QString &message,
                   const QJsonObject &data = {});
    void sendMessage(const QJsonObject &message);
    void finishIfIdle();

    [[nodiscard]] QJsonObject serverInfo() const;

    ToolHost *m_tools = nullptr;
    Identity  m_identity;

    // Keyed by the id as JSON, so that 1 and "1" are two requests.
    QHash<QString, Call> m_calls;
    // `subscriptions/listen` requests, open until the client cancels them.
    QHash<QString, QJsonValue> m_listeners;

    QString m_handshake;   // the revision `initialize` agreed on, if it was called
    int     m_callTimeoutMs = 25000;
    bool    m_closed        = false;
    bool    m_finished      = false;
};

} // namespace climat::mcp
