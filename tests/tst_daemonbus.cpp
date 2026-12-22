// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// climat-daemon as its clients see it: a real process on a private session bus
// (scripts/dbus-test.sh), serving a recorded fixture.
#include <QtTest>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include "daemonconfig.h"

class TestDaemonBus : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void heard(const QString &token, const QString &) { m_heard.append(token); }

private slots:
    void initTestCase();
    void theFirstReadingCanBeAskedFor();
    void placesComeWithTheirNames();
    void aClientThatLeavesIsForgotten();
    void replaceEndsTheOneBefore();

private:
    static bool owned()
    {
        return QDBusConnection::sessionBus().interface()->isServiceRegistered(
            QStringLiteral(CLIMAT_DAEMON_SERVICE));
    }

    static QDBusMessage call(const QDBusConnection &bus, const QString &method,
                             const QVariantList &arguments = {})
    {
        QDBusMessage message = QDBusMessage::createMethodCall(
            QStringLiteral(CLIMAT_DAEMON_SERVICE), QStringLiteral(CLIMAT_DAEMON_PATH),
            QStringLiteral(CLIMAT_DAEMON_INTERFACE), method);
        message.setArguments(arguments);
        return bus.call(message);
    }

    QProcess    m_daemon;
    QStringList m_heard;
};

void TestDaemonBus::initTestCase()
{
    m_daemon.setProcessChannelMode(QProcess::ForwardedChannels);
    m_daemon.start(QStringLiteral(CLIMAT_DAEMON_BINARY),
                   { QStringLiteral("--fixture"), QStringLiteral("toronto") });
    QVERIFY(m_daemon.waitForStarted());
    QTRY_VERIFY(owned());

    QVERIFY(QDBusConnection::sessionBus().connect(
        QStringLiteral(CLIMAT_DAEMON_SERVICE), QStringLiteral(CLIMAT_DAEMON_PATH),
        QStringLiteral(CLIMAT_DAEMON_INTERFACE), QStringLiteral("SnapshotChanged"), this,
        SLOT(heard(QString, QString))));
}

void TestDaemonBus::theFirstReadingCanBeAskedFor()
{
    const auto temperature = [] {
        const QDBusMessage reply =
            call(QDBusConnection::sessionBus(), QStringLiteral("GetSnapshot"),
                 { QStringLiteral("home"), QStringList{ QStringLiteral("current.temperature") }, 0, 0 });
        return QJsonDocument::fromJson(reply.arguments().value(0).toString().toUtf8())
            .object().value(QStringLiteral("current")).toObject()
            .value(QStringLiteral("temperature"));
    };
    QTRY_VERIFY(temperature().isDouble());
}

void TestDaemonBus::placesComeWithTheirNames()
{
    const QDBusMessage reply =
        call(QDBusConnection::sessionBus(), QStringLiteral("DescribePlaces"));
    const QJsonArray places =
        QJsonDocument::fromJson(reply.arguments().value(0).toString().toUtf8()).array();
    QCOMPARE(places.size(), 1);
    QCOMPARE(places.at(0).toObject().value(QStringLiteral("label")).toString(),
             QStringLiteral("Toronto, Ontario"));
}

void TestDaemonBus::aClientThatLeavesIsForgotten()
{
    const QVariantList request{ QStringLiteral("home"),
                                QStringList{ QStringLiteral("current.temperature") }, 0, 0 };
    const QString mine = call(QDBusConnection::sessionBus(), QStringLiteral("Subscribe"), request)
                             .arguments().value(0).toString();
    QVERIFY(!mine.isEmpty());

    QString theirs;
    {
        const QDBusConnection other =
            QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("other"));
        theirs = call(other, QStringLiteral("Subscribe"), request).arguments().value(0).toString();
        QVERIFY(!theirs.isEmpty());

        m_heard.clear();
        call(QDBusConnection::sessionBus(), QStringLiteral("RequestRefresh"), { QStringLiteral("home") });
        QTRY_VERIFY(m_heard.contains(theirs));
    }

    // Gone without an Unsubscribe, which is how a crash looks from the bus.
    QDBusConnection::disconnectFromBus(QStringLiteral("other"));
    QTest::qWait(200);

    m_heard.clear();
    call(QDBusConnection::sessionBus(), QStringLiteral("RequestRefresh"), { QStringLiteral("home") });
    QTRY_VERIFY(m_heard.contains(mine));
    QVERIFY(!m_heard.contains(theirs));
}

void TestDaemonBus::replaceEndsTheOneBefore()
{
    QProcess next;
    next.start(QStringLiteral(CLIMAT_DAEMON_BINARY),
               { QStringLiteral("--fixture"), QStringLiteral("toronto"), QStringLiteral("--replace") });
    QVERIFY(next.waitForStarted());

    QTRY_COMPARE(m_daemon.state(), QProcess::NotRunning);
    QCOMPARE(m_daemon.exitCode(), 0);
    QVERIFY(owned());

    next.terminate();
    QVERIFY(next.waitForFinished());
}

QTEST_GUILESS_MAIN(TestDaemonBus)
#include "tst_daemonbus.moc"
