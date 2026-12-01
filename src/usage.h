#pragma once
#include <QJsonObject>
#include <QList>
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
    Usage at(qint64 now) const;
};
Usage parseUsage(const QJsonObject &result);
QString windowLabel(const std::optional<Window> &window, const QString &fallback);
struct ResetCredit {
    QString title;
    std::optional<qint64> expiresAt; // 0 is an explicit no-expiry date.
};
struct ResetCredits {
    qint64 availableCount;
    QList<ResetCredit> details;
    qint64 availableAt(qint64 now) const;
};
std::optional<ResetCredits> parseResetCredits(const QJsonObject &result);
QString expiryCountdown(qint64 seconds);
