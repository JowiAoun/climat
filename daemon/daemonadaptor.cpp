// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonadaptor.h"

#include "libclimat/wire/snapshot.h"
#include "snapshotservice.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>

DaemonAdaptor::DaemonAdaptor(SnapshotService *service)
    : QDBusAbstractAdaptor(service)
    , m_service(service)
    , m_clients(new QDBusServiceWatcher(this))
{
    // The service speaks QByteArray and the bus speaks QString; the conversion
    // is here rather than in the service so that nothing below this file knows
    // there is a bus at all.
    connect(service, &SnapshotService::snapshotChanged, this, &DaemonAdaptor::SnapshotChanged);
    connect(service, &SnapshotService::placesChanged, this, &DaemonAdaptor::PlacesChanged);

    m_clients->setConnection(QDBusConnection::sessionBus());
    m_clients->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_clients, &QDBusServiceWatcher::serviceUnregistered, this,
            [this](const QString &client) {
                const QStringList tokens = m_tokensByClient.values(client);
                for (const QString &token : tokens)
                    m_service->unsubscribe(token);
                m_tokensByClient.remove(client);
                m_clients->removeWatchedService(client);
            });
}

int DaemonAdaptor::SchemaVersion() const
{
    return climat::wire::kSchemaVersion;
}

QString DaemonAdaptor::GetSnapshot(const QString    &placeId,
                                   const QStringList &fields,
                                   int                hours,
                                   int                days)
{
    return QString::fromUtf8(m_service->snapshot(placeId, fields, hours, days));
}

QString DaemonAdaptor::Subscribe(const QString    &placeId,
                                 const QStringList &fields,
                                 int                hours,
                                 int                days,
                                 const QDBusMessage &call)
{
    const QString token = m_service->subscribe(placeId, fields, hours, days);
    if (!token.isEmpty() && !call.service().isEmpty()) {
        if (!m_tokensByClient.contains(call.service()))
            m_clients->addWatchedService(call.service());
        m_tokensByClient.insert(call.service(), token);
    }
    return token;
}

bool DaemonAdaptor::Unsubscribe(const QString &token)
{
    for (auto it = m_tokensByClient.begin(); it != m_tokensByClient.end(); ++it) {
        if (it.value() == token) {
            m_tokensByClient.erase(it);
            break;
        }
    }
    return m_service->unsubscribe(token);
}

void DaemonAdaptor::RequestRefresh(const QString &placeId)
{
    m_service->requestRefresh(placeId);
}

QString DaemonAdaptor::ListWidgets()
{
    return QString::fromUtf8(m_service->catalogue());
}

QStringList DaemonAdaptor::ListPlaces()
{
    return m_service->placeIds();
}

QString DaemonAdaptor::DescribePlaces()
{
    return QString::fromUtf8(m_service->describePlaces());
}
