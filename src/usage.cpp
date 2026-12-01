#include "usage.h"
#include <algorithm>
#include <cmath>

static std::optional<Window> parseWindow(const QJsonValue &value)
{
    if (!value.isObject()) return std::nullopt;
    const auto o = value.toObject();
    const auto used = o.value("usedPercent");
    if (!used.isDouble() || !std::isfinite(used.toDouble()) || used.toDouble() < 0 || used.toDouble() > 100)
        return std::nullopt;
    return Window{100.0 - used.toDouble(), o.value("windowDurationMins").toInt(),
                  static_cast<qint64>(o.value("resetsAt").toDouble())};
}

Usage parseUsage(const QJsonObject &result)
{
    auto snapshot = result.value("rateLimits").toObject();
    const auto buckets = result.value("rateLimitsByLimitId").toObject();
    if (buckets.value("codex").isObject()) snapshot = buckets.value("codex").toObject();
    return {parseWindow(snapshot.value("primary")), parseWindow(snapshot.value("secondary"))};
}

State Usage::state(int low, int critical) const
{
    if (!available()) return State::Offline;
    double left = 100;
    if (primary) left = std::min(left, primary->left);
    if (secondary) left = std::min(left, secondary->left);
    if (left <= critical) return State::Critical;
    if (left <= low) return State::Low;
    return State::Normal;
}

QString windowLabel(const std::optional<Window> &window, const QString &fallback)
{
    if (!window || window->minutes <= 0) return fallback;
    const int mins = window->minutes;
    if (mins == 10080) return QStringLiteral("Weekly limit");
    if (mins % 1440 == 0) return QStringLiteral("%1-day limit").arg(mins / 1440);
    if (mins % 60 == 0) return QStringLiteral("%1-hour limit").arg(mins / 60);
    return QStringLiteral("%1-minute limit").arg(mins);
}
