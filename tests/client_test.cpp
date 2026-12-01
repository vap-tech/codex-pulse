#include "client.h"
#include <QCoreApplication>
#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2) return 1;
    Client client;
    int updates = 0;
    int snapshots = 0;
    int stage = 0;
    bool done = false;
    const auto fixture = QString::fromLocal8Bit(argv[1]);
    client.onSnapshot = [&](const QJsonObject &o) {
        if (o.value("rateLimitResetCredits").toObject().value("availableCount").toInt() != 3) {
            std::cerr << "Missing reset credit summary on full read\n";
            app.exit(1);
        }
        ++snapshots;
    };
    client.onUsage = [&](const QJsonObject &o) {
        if (stage != 0 || !o.contains("rateLimits")) { app.exit(1); return; }
        if (++updates == 1) client.refresh();
        if (updates == 3) {
            if (snapshots != 2) { std::cerr << "Only full reads carry reset credits\n"; app.exit(1); return; }
            // Restart outside the receive callback, so old buffered messages can't leak.
            QTimer::singleShot(0, &app, [&] {
                stage = 1;
                qputenv("PULSE_FAKE_ERROR", "1");
                client.start(fixture);
            });
        }
    };
    client.onError = [&](const QString &) {
        if (stage == 1) {
            QTimer::singleShot(0, &app, [&] {
                stage = 3;
                client.start("/nonexistent/codex-pulse-test-executable");
            });
        } else if (stage == 3) {
            done = true; app.exit(0);
        } else {
            std::cerr << "Unexpected disconnect\n"; app.exit(1);
        }
    };
    QTimer::singleShot(8000, &app, [&] { std::cerr << "Protocol test timed out\n"; app.exit(1); });
    client.requestUsage(fixture);
    client.requestUsage(fixture); // A second request while connecting must reuse the in-flight read.
    const int result = app.exec();
    return done ? result : 1;
}
