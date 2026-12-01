#include "usage.h"
#include <QJsonDocument>
#include <iostream>
#include <cstdlib>

static void check(bool ok, const char *description)
{
    if (!ok) { std::cerr << description << '\n'; std::exit(1); }
}
static Usage parse(const QByteArray &json) { return parseUsage(QJsonDocument::fromJson(json).object()); }
int main()
{
    auto u = parse(R"({"rateLimits":{"primary":{"usedPercent":24,"windowDurationMins":300},"secondary":{"usedPercent":76,"windowDurationMins":10080,"resetsAt":1800000000}}})");
    check(u.primary && u.primary->left == 76 && u.secondary->left == 24, "Convert used to remaining");
    check(u.state() == State::Low, "Choose the more constrained window");
    check(u.secondary->resetsAt == 1800000000, "Retain reset timestamp");
    check(windowLabel(u.primary, {}) == "5-hour limit", "Use window duration");
    check(windowLabel(u.secondary, {}) == "Weekly limit", "Label weekly quota");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":90}}})").state() == State::Critical, "Critical boundary inclusive");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":75}}})").state() == State::Low, "Low boundary inclusive");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":0}}})").state() == State::Normal, "Unused quota");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":100}}})").primary->left == 0, "Exhausted quota");
    check(parse(R"({"rateLimits":{"primary":null,"secondary":null}})").state() == State::Offline, "Missing windows aren't 100 percent");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":"0"},"secondary":{"usedPercent":101}}})").state() == State::Offline, "Reject malformed percentages");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":-1}}})").state() == State::Offline, "Reject negative usage");
    check(parse(R"({"rateLimits":{"primary":{"usedPercent":99}},"rateLimitsByLimitId":{"codex":{"primary":{"usedPercent":10}}}})").primary->left == 90, "Prefer codex bucket over legacy view");
    check(parse("{}").state() == State::Offline, "Empty response");
    constexpr qint64 now = 1800000000;
    const auto idle = parse(R"({"rateLimits":{"primary":{"usedPercent":0,"resetsAt":null},"secondary":null}})").at(now);
    check(idle.primary && idle.primary->left == 100 && idle.primary->resetsAt == 0 && !idle.secondary,
        "Idle quota shows 100 percent without inventing a missing window");
    const auto rollover = Usage{Window{15, 300, now}, Window{70, 10080, 0}}.at(now);
    check(rollover.primary && rollover.primary->left == 100 && rollover.primary->resetsAt == 0 && rollover.secondary->left == 70,
        "Elapsed timer rolls over; missing timer alone doesn't change usage");
    const auto credits = parseResetCredits(QJsonDocument::fromJson(R"({"rateLimitResetCredits":{"availableCount":5,"credits":[
        {"id":"a","status":"available","title":"Full reset","expiresAt":1800001200},
        {"id":"b","status":"available","expiresAt":1800000600},
        {"id":"b","status":"available","expiresAt":1800000600},
        {"id":"c","status":"redeemed","expiresAt":1800000001},
        {"id":"d","status":"available","expiresAt":null},
        {"id":"e","status":"available"}]}})").object());
    check(credits && credits->details.size() == 4 && credits->availableAt(now) == 5, "Use backend count even for capped details and skip duplicates or redeemed rows");
    check(credits->details[0].expiresAt == now + 600 && credits->details[1].expiresAt == now + 1200, "Soonest expiry comes first");
    check(credits->details[2].expiresAt == 0 && !credits->details[3].expiresAt, "Distinguish no expiry and missing expiry");
    check(credits->availableAt(now + 600) == 4 && credits->availableAt(now + 1200) == 3, "Drop known expired resets at the exact boundary");
    check(!parseResetCredits({}) && parseResetCredits({{"rateLimitResetCredits", QJsonObject{{"availableCount", 0}}}})->availableCount == 0,
        "Explicit zero differs from missing summary");
    check(expiryCountdown(59) == "59s" && expiryCountdown(183900) == "2d 3h 5m", "Expiry countdown formatting");
    return 0;
}
