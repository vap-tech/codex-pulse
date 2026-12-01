#include "localusage.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdlib>
#include <iostream>

static void check(bool ok, const char *why)
{
    if (!ok) { std::cerr << why << '\n'; std::exit(1); }
}
static QByteArray record(const QDateTime &at, double used, qint64 reset, const QString &id = "codex")
{
    return QJsonDocument(QJsonObject{{"timestamp", at.toString(Qt::ISODateWithMs)}, {"type", "event_msg"},
        {"payload", QJsonObject{{"type", "token_count"}, {"rate_limits", QJsonObject{
            {"limit_id", id}, {"primary", QJsonObject{{"used_percent", used}, {"window_minutes", 300}, {"resets_at", reset}}},
            {"secondary", QJsonObject{{"used_percent", 41}, {"window_minutes", 10080}, {"resets_at", reset + 604800}}}}}}}}).toJson(QJsonDocument::Compact);
}
static void write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    check(file.open(QIODevice::WriteOnly), "Create fixture");
    check(file.write(data) == data.size(), "Write fixture");
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    check(dir.isValid(), "Temporary directory");
    const auto now = QDateTime::currentDateTimeUtc();
    const auto reset = now.toSecsSinceEpoch() + 7200;
    const auto home = dir.path();
    check(!readLocalUsage(home, now).usage.available(), "Missing logs are unavailable");
    write(home + "/auth.json", "not a credential; this file must remain untouched");
    const auto path = home + "/sessions/2026/12/01/session.jsonl";
    const auto data = record(now.addSecs(-60), 37, reset) + '\n' + QByteArray(100000, 'x') + '\n'
        + record(now, 99, reset, "other-model") + '\n' + R"({"partial":)";
    write(path, data);
    auto snapshot = readLocalUsage(home, now);
    check(snapshot.usage.primary && snapshot.usage.primary->left == 63, "Find local quota across blocks, other buckets and incomplete lines");
    check(snapshot.usage.secondary && snapshot.usage.secondary->left == 59, "Read weekly local quota");
    check(snapshot.recordedAt == now.addSecs(-60) && !snapshot.stale, "Keep original recording time");
    QFile original(path); check(original.open(QIODevice::ReadOnly), "Read fixture");
    check(original.readAll() == data, "Local sessions are never modified"); original.close();
    write(home + "/archived_sessions/archived.jsonl", record(now.addSecs(-30), 50, reset));
    write(home + "/sessions/old.jsonl", record(now.addSecs(-3600), 90, reset) + '\n');
    snapshot = readLocalUsage(home, now);
    check(snapshot.usage.primary->left == 50, "Pick freshest timestamp across archived and active sessions, not newest file mtime");
    qputenv("CODEX_HOME", home.toUtf8());
    check(codexHome() == home, "Respect CODEX_HOME");
    snapshot = readLocalUsage(home, now.addSecs(1800));
    check(snapshot.stale && snapshot.usage.available(), "Retain but mark old snapshots stale");
    snapshot = readLocalUsage(home, now.addSecs(7201));
    check(snapshot.usage.primary && snapshot.usage.primary->left == 100 && snapshot.usage.primary->resetsAt == 0
        && snapshot.usage.secondary && snapshot.usage.secondary->left == 59, "Elapsed window is full with no countdown; future window is unchanged");
    snapshot = readLocalUsage(home, now.addDays(8));
    check(snapshot.usage.state() == State::Normal && snapshot.usage.secondary->resetsAt == 0 && snapshot.stale,
        "Elapsed limits remain readable and oldest observations still show as stale");
    write(home + "/sessions/latest.jsonl", record(now.addSecs(-1), 0, reset) + '\n');
    snapshot = readLocalUsage(home, now);
    check(snapshot.usage.primary && snapshot.usage.primary->left == 100, "Zero usage is valid");
    return 0;
}
