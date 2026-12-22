// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Refreshes every place somebody is watching when the machine wakes up.
#pragma once

#include "snapshotservice.h"

#include <QObject>
#include <QTimer>

class WakeListener : public QObject
{
    Q_OBJECT

public:
    explicit WakeListener(SnapshotService *service)
        : QObject(service)
        , m_service(service)
    {
    }

public Q_SLOTS:
    // logind says true on the way down and false on the way up.
    void onPrepareForSleep(bool goingDown)
    {
        if (!goingDown)
            QTimer::singleShot(5000, m_service, &SnapshotService::refreshAll);
    }

private:
    SnapshotService *m_service;
};
