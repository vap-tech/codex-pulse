#include "localusage.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <algorithm>

QString codexHome()
{
    const auto configured = qEnvironmentVariable("CODEX_HOME");
    return configured.isEmpty() ? QDir::homePath() + "/.codex" : configured;
}

static std::optional<LocalSnapshot> parseRecord(const QByteArray &line)
{
    // Discard ordinary conversation records before parsing their contents.
    if (!line.contains("rate_limits") || !line.contains("token_count")) return std::nullopt;
    const auto record = QJsonDocument::fromJson(line).object();
    const auto payload = record.value("payload").toObject();
    if (record.value("type") != "event_msg" || payload.value("type") != "token_count") return std::nullopt;
    const auto limits = payload.value("rate_limits").toObject();
    const auto id = limits.value("limit_id");
    if (limits.isEmpty() || (id.isString() && id.toString() != "codex")) return std::nullopt;
    const auto recorded = QDateTime::fromString(record.value("timestamp").toString(), Qt::ISODateWithMs);
    if (!recorded.isValid()) return std::nullopt;
    QJsonObject normalized;
    for (const auto *name : {"primary", "secondary"}) {
        const auto window = limits.value(name).toObject();
        if (!window.isEmpty()) normalized.insert(name, QJsonObject{
            {"usedPercent", window.value("used_percent")},
            {"windowDurationMins", window.value("window_minutes")},
            {"resetsAt", window.value("resets_at")}});
    }
    auto usage = parseUsage({{"rateLimits", normalized}});
    if (!usage.available()) return std::nullopt;
    return LocalSnapshot{usage, recorded, {}, false};
}

static std::optional<LocalSnapshot> latestRecord(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    // Read backwards: recent quota events are near the tail even in large sessions.
    qint64 position = file.size();
    QByteArray pending;
    bool oversized = false;
    while (position > 0) {
        const qint64 length = qMin<qint64>(position, 64 * 1024);
        position -= length;
        if (!file.seek(position)) break;
        const auto chunk = file.read(length);
        if (chunk.size() != length) break;
        pending.prepend(chunk);
        qsizetype end;
        while ((end = pending.lastIndexOf('\n')) >= 0) {
            const auto line = pending.mid(end + 1);
            pending.truncate(end);
            if (!oversized) {
                if (auto snapshot = parseRecord(line)) return snapshot;
            }
            oversized = false;
        }
        // A huge prompt/tool record is irrelevant; skip it without unbounded memory.
        if (pending.size() > 8 * 1024 * 1024) { pending.clear(); oversized = true; }
    }
    return oversized ? std::nullopt : parseRecord(pending);
}

LocalSnapshot readLocalUsage(const QString &home, const QDateTime &now)
{
    QList<QFileInfo> files;
    for (const auto *directory : {"sessions", "archived_sessions"}) {
        QDirIterator entries(QDir(home).filePath(directory), {"*.jsonl"}, QDir::Files, QDirIterator::Subdirectories);
        while (entries.hasNext()) { entries.next(); files.append(entries.fileInfo()); }
    }
    std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) { return a.lastModified() > b.lastModified(); });
    LocalSnapshot best;
    for (const auto &file : files) {
        // Older unmodified files cannot contain a newer recorded event.
        if (best.recordedAt.isValid() && file.lastModified() < best.recordedAt) break;
        const auto snapshot = latestRecord(file.absoluteFilePath());
        if (snapshot && (!best.recordedAt.isValid() || snapshot->recordedAt > best.recordedAt)) best = *snapshot;
    }
    if (!best.recordedAt.isValid()) {
        best.error = "No local Codex usage snapshot. Use Codex, then refresh.";
        return best;
    }
    // A passed reset doesn't prove a new allowance is available. Wait for a new event.
    for (auto *window : {&best.usage.primary, &best.usage.secondary}) {
        if (*window && (*window)->resetsAt > 0 && (*window)->resetsAt <= now.toSecsSinceEpoch()) window->reset();
    }
    best.stale = best.recordedAt.secsTo(now) > 15 * 60;
    if (!best.usage.available()) best.error = "Local usage windows have expired. Use Codex, then refresh.";
    return best;
}
