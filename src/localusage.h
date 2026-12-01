#pragma once
#include "usage.h"
#include <QDateTime>

struct LocalSnapshot {
    Usage usage;
    QDateTime recordedAt;
    QString error;
    bool stale = false;
};

QString codexHome();
LocalSnapshot readLocalUsage(const QString &home, const QDateTime &now = QDateTime::currentDateTimeUtc());
