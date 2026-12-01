#pragma once
#include <QJsonObject>
#include <QString>
#include <optional>

enum class State { Normal, Low, Critical, Offline };
struct Window {
    double left;
    int minutes;
    qint64 resetsAt;
};
struct Usage {
    std::optional<Window> primary;
    std::optional<Window> secondary;
    State state(int low = 25, int critical = 10) const;
    bool available() const { return primary.has_value() || secondary.has_value(); }
};
Usage parseUsage(const QJsonObject &result);
QString windowLabel(const std::optional<Window> &window, const QString &fallback);
struct Reset {
    qint64 at;
    QString label;
};
std::optional<Reset> nextReset(const Usage &usage, qint64 now);
QString resetCountdown(qint64 seconds);
