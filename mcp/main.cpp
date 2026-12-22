// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// climat-mcp - the forecast, for an AI assistant.
//
//   climat-mcp                    speak the Model Context Protocol on stdin & stdout
//   climat-mcp --fixture <name>   the same, over a recorded forecast; no network
//
// An assistant starts this program itself. docs/mcp.md says how to tell
// it to. Run by hand it sits and waits for a line of JSON.
//
// ============================================================================
// STDOUT BELONGS TO THE PROTOCOL
//
// One stray line on stdout and the client drops the connection, so everything
// that is not a message goes to stderr. Qt's own logging already does.
//
// ============================================================================
// WHAT IT CAN REACH
//
// The same engine, cache and saved places as the app and climat-cli, and nothing
// else. It opens no port, it has no tool that writes, and it does not add to the
// saved places. The weather services are the only hosts it talks to.

#include "mcpconfig.h"

#include "app/settingskeys.h"
#include "mcp/server.h"
#include "mcp/weathertools.h"

#include "libclimat/cache/cachestore.h"
#include "libclimat/core/clock.h"
#include "libclimat/net/httpclient.h"
#include "libclimat/places/locationcontroller.h"
#include "libclimat/providers/airquality/openmeteoairqualityprovider.h"
#include "libclimat/providers/eccc/ecccalertprovider.h"
#include "libclimat/providers/fixture/fixtureprovider.h"
#include "libclimat/providers/geocoding/offlinereversegeocoder.h"
#include "libclimat/providers/geocoding/openmeteogeocoder.h"
#include "libclimat/providers/metno/metnoforecastprovider.h"
#include "libclimat/providers/nws/nwsalertprovider.h"
#include "libclimat/providers/openmeteo/openmeteoforecastprovider.h"
#include "libclimat/providers/registry.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QRandomGenerator>
#include <QSettings>

#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

#ifdef Q_OS_WIN
#  include <fcntl.h>
#  include <io.h>
#endif

using namespace climat;

namespace {

constexpr int kExitUsage = 2;

// Longer than any request to these tools, and short enough that a client gone
// wrong cannot fill the memory with one line.
constexpr std::size_t kLongestLine = 1024 * 1024;

struct Engine {
    std::unique_ptr<Clock>                  clock;
    std::unique_ptr<CacheStore>             cache;
    std::unique_ptr<HttpClient>             http;
    std::unique_ptr<ProviderRegistry>       registry;
    std::unique_ptr<LocationController>     places;
    std::unique_ptr<OpenMeteoGeocoder>      geocoder;
    std::unique_ptr<OfflineReverseGeocoder> reverse;

    // Providers are parented to this and die with it.
    QObject owner;
};

mcp::Sources recordedSources(Engine &engine, const QString &name)
{
    const Fixture fixture = fixtures::load(name);
    engine.clock          = std::make_unique<FrozenClock>(fixture.recordedAt);
    engine.registry       = std::make_unique<ProviderRegistry>();
    engine.registry->addForecastProvider(new FixtureForecastProvider(fixture, &engine.owner), 100);
    engine.registry->addAirQualityProvider(new FixtureAirQualityProvider(fixture, &engine.owner),
                                           100);
    engine.registry->addAlertProvider(new FixtureAlertProvider(fixture, &engine.owner), 0);

    mcp::Sources sources;
    sources.clock    = engine.clock.get();
    sources.registry = engine.registry.get();
    sources.recorded = fixture.place;
    return sources;
}

// The app's own chain: Open-Meteo, then MET Norway, and the two warning
// services side by side.
mcp::Sources liveSources(Engine &engine)
{
    engine.clock = std::make_unique<SystemClock>();
    engine.cache = std::make_unique<CacheStore>(engine.clock.get());
    if (const Status opened = engine.cache->open(CacheStore::defaultDatabasePath()); !opened) {
        std::fprintf(stderr,
                     "climat-mcp: the cache could not be opened (%s); answering from the network\n",
                     qPrintable(opened.error().toString()));
    }

    Clock *clock = engine.clock.get();
    engine.http  = std::make_unique<HttpClient>(clock);
    engine.http->setValidatorStore(engine.cache.get());
    // A call is abandoned after a while, so there has to be time left in it to
    // fall back on the cache or on MET Norway. The app's half minute of retries
    // leaves none.
    BackoffPolicy oneRetry;
    oneRetry.base       = std::chrono::milliseconds(300);
    oneRetry.maxRetries = 1;
    engine.http->setBackoffPolicy(oneRetry, QRandomGenerator::global()->generate());
    engine.http->setTransferTimeout(std::chrono::seconds(6));
    HttpClient *http = engine.http.get();

    const auto cached = [&engine](auto *provider) {
        provider->setCache(engine.cache.get());
        return provider;
    };
    engine.registry = std::make_unique<ProviderRegistry>();
    engine.registry->addForecastProvider(
        cached(new OpenMeteoForecastProvider(http, clock, &engine.owner)), 100);
    engine.registry->addForecastProvider(
        cached(new MetNoForecastProvider(http, clock, &engine.owner)), 200);
    engine.registry->addAirQualityProvider(
        cached(new OpenMeteoAirQualityProvider(http, clock, &engine.owner)), 100);
    engine.registry->addAlertProvider(cached(new EcccAlertProvider(http, clock, &engine.owner)), 0);
    engine.registry->addAlertProvider(cached(new NwsAlertProvider(http, clock, &engine.owner)), 0);

    engine.places = std::make_unique<LocationController>(engine.cache.get());
    engine.geocoder = std::make_unique<OpenMeteoGeocoder>(http, engine.cache.get(), clock);

    mcp::Sources sources;
    sources.clock    = clock;
    sources.registry = engine.registry.get();
    sources.places   = engine.places.get();
    sources.search   = engine.geocoder.get();
    // Loaded on the first pair of coordinates. Most sessions never send one.
    sources.reverse = [&engine]() -> IReverseGeocoder * {
        if (!engine.reverse) {
            engine.reverse = std::make_unique<OfflineReverseGeocoder>();
            engine.reverse->load();
        }
        return engine.reverse.get();
    };
    return sources;
}

// Reads lines until the end of input, on a thread of its own. The main thread
// has downloads to run, a read from stdin blocks, and QSocketNotifier cannot
// watch stdin on Windows.
void readLines(mcp::Server *server)
{
    QByteArray line;
    bool       tooLong = false;

    const auto deliver = [&] {
        if (tooLong)
            std::fputs("climat-mcp: a line over 1 MiB was thrown away\n", stderr);
        else
            QMetaObject::invokeMethod(
                server, [server, text = line] { server->receive(text); }, Qt::QueuedConnection);
        line.clear();
        tooLong = false;
    };

    for (int c = std::getc(stdin); c != EOF; c = std::getc(stdin)) {
        if (c == '\n')
            deliver();
        else if (std::size_t(line.size()) < kLongestLine)
            line.append(char(c));
        else
            tooLong = true;
    }
    if (!line.isEmpty())
        deliver();

    QMetaObject::invokeMethod(server, &mcp::Server::close, Qt::QueuedConnection);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // The names the app uses, because QSettings and QStandardPaths key on them.
    QCoreApplication::setOrganizationName(QStringLiteral("Climat"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("github.io"));
    QCoreApplication::setApplicationName(QStringLiteral(CLIMAT_APP_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(CLIMAT_VERSION));
    QSettings::setDefaultFormat(QSettings::IniFormat);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("The forecast, for an AI assistant that speaks the Model Context Protocol.\n\n"
                       "An assistant starts this program itself and talks to it on stdin and\n"
                       "stdout. Add it to one with, for example:\n\n"
                       "  claude mcp add climat -- climat-mcp"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption fixtureOption(
        QStringLiteral("fixture"),
        QStringLiteral("A recorded forecast at a frozen clock, no network. One of: %1")
            .arg(fixtures::names().join(QStringLiteral(", "))),
        QStringLiteral("name"));
    parser.addOption(fixtureOption);
    parser.process(app);

    const QString fixture = parser.value(fixtureOption);
    if (parser.isSet(fixtureOption) && !fixtures::exists(fixture)) {
        std::fprintf(stderr, "climat-mcp: no fixture called \"%s\". Known: %s\n",
                     qPrintable(fixture), qPrintable(fixtures::names().join(QStringLiteral(", "))));
        return kExitUsage;
    }

#ifdef Q_OS_WIN
    // A line ends in a newline alone. Text mode would write two bytes for it.
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    Engine       engine;
    mcp::Sources sources = fixture.isEmpty() ? liveSources(engine)
                                             : recordedSources(engine, fixture);
    // Read from the file each time. QSettings keeps what it read, and the app
    // may have been changed since.
    sources.preferredUnits = [] {
        QSettings ini;
        ini.sync();
        return settingskeys::chosenUnits(ini);
    };

    mcp::WeatherTools tools(std::move(sources));
    mcp::Server       server(&tools, { QStringLiteral(CLIMAT_VERSION),
                                       mcp::WeatherTools::instructions() });

    QObject::connect(&server, &mcp::Server::send, &app, [](const QByteArray &line) {
        std::fwrite(line.constData(), 1, std::size_t(line.size()), stdout);
        std::fputc('\n', stdout);
        // Nobody is reading any more, so there is nobody to answer.
        if (std::fflush(stdout) != 0)
            QCoreApplication::exit(0);
    });
    QObject::connect(&server, &mcp::Server::finished, &app, &QCoreApplication::quit,
                     Qt::QueuedConnection);

    std::thread(readLines, &server).detach();
    return QCoreApplication::exec();
}
