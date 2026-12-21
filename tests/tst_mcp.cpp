// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The MCP server, in three layers: the protocol against tools that do nothing,
// the weather tools against a recorded forecast, and the program over its pipes.

#include "mcp/server.h"
#include "mcp/weathertools.h"

#include "libclimat/core/clock.h"
#include "libclimat/providers/fixture/fixtureprovider.h"
#include "libclimat/providers/registry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace climat;
using namespace climat::mcp;

namespace {

QJsonObject parsed(const QByteArray &line)
{
    return QJsonDocument::fromJson(line).object();
}

QByteArray line(const QJsonObject &message)
{
    return QJsonDocument(message).toJson(QJsonDocument::Compact);
}

QJsonObject request(const QJsonValue &id, const QString &method, const QJsonObject &params = {})
{
    return { { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
             { QStringLiteral("id"), id },
             { QStringLiteral("method"), method },
             { QStringLiteral("params"), params } };
}

QJsonObject stateless(QJsonObject params = {},
                      const QString &version = QStringLiteral("2026-07-28"))
{
    params.insert(
        QStringLiteral("_meta"),
        QJsonObject{ { QStringLiteral("io.modelcontextprotocol/protocolVersion"), version },
                     { QStringLiteral("io.modelcontextprotocol/clientCapabilities"),
                       QJsonObject{} } });
    return params;
}

QJsonObject toolCall(const QJsonValue &id, const QString &name, const QJsonObject &arguments = {})
{
    return request(id, QStringLiteral("tools/call"),
                   { { QStringLiteral("name"), name },
                     { QStringLiteral("arguments"), arguments } });
}

// Holds every reply until the test lets it go.
class SlowTools : public ToolHost
{
public:
    QJsonArray tools() const override
    {
        return { QJsonObject{ { QStringLiteral("name"), QStringLiteral("wait") },
                              { QStringLiteral("inputSchema"),
                                QJsonObject{ { QStringLiteral("type"),
                                               QStringLiteral("object") } } } } };
    }
    void call(const QString &, const QJsonObject &, Reply reply) override
    {
        replies.append(std::move(reply));
    }
    void answerAll()
    {
        const auto held = std::exchange(replies, {});
        for (const Reply &reply : held)
            reply({ { { QStringLiteral("done"), true } }, {} });
    }
    QList<Reply> replies;
};

} // namespace

class TestMcp : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();

    void initializeAgreesOnAVersion_data();
    void initializeAgreesOnAVersion();
    void aStatelessRequestNeedsNoHandshake();
    void anUnknownVersionIsToldWhatIsKnown();
    void errorsCarryTheRightCode_data();
    void errorsCarryTheRightCode();
    void aNotificationIsNeverAnswered();
    void aCancelledCallIsNeverAnswered();
    void aSlowCallTimesOutOnce();
    void closingWaitsForTheCallsInFlight();

    void everyDefinitionIsUsable();
    void everyToolAnswers_data();
    void everyToolAnswers();
    void imperialUnitsConvertTheReadings();
    void aBadArgumentIsExplained_data();
    void aBadArgumentIsExplained();
    void oneDateIsThatWholeDay();

    void theProgramAnswersAndLeaves();
    void theProgramRefusesAnUnknownFixture();

private:
    ToolResult ask(const QString &tool, const QJsonObject &arguments = {});

    std::unique_ptr<SlowTools>  m_slow;
    std::unique_ptr<Server>     m_server;
    std::unique_ptr<QSignalSpy> m_sent;
};

void TestMcp::init()
{
    m_slow   = std::make_unique<SlowTools>();
    m_server = std::make_unique<Server>(
        m_slow.get(), Server::Identity{ QStringLiteral("9.9.9"), QStringLiteral("Read me.") });
    m_sent = std::make_unique<QSignalSpy>(m_server.get(), &Server::send);
}

void TestMcp::cleanup()
{
    m_sent.reset();
    m_server.reset();
    m_slow.reset();
}

// ---- the protocol ---------------------------------------------------------------

void TestMcp::initializeAgreesOnAVersion_data()
{
    QTest::addColumn<QString>("asked");
    QTest::addColumn<QString>("agreed");
    QTest::newRow("newest") << "2025-11-25" << "2025-11-25";
    QTest::newRow("older") << "2025-06-18" << "2025-06-18";
    QTest::newRow("oldest") << "2024-11-05" << "2024-11-05";
    QTest::newRow("unheard of") << "1999-01-01" << "2025-11-25";
}

void TestMcp::initializeAgreesOnAVersion()
{
    QFETCH(QString, asked);
    QFETCH(QString, agreed);
    m_server->receive(line(request(
        1, QStringLiteral("initialize"),
        { { QStringLiteral("protocolVersion"), asked },
          { QStringLiteral("capabilities"), QJsonObject{} },
          { QStringLiteral("clientInfo"), QJsonObject{} } })));
    QCOMPARE(m_sent->size(), 1);
    const QJsonObject result = parsed(m_sent->at(0).at(0).toByteArray())["result"].toObject();
    QCOMPARE(result["protocolVersion"].toString(), agreed);
    QCOMPARE(result["serverInfo"].toObject()["name"].toString(), QStringLiteral("climat"));
    QCOMPARE(result["serverInfo"].toObject()["version"].toString(), QStringLiteral("9.9.9"));
    QCOMPARE(result["instructions"].toString(), QStringLiteral("Read me."));
    QVERIFY(result["capabilities"].toObject().contains("tools"));
}

void TestMcp::aStatelessRequestNeedsNoHandshake()
{
    m_server->receive(line(request(1, QStringLiteral("server/discover"), stateless())));
    m_server->receive(line(request(2, QStringLiteral("tools/list"), stateless())));
    QCOMPARE(m_sent->size(), 2);
    for (const auto &sent : *m_sent) {
        const QJsonObject result = parsed(sent.at(0).toByteArray())["result"].toObject();
        QCOMPARE(result["resultType"].toString(), QStringLiteral("complete"));
        QVERIFY(result.contains("ttlMs"));
        QVERIFY(result.contains("cacheScope"));
        QVERIFY(result["_meta"].toObject().contains("io.modelcontextprotocol/serverInfo"));
    }
}

void TestMcp::anUnknownVersionIsToldWhatIsKnown()
{
    m_server->receive(line(request(1, QStringLiteral("tools/list"),
                                   stateless({}, QStringLiteral("1999-01-01")))));
    const QJsonObject error = parsed(m_sent->at(0).at(0).toByteArray())["error"].toObject();
    QCOMPARE(error["code"].toInt(), -32022);
    QCOMPARE(error["data"].toObject()["requested"].toString(), QStringLiteral("1999-01-01"));
    QVERIFY(error["data"].toObject()["supported"].toArray().contains(QStringLiteral("2026-07-28")));
}

void TestMcp::errorsCarryTheRightCode_data()
{
    QTest::addColumn<QByteArray>("sent");
    QTest::addColumn<int>("code");
    QTest::newRow("not json") << QByteArray("{nope") << -32700;
    QTest::newRow("not a request") << QByteArray("{\"id\":1}") << -32600;
    QTest::newRow("no such method") << line(request(1, "resources/list")) << -32601;
    QTest::newRow("no such tool") << line(toolCall(1, "nope")) << -32602;
}

void TestMcp::errorsCarryTheRightCode()
{
    QFETCH(QByteArray, sent);
    QFETCH(int, code);
    m_server->receive(sent);
    QCOMPARE(m_sent->size(), 1);
    QCOMPARE(parsed(m_sent->at(0).at(0).toByteArray())["error"].toObject()["code"].toInt(), code);
}

void TestMcp::aNotificationIsNeverAnswered()
{
    m_server->receive(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
    m_server->receive(R"({"jsonrpc":"2.0","method":"notifications/made-up","params":{}})");
    m_server->receive("");
    QCOMPARE(m_sent->size(), 0);
}

void TestMcp::aCancelledCallIsNeverAnswered()
{
    m_server->receive(line(toolCall(1, "wait")));
    m_server->receive(line(toolCall("1", "wait")));
    m_server->receive(
        R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1}})");
    m_slow->answerAll();

    // The number and the text are two requests, and only one was cancelled.
    QCOMPARE(m_sent->size(), 1);
    QCOMPARE(parsed(m_sent->at(0).at(0).toByteArray())["id"], QJsonValue(QStringLiteral("1")));
}

void TestMcp::aSlowCallTimesOutOnce()
{
    m_server->setCallTimeout(20);
    m_server->receive(line(toolCall(1, "wait")));
    QTRY_COMPARE(m_sent->size(), 1);
    QVERIFY(parsed(m_sent->at(0).at(0).toByteArray())["result"].toObject()["isError"].toBool());

    m_slow->answerAll();
    QCOMPARE(m_sent->size(), 1);
}

void TestMcp::closingWaitsForTheCallsInFlight()
{
    QSignalSpy finished(m_server.get(), &Server::finished);
    m_server->receive(line(toolCall(1, "wait")));
    m_server->close();
    QCOMPARE(finished.size(), 0);
    m_slow->answerAll();
    QCOMPARE(m_sent->size(), 1);
    QCOMPARE(finished.size(), 1);
}

// ---- the tools ---------------------------------------------------------------------

ToolResult TestMcp::ask(const QString &tool, const QJsonObject &arguments)
{
    const Fixture    fixture = fixtures::load(QStringLiteral("toronto"));
    FrozenClock      clock(fixture.recordedAt);
    ProviderRegistry registry;
    QObject          owner;
    registry.addForecastProvider(new FixtureForecastProvider(fixture, &owner), 100);
    registry.addAirQualityProvider(new FixtureAirQualityProvider(fixture, &owner), 100);
    registry.addAlertProvider(new FixtureAlertProvider(fixture, &owner), 0);

    Sources sources;
    sources.clock    = &clock;
    sources.registry = &registry;
    sources.recorded = fixture.place;
    WeatherTools tools(std::move(sources));

    std::optional<ToolResult> answer;
    tools.call(tool, arguments, [&answer](const ToolResult &result) { answer = result; });
    if (!QTest::qWaitFor([&answer] { return answer.has_value(); }))
        return ToolResult::failed(QStringLiteral("no answer"));
    return *answer;
}

void TestMcp::everyDefinitionIsUsable()
{
    const WeatherTools tools{ Sources{} };
    const QJsonArray   all = tools.tools();
    QCOMPARE(all.size(), 7);
    for (const QJsonValue &one : all) {
        const QJsonObject tool = one.toObject();
        QVERIFY(!tool["title"].toString().isEmpty());
        QVERIFY(!tool["description"].toString().isEmpty());
        QCOMPARE(tool["inputSchema"].toObject()["type"].toString(), QStringLiteral("object"));
        QCOMPARE(tool["inputSchema"].toObject()["additionalProperties"], QJsonValue(false));
        QCOMPARE(tool["annotations"].toObject()["readOnlyHint"], QJsonValue(true));
    }
}

void TestMcp::everyToolAnswers_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QJsonObject>("arguments");
    QTest::addColumn<QStringList>("keys");
    QTest::newRow("current") << "get_current_weather" << QJsonObject{}
                             << QStringList{ "place", "localTime", "units", "current", "today",
                                             "warningStatus", "source" };
    QTest::newRow("hourly") << "get_hourly_forecast" << QJsonObject{}
                            << QStringList{ "place", "localTime", "units", "hours", "source" };
    QTest::newRow("daily") << "get_daily_forecast" << QJsonObject{}
                           << QStringList{ "place", "localTime", "units", "days", "source" };
    QTest::newRow("alerts") << "get_weather_alerts" << QJsonObject{}
                            << QStringList{ "place", "warningStatus", "warnings", "source" };
    QTest::newRow("air") << "get_air_quality" << QJsonObject{}
                         << QStringList{ "place", "current", "pollutants", "daysAhead", "source" };
    QTest::newRow("search") << "search_places" << QJsonObject{ { "query", "toro" } }
                            << QStringList{ "places", "source" };
    QTest::newRow("saved") << "list_saved_places" << QJsonObject{} << QStringList{ "places" };
}

void TestMcp::everyToolAnswers()
{
    QFETCH(QString, tool);
    QFETCH(QJsonObject, arguments);
    QFETCH(QStringList, keys);
    const ToolResult result = ask(tool, arguments);
    QVERIFY2(result.failure.isEmpty(), qPrintable(result.failure));
    for (const QString &key : keys) {
        QVERIFY2(result.data.contains(key), qPrintable(key));
        if (key == QLatin1String("source") || key == QLatin1String("places"))
            QVERIFY2(!result.data[key].toArray().isEmpty(), qPrintable(key));
    }
}

void TestMcp::imperialUnitsConvertTheReadings()
{
    const QJsonObject metric = ask("get_current_weather", { { "units", "metric" } }).data;
    const QJsonObject us     = ask("get_current_weather", { { "units", "imperial" } }).data;
    QCOMPARE(metric["units"].toObject()["temperature"].toString(), QStringLiteral("°C"));
    QCOMPARE(us["units"].toObject()["temperature"].toString(), QStringLiteral("°F"));
    const double celsius    = metric["current"].toObject()["temperature"].toDouble();
    const double fahrenheit = us["current"].toObject()["temperature"].toDouble();
    QVERIFY(qAbs(celsius * 1.8 + 32.0 - fahrenheit) < 0.1);
}

void TestMcp::aBadArgumentIsExplained_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QJsonObject>("arguments");
    QTest::addColumn<QString>("says");
    QTest::newRow("unknown") << "get_current_weather" << QJsonObject{ { "city", "Paris" } }
                             << "no argument called \"city\"";
    QTest::newRow("too many") << "get_hourly_forecast" << QJsonObject{ { "hours", 73 } }
                              << "from 1 to 72";
    QTest::newRow("a fraction") << "get_daily_forecast" << QJsonObject{ { "days", 1.5 } }
                                << "whole number";
    QTest::newRow("wrong type") << "get_current_weather" << QJsonObject{ { "place", 5 } }
                                << "must be text";
    QTest::newRow("units") << "get_current_weather" << QJsonObject{ { "units", "kelvin" } }
                           << "metric, imperial";
    QTest::newRow("half a point") << "get_current_weather" << QJsonObject{ { "latitude", 45 } }
                                  << "go together";
    QTest::newRow("no query") << "search_places" << QJsonObject{} << "query is needed";
    QTest::newRow("bad date") << "get_hourly_forecast" << QJsonObject{ { "date", "tomorrow" } }
                              << "must look like";
    QTest::newRow("far date") << "get_hourly_forecast" << QJsonObject{ { "date", "2030-01-01" } }
                              << "no forecast for 2030-01-01";
    // Never the recording's own weather under another city's name.
    QTest::newRow("elsewhere") << "get_current_weather" << QJsonObject{ { "place", "Paris" } }
                               << "recording of Toronto";
}

void TestMcp::aBadArgumentIsExplained()
{
    QFETCH(QString, tool);
    QFETCH(QJsonObject, arguments);
    QFETCH(QString, says);
    const ToolResult result = ask(tool, arguments);
    QVERIFY2(result.failure.contains(says), qPrintable(result.failure));
}

void TestMcp::oneDateIsThatWholeDay()
{
    const QJsonArray hours =
        ask("get_hourly_forecast", { { "date", "2026-08-02" } }).data["hours"].toArray();
    QCOMPARE(hours.size(), 24);
    QCOMPARE(hours.first().toObject()["time"].toString(),
             QStringLiteral("2026-08-02T00:00:00-04:00"));
    QCOMPARE(hours.last().toObject()["time"].toString(),
             QStringLiteral("2026-08-02T23:00:00-04:00"));
}

// ---- the program --------------------------------------------------------------------

void TestMcp::theProgramAnswersAndLeaves()
{
    QTemporaryDir       home;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : { "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME" })
        environment.insert(QLatin1String(name), home.path());

    QProcess program;
    program.setProcessEnvironment(environment);
    program.start(QStringLiteral(CLIMAT_MCP_BINARY), { "--fixture", "toronto" });
    QVERIFY(program.waitForStarted());

    // A Windows client's line ending, then a last line with none at all.
    program.write(line(toolCall(1, "get_current_weather")) + "\r\n");
    program.write(line(toolCall(2, "get_daily_forecast")));
    program.closeWriteChannel();
    QVERIFY(program.waitForFinished());

    QCOMPARE(program.exitCode(), 0);
    const QList<QByteArray> lines = program.readAllStandardOutput().trimmed().split('\n');
    QCOMPARE(lines.size(), 2);
    for (const QByteArray &answer : lines) {
        const QJsonObject result = parsed(answer)["result"].toObject();
        QVERIFY(!result["isError"].toBool());
        const QString text = result["content"].toArray().at(0).toObject()["text"].toString();
        QVERIFY(text.contains(QStringLiteral("Toronto")));
    }
}

void TestMcp::theProgramRefusesAnUnknownFixture()
{
    QProcess program;
    program.start(QStringLiteral(CLIMAT_MCP_BINARY), { "--fixture", "atlantis" });
    QVERIFY(program.waitForFinished());
    QCOMPARE(program.exitCode(), 2);
    QVERIFY(program.readAllStandardOutput().isEmpty());
}

QTEST_GUILESS_MAIN(TestMcp)
#include "tst_mcp.moc"
