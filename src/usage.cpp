#include "usage.h"
#include <QJsonArray>
#include <QSet>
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
                  o.value("resetsAt").toInteger()};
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

Usage Usage::at(qint64 now) const
{
    auto current = *this;
    for (auto *window : {&current.primary, &current.secondary}) {
        if (*window && (*window)->resetsAt > 0 && (*window)->resetsAt <= now) {
            (*window)->left = 100;
            (*window)->resetsAt = 0;
        }
    }
    return current;
}

std::optional<ResetCredits> parseResetCredits(const QJsonObject &result)
{
    const auto summary = result.value("rateLimitResetCredits").toObject();
    const auto count = summary.value("availableCount").toInteger(-1);
    if (count < 0) return std::nullopt;
    ResetCredits resets{count, {}};
    QSet<QString> seen;
    for (const auto &entry : summary.value("credits").toArray()) {
        if (resets.details.size() >= count) break;
        const auto credit = entry.toObject();
        if (credit.value("status") != "available") continue;
        const auto id = credit.value("id").toString();
        if (!id.isEmpty()) {
            if (seen.contains(id)) continue;
            seen.insert(id);
        }
        auto title = credit.value("title").toString().trimmed();
        if (title.isEmpty()) title = "Codex usage reset";
        const auto expires = credit.value("expiresAt");
        const auto timestamp = expires.toInteger(-1);
        std::optional<qint64> expiry;
        if (expires.isNull()) expiry = 0;
        else if (timestamp > 0 && timestamp <= 253402300799LL) expiry = timestamp;
        resets.details.append({title, expiry});
    }
    std::stable_sort(resets.details.begin(), resets.details.end(), [](const ResetCredit &a, const ResetCredit &b) {
        const auto dated = [](const ResetCredit &c) { return c.expiresAt.value_or(0) > 0; };
        if (dated(a) != dated(b)) return dated(a);
        return dated(a) && *a.expiresAt < *b.expiresAt;
    });
    return resets;
}

qint64 ResetCredits::availableAt(qint64 now) const
{
    const auto expired = std::count_if(details.begin(), details.end(), [now](const ResetCredit &credit) {
        return credit.expiresAt && *credit.expiresAt > 0 && *credit.expiresAt <= now;
    });
    return qMax<qint64>(0, availableCount - expired);
}

QString expiryCountdown(qint64 seconds)
{
    if (seconds < 60) return QStringLiteral("%1s").arg(seconds);
    const auto minutes = seconds / 60 + (seconds % 60 != 0);
    const auto days = minutes / 1440;
    const auto hours = minutes % 1440 / 60;
    if (days) return QStringLiteral("%1d %2h %3m").arg(days).arg(hours).arg(minutes % 60);
    if (hours) return QStringLiteral("%1h %2m").arg(hours).arg(minutes % 60);
    return QStringLiteral("%1m").arg(minutes);
}
