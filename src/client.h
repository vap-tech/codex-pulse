#pragma once
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QJsonObject>
#include <functional>

// Only initializes the protocol and reads quota data. Never starts a Codex turn.
class Client : public QObject {
public:
    explicit Client(QObject *parent = nullptr);
    ~Client() override;
    void start(const QString &executable);
    void stop();
    void refresh();
    void requestUsage(const QString &executable);
    std::function<void(const QJsonObject &)> onUsage;
    std::function<void(const QJsonObject &)> onSnapshot;
    std::function<void(const QString &)> onError;
private:
    void send(const QJsonObject &message);
    void receive();
    void fail(const QString &message);
    QProcess process;
    QTimer timeout;
    QByteArray buffer;
    bool initialized = false;
    int nextId = 2;
    int pending = -1;
};
