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
    Usage resets{Window{50, 300, now + 7200}, Window{10, 10080, now + 3600}};
    auto next = nextReset(resets, now);
    check(next && next->at == now + 3600 && next->label == "Weekly limit", "Choose the nearest reset, regardless of window length or remaining quota");
    next = nextReset(resets, now + 3600);
    check(next && next->label == "5-hour limit", "Move to the next future reset when the first passes");
    check(!nextReset(resets, now + 7200), "Elapsed reset times never imply a new allowance");
    check(!nextReset({}, now), "Missing windows have no next reset");
    resets = {Window{50, 300, 0}, Window{10, 10080, now + 7200}};
    check(nextReset(resets, now)->label == "Weekly limit", "Skip unknown reset time");
    resets = {Window{50, 300, now + 60}, Window{10, 10080, now + 60}};
    check(nextReset(resets, now)->label == "5-hour limit", "Tied reset times choose primary consistently");
    check(resetCountdown(0) == "Due now", "Countdown at boundary");
    check(resetCountdown(59) == "in 59s", "Count seconds in the final minute");
    check(resetCountdown(1) == "in 1s", "Last second stays positive");
    check(resetCountdown(60) == "in 1m", "Exact minute");
    check(resetCountdown(61) == "in 2m", "Round up remaining minutes");
    check(resetCountdown(7200) == "in 2h 0m", "Hour countdown");
    check(resetCountdown(183900) == "in 2d 3h 5m", "Multi-day countdown");
    return 0;
}
