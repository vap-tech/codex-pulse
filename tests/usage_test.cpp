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
    return 0;
}
