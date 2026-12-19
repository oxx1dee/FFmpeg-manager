#include "app/SingleInstance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>

namespace app {

SingleInstance::SingleInstance(QObject* parent) : QObject(parent)
{
    connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::onNewConnection);
}

SingleInstance::~SingleInstance()
{
    m_server.close();
}

QString SingleInstance::serverNameForCurrentUser()
{
    QString user = qEnvironmentVariable("USERNAME");
    if (user.isEmpty())
        user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = QDir::home().dirName();
    if (user.isEmpty())
        user = QStringLiteral("user");

    QString safe;
    safe.reserve(user.size());
    for (const QChar ch : user) {
        const ushort c = ch.unicode();
        const bool asciiAlnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        safe.append(asciiAlnum || c == '-' || c == '_' ? ch : QLatin1Char('_'));
    }
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(user.toUtf8(), QCryptographicHash::Sha1).toHex().left(8));
    return QStringLiteral("ffmpeg-manager-%1-%2").arg(safe, hash);
}

QString SingleInstance::serverName() const
{
    return m_name;
}

bool SingleInstance::listen(QString* error)
{
    if (m_name.isEmpty())
        m_name = serverNameForCurrentUser();
    if (m_server.listen(m_name))
        return true;

    const QString firstError = m_server.errorString();
    QLocalServer::removeServer(m_name);
    if (m_server.listen(m_name))
        return true;

    if (error) {
        const QString secondError = m_server.errorString();
        *error = secondError.isEmpty() ? firstError : secondError;
    }
    return false;
}

bool SingleInstance::sendToExisting(const QStringList& filePaths, int timeoutMs) const
{
    const QString name = m_name.isEmpty() ? serverNameForCurrentUser() : m_name;
    QLocalSocket socket;
    // ReadWrite is required on Windows: Qt's pipe writer needs a readable handle,
    // otherwise WriteOnly pipes fail in waitForBytesWritten().
    socket.connectToServer(name, QIODevice::ReadWrite);
    if (!socket.waitForConnected(timeoutMs))
        return false;

    QByteArray payload;
    for (const QString& path : filePaths) {
        if (path.isEmpty())
            continue;
        const QString absolute = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
        if (absolute.isEmpty())
            continue;
        payload.append(absolute.toUtf8());
        payload.append('\n');
    }
    if (payload.isEmpty())
        payload.append('\n');

    if (socket.write(payload) != payload.size()) {
        socket.abort();
        return false;
    }
    while (socket.bytesToWrite() > 0) {
        if (!socket.waitForBytesWritten(timeoutMs)) {
            socket.abort();
            return false;
        }
    }
    socket.disconnectFromServer();
    if (socket.state() != QLocalSocket::UnconnectedState
        && !socket.waitForDisconnected(timeoutMs)) {
        socket.abort();
        return false;
    }
    return true;
}

void SingleInstance::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QLocalSocket* socket = m_server.nextPendingConnection();
        if (!socket)
            break;
        m_buffers.insert(socket, QByteArray());
        connect(socket, &QLocalSocket::readyRead, this, &SingleInstance::onSocketReadyRead);
        connect(socket, &QLocalSocket::disconnected, this, &SingleInstance::onSocketDisconnected);
        if (socket->bytesAvailable() > 0)
            m_buffers[socket].append(socket->readAll());
    }
}

void SingleInstance::onSocketReadyRead()
{
    auto* socket = qobject_cast<QLocalSocket*>(sender());
    if (!socket)
        return;
    auto it = m_buffers.find(socket);
    if (it == m_buffers.end())
        return;
    it.value().append(socket->readAll());
}

void SingleInstance::onSocketDisconnected()
{
    auto* socket = qobject_cast<QLocalSocket*>(sender());
    if (!socket)
        return;
    auto it = m_buffers.find(socket);
    if (it == m_buffers.end()) {
        socket->deleteLater();
        return;
    }
    QByteArray payload = it.value();
    m_buffers.erase(it);
    payload.append(socket->readAll());
    socket->deleteLater();
    handlePayload(payload);
}

void SingleInstance::handlePayload(const QByteArray& payload)
{
    const QString text = QString::fromUtf8(payload);
    QStringList paths;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (!line.isEmpty() && !line.trimmed().isEmpty())
            paths.append(line);
    }
    if (paths.isEmpty())
        emit activateRequested();
    else
        emit filesReceived(paths);
}

} // namespace app
