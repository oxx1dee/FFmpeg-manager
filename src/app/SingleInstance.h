#pragma once

#include <QByteArray>
#include <QHash>
#include <QLocalServer>
#include <QObject>
#include <QString>
#include <QStringList>

class QLocalSocket;

namespace app {

class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(QObject* parent = nullptr);
    ~SingleInstance() override;

    static QString serverNameForCurrentUser();

    QString serverName() const;
    bool listen(QString* error = nullptr);
    bool sendToExisting(const QStringList& filePaths, int timeoutMs = 1000) const;

signals:
    void filesReceived(const QStringList& paths);
    void activateRequested();

private:
    void onNewConnection();
    void onSocketReadyRead();
    void onSocketDisconnected();
    void handlePayload(const QByteArray& payload);

    QLocalServer m_server;
    QString m_name;
    QHash<QLocalSocket*, QByteArray> m_buffers;
};

} // namespace app
