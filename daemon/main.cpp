// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// climat-daemon: fetches the weather once, and serves it to everything else on
// the desktop over the session bus.
//
// ============================================================================
// WHY IT IS A SEPARATE EXECUTABLE AND NOT A MODE OF THE APP
//
// Because it has to be able to run when the app is not, and it must not carry
// a GUI when it does. A widget on a desktop is useful precisely on the days
// nobody opens the weather app, and `climat --daemon` would mean linking Qt
// Quick into a process that draws nothing and paying its startup cost.
//
// It links libclimat and Qt DBus. No Gui, no Quick, no QML - and
// climat_forbid_gui() in the build file makes that a configure-time error
// rather than a rule in a document.
//
// ============================================================================
// LIFETIME
//
// Deliberately dumb: it starts, it registers, it serves, and it exits when
// told. There is no idle timeout and no auto-quit, because a daemon that
// disappears after five idle minutes is a daemon whose widgets go stale in a
// way that looks like a bug in the widget.
//
// It IS D-Bus-activatable - packaging/linux/climat-daemon.service.in - and this
// comment used to say the opposite, at length, so it is worth being clear about
// what changed and what did not.
//
// The argument was: a bus-activated process is spawned by dbus-daemon, so
// gnome-shell can never own its Wayland client and can never adopt its window.
// That is true, it was measured (docs/widgets.md, finding 1), and it rules
// activation out - for the WIDGET HOST, which is the process with a window to
// adopt. This one has no window, no Wayland connection and nothing for a shell
// to own. The constraint was carried one process too far, and the cost of
// carrying it was a desktop full of tiles that had nothing to read: the GNOME
// extension starts this daemon, and on KDE, Sway, Hyprland, Wayfire and river -
// where `climat-widget --pin` needs no extension at all - nothing did.
//
// So there are now three ways it starts, in order of how little they ask of the
// user: the bus activates it when a widget host or the extension looks for it,
// an /etc/xdg/autostart entry starts it at login where one can be installed, and
// anybody can run it by hand. All three are idempotent - see the name
// registration below, which exits 5 rather than fighting over the name.

#include "daemonadaptor.h"
#include "daemonconfig.h"
#include "snapshotservice.h"
#include "wakelistener.h"

#include "libclimat/providers/fixture/fixtureprovider.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusReply>
#include <QTimer>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ---- the same two names the app sets, and it is load-bearing ------------
    //
    // QStandardPaths::AppDataLocation is <organizationName>/<applicationName>,
    // and libclimat/cache/cachestore.cpp resolves the database under it. So
    // these two lines are not identity - they are the address of the places
    // table, and a process that gets them wrong opens a different file and
    // finds an empty world.
    //
    // Which is what happened. This said organizationName("climat") and
    // applicationName("climat-daemon"), so the daemon opened
    // ~/.local/share/climat/climat-daemon/cache.sqlite while the app wrote
    // ~/.local/share/Climat/climat/cache.sqlite. Every Subscribe answered "the
    // daemon has no such place", every tile stayed empty, and nothing was
    // wrong with either process on its own.
    //
    // It survived because every test and every screenshot of the tiles used
    // --fixture, which resolves a place out of a recorded file and never asks
    // the database anything. The one path nobody automated was the only one a
    // user takes.
    //
    // widgets/main.cpp already had this right, and says why in the same words:
    // these names are what QSettings and QStandardPaths key on, so a process
    // that wants to see what the app saved has to be the app as far as they
    // are concerned. tests/tst_widgets.cpp now asserts all three agree.
    //
    // The cost is that `--version` prints "climat 0.1.0" rather than
    // "climat-daemon 0.1.0", since QCommandLineParser reads applicationName.
    // climat-widget has spelled it that way since it was written; a process
    // says which it is in argv[0] and in --help's description, and neither of
    // those decides where the data lives.
    QCoreApplication::setOrganizationName(QStringLiteral("Climat"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("github.io"));
    QCoreApplication::setApplicationName(QStringLiteral(CLIMAT_APP_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(CLIMAT_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Fetches the weather once and serves it to Climat's widgets and tray."));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption fixtureOption(
        QStringLiteral("fixture"),
        QStringLiteral("Serve a recorded fixture at a frozen clock instead of the network. "
                       "One of: %1")
            .arg(climat::fixtures::names().join(QStringLiteral(", "))),
        QStringLiteral("name"));
    parser.addOption(fixtureOption);

    const QCommandLineOption replaceOption(
        QStringLiteral("replace"),
        QStringLiteral("Take the bus name from an already-running daemon."));
    parser.addOption(replaceOption);

    const QCommandLineOption printOption(
        QStringLiteral("print-address"),
        QStringLiteral("Print the service name, object path and interface, then exit."));
    parser.addOption(printOption);

    const QCommandLineOption dumpOption(
        QStringLiteral("dump-snapshot"),
        QStringLiteral("Print one full snapshot as JSON and exit. Needs no session bus."));
    parser.addOption(dumpOption);

    const QCommandLineOption placeOption(
        QStringLiteral("place"),
        QStringLiteral("Which place --dump-snapshot is for. Defaults to the home place."),
        QStringLiteral("id"), QStringLiteral("home"));
    parser.addOption(placeOption);

    parser.process(app);

    if (parser.isSet(printOption)) {
        std::printf("service   %s\npath      %s\ninterface %s\n", CLIMAT_DAEMON_SERVICE,
                    CLIMAT_DAEMON_PATH, CLIMAT_DAEMON_INTERFACE);
        return 0;
    }

    const QString fixtureName = parser.value(fixtureOption);
    if (!fixtureName.isEmpty() && !climat::fixtures::exists(fixtureName)) {
        std::fprintf(stderr, "climat-daemon: no fixture called \"%s\". Known: %s\n",
                     qPrintable(fixtureName),
                     qPrintable(climat::fixtures::names().join(QStringLiteral(", "))));
        return 2;
    }

    // ---- one snapshot, no bus ------------------------------------------------
    //
    // This is how tests/fixtures/wire/*.json are recorded (scripts/record-wire.sh),
    // and it is deliberately the same code path the bus serves rather than a
    // second encoder written for the purpose: a recorded fixture that came from
    // somewhere other than the daemon would drift from what the daemon actually
    // sends, and the whole value of the recording is that it does not.
    //
    // It waits for the snapshot to SETTLE, which is not the same as waiting for
    // the first one. Three fetches are in flight - the forecast, the air
    // quality and the alerts - and each publishes as it lands, so a recorder
    // that took the first non-empty answer would write a file with no
    // air-quality index and `alertsKnown: false` in it. That file would then be
    // the fixture every widget was reviewed against, and the AQI dial would
    // have been developed against a permanent dash.
    //
    // So: keep the most recent snapshot, and print it once nothing new has
    // arrived for a moment.
    if (parser.isSet(dumpOption)) {
        auto *service = new SnapshotService(&app);
        service->configure(fixtureName);

        const QString place = parser.value(placeOption);
        const QString token = service->subscribe(place, {}, -1, -1);
        if (token.isEmpty()) {
            std::fprintf(stderr, "climat-daemon: could not resolve a place called \"%s\".\n",
                         qPrintable(place));
            return 6;
        }

        auto *settled = new QTimer(&app);
        settled->setSingleShot(true);
        settled->setInterval(750);

        auto *latest = new QString;

        QObject::connect(service, &SnapshotService::snapshotChanged, &app,
                         [token, settled, latest](const QString &delivered, const QString &json) {
                             if (delivered != token)
                                 return;
                             // The cold-start publish carries no reading at all.
                             // subscribe() delivers it immediately so a widget
                             // has a shape to bind to before the first fetch
                             // lands; it is not something to record.
                             if (json.contains(QLatin1String("\"state\":\"unknown\"")))
                                 return;
                             *latest = json;
                             settled->start();
                         });

        QObject::connect(settled, &QTimer::timeout, &app, [latest]() {
            std::printf("%s\n", qPrintable(*latest));
            QCoreApplication::quit();
        });

        // Long enough for a live fetch over a slow link, and finite so that a
        // recording script cannot hang a CI job. Exiting non-zero rather than
        // writing a half-empty file is the point.
        QTimer::singleShot(30000, &app, []() {
            std::fprintf(stderr, "climat-daemon: no snapshot arrived within 30 s.\n");
            QCoreApplication::exit(7);
        });

        return QCoreApplication::exec();
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        std::fprintf(stderr,
                     "climat-daemon: there is no session bus to serve on.\n"
                     "  %s\n",
                     qPrintable(bus.lastError().message()));
        return 3;
    }

    // The service is configured *before* the name is taken, so that a client
    // which connects the instant the name appears finds a daemon that can
    // already answer rather than one still opening its cache.
    auto *service = new SnapshotService(&app);
    service->configure(fixtureName);

    new DaemonAdaptor(service);

    if (!bus.registerObject(QStringLiteral(CLIMAT_DAEMON_PATH), service)) {
        std::fprintf(stderr, "climat-daemon: could not export %s: %s\n", CLIMAT_DAEMON_PATH,
                     qPrintable(bus.lastError().message()));
        return 4;
    }

    const auto queueOption = parser.isSet(replaceOption)
        ? QDBusConnectionInterface::ReplaceExistingService
        : QDBusConnectionInterface::DontQueueService;

    // Always allowed, regardless of how this one started. The alternative is a
    // daemon that can only be upgraded by finding and killing it, and the
    // person who needs to do that is the one least likely to know how.
    const auto replacementOption = QDBusConnectionInterface::AllowReplacement;

    const QDBusReply<QDBusConnectionInterface::RegisterServiceReply> reply =
        bus.interface()->registerService(QStringLiteral(CLIMAT_DAEMON_SERVICE), queueOption,
                                         replacementOption);

    if (!reply.isValid() || reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        // The overwhelmingly common cause is a daemon already running, which is
        // not an error worth a stack trace - it is the system working.
        std::fprintf(stderr,
                     "climat-daemon: %s is already owned. Another daemon is running;\n"
                     "              pass --replace to take over from it.\n",
                     CLIMAT_DAEMON_SERVICE);
        return 5;
    }

    // --replace from another daemon. Two of them fetching the same places, one
    // with nobody to serve, is what staying would mean.
    QObject::connect(bus.interface(), &QDBusConnectionInterface::serviceUnregistered, &app,
                     [](const QString &name) {
                         if (name == QLatin1String(CLIMAT_DAEMON_SERVICE))
                             QCoreApplication::quit();
                     });

    // The session bus going away is the end of the session, and there is nobody
    // left to serve. Qt carries on without it, so this process would too.
    QDBusConnection(bus).connect(QString(), QStringLiteral("/org/freedesktop/DBus/Local"),
                                 QStringLiteral("org.freedesktop.DBus.Local"),
                                 QStringLiteral("Disconnected"), &app, SLOT(quit()));

    // The poll timer stands still while the machine sleeps, so a laptop opened
    // in the morning would show last night's weather until it next came round.
    // The network needs a moment to come back first.
    auto *woken = new WakeListener(service);
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"),
                                         QStringLiteral("/org/freedesktop/login1"),
                                         QStringLiteral("org.freedesktop.login1.Manager"),
                                         QStringLiteral("PrepareForSleep"), woken,
                                         SLOT(onPrepareForSleep(bool)));

    return QCoreApplication::exec();
}
