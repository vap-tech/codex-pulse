#include "client.h"
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QSignalBlocker>

Client::Client(QObject *parent) : QObject(parent)
{
    timeout.setSingleShot(true);
    timeout.setInterval(20000);
    connect(&timeout, &QTimer::timeout, this, [this] {
        stop();
        fail(QStringLiteral("Codex did not respond. Refresh to reconnect."));
    });
    connect(&process, &QProcess::started, this, [this] {
        send({{"id", 1}, {"method", "initialize"}, {"params", QJsonObject{
            {"clientInfo", QJsonObject{{"name", "codex_pulse"}, {"title", "Codex Pulse"}, {"version", CODEX_PULSE_VERSION}}}}}});
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, &Client::receive);
    // Drain diagnostics, but never display or persist potentially sensitive server output.
    connect(&process, &QProcess::readyReadStandardError, this, [this] { process.readAllStandardError(); });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) fail(QStringLiteral("Cannot start Codex. Check the executable in Settings."));
    });
    connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this] {
        fail(initialized ? QStringLiteral("Codex disconnected. Refresh to reconnect.")
                         : QStringLiteral("Codex exited before responding. Check that the CLI can start."));
    });
}

Client::~Client()
{
    process.disconnect(this);
    if (process.state() != QProcess::NotRunning) {
        process.closeWriteChannel();
        process.terminate();
        if (!process.waitForFinished(1000)) { process.kill(); process.waitForFinished(1000); }
    }
}

void Client::start(const QString &executable)
{
    stop();
    auto environment = QProcessEnvironment::systemEnvironment();
    const QFileInfo program(executable);
    if (program.isAbsolute()) {
        const auto directory = program.absolutePath();
        if (QFileInfo(directory + "/node").isExecutable()) {
            const auto path = environment.value("PATH");
            environment.insert("PATH", path.isEmpty() ? directory : directory + QDir::listSeparator() + path);
        }
    }
    process.setProcessEnvironment(environment);
    timeout.start();
    process.start(executable, {"app-server", "--listen", "stdio://"});
}

void Client::stop()
{
    timeout.stop();
    if (process.state() != QProcess::NotRunning) {
        const QSignalBlocker blocker(&process);
        process.kill();
        process.waitForFinished(1000);
    }
    initialized = false;
    pending = -1;
    buffer.clear();
}

void Client::send(const QJsonObject &message)
{
    process.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

void Client::refresh()
{
    if (!initialized || pending != -1) return;
    pending = nextId++;
    send({{"id", pending}, {"method", "account/rateLimits/read"}, {"params", QJsonObject{}}});
    timeout.start();
}

void Client::requestUsage(const QString &executable)
{
    if (timeout.isActive()) return;
    if (initialized) refresh();
    else start(executable);
}

void Client::fail(const QString &message)
{
    timeout.stop();
    initialized = false;
    pending = -1;
    if (onError) onError(message);
}

void Client::receive()
{
    buffer += process.readAllStandardOutput();
    if (buffer.size() > 4 * 1024 * 1024) {
        fail(QStringLiteral("Unexpected response from Codex."));
        process.kill();
        return;
    }
    qsizetype end;
    while ((end = buffer.indexOf('\n')) >= 0) {
        const auto line = buffer.left(end);
        buffer.remove(0, end + 1);
        const auto doc = QJsonDocument::fromJson(line);
        if (!doc.isObject()) continue;
        const auto msg = doc.object();
        if (msg.contains("method")) {
            if (msg.value("method") == "account/rateLimits/updated" && initialized && onUsage)
                onUsage(msg.value("params").toObject());
            else if (msg.contains("id"))
                send({{"id", msg.value("id")}, {"error", QJsonObject{{"code", -32601}, {"message", "Unsupported method"}}}});
            continue;
        }
        const int id = msg.value("id").toInt(-1);
        if (id < 0 || (id != 1 && id != pending)) continue;
        if (msg.contains("error")) {
            fail(QStringLiteral("Usage unavailable. Run ‘codex login’ and check your connection, then refresh."));
            continue;
        }
        if (!msg.value("result").isObject()) continue;
        timeout.stop();
        if (id == 1) {
            initialized = true;
            send({{"method", "initialized"}, {"params", QJsonObject{}}});
            refresh();
        } else {
            pending = -1;
            const auto result = msg.value("result").toObject();
            if (onSnapshot) onSnapshot(result);
            if (onUsage) onUsage(result);
        }
    }
}
