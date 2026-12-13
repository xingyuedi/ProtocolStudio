#include "TransportTcpPlugin.h"

#include <QAbstractSocket>
#include <QTcpSocket>

TransportTcpPlugin::TransportTcpPlugin(QObject* parent)
    : QObject(parent)
{
}

TransportTcpPlugin::~TransportTcpPlugin()
{
    const QList<QTcpSocket*> sockets = m_sockets.values();
    m_sockets.clear();
    for (QTcpSocket* socket : sockets) {
        socket->abort();
        delete socket;
    }
}

QTcpSocket* TransportTcpPlugin::socketFor(const QString& channelId) const
{
    return m_sockets.value(channelId, nullptr);
}

bool TransportTcpPlugin::open(const QString& channelId, const QVariantMap& cfg, QString* err)
{
    if (channelId.isEmpty()) {
        if (err) {
            *err = QStringLiteral("通道 ID 不能为空");
        }
        return false;
    }

    const QString host = cfg.value(QStringLiteral("host"), QStringLiteral("127.0.0.1"))
                             .toString().trimmed();
    bool portOk = false;
    const int port = cfg.value(QStringLiteral("port"), 9000).toInt(&portOk);
    if (host.isEmpty() || !portOk || port < 1 || port > 65535) {
        if (err) {
            *err = QStringLiteral("TCP 传输需要主机和 1..65535 的端口");
        }
        return false;
    }

    QTcpSocket* existing = socketFor(channelId);
    if (existing) {
        if (existing->state() == QAbstractSocket::ConnectedState) {
            return true;
        }
        existing->abort();
        m_sockets.remove(channelId);
        existing->deleteLater();
    }

    auto* socket = new QTcpSocket(this);
    m_sockets.insert(channelId, socket);

    connect(socket, &QTcpSocket::connected, this, [this, channelId] {
        emit stateChanged(channelId, true, QStringLiteral("已连接"));
    });
    connect(socket, &QTcpSocket::disconnected, this, [this, channelId] {
        emit stateChanged(channelId, false, QStringLiteral("连接已断开"));
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, channelId, socket] {
        const QByteArray data = socket->readAll();
        if (!data.isEmpty()) {
            emit bytesReceived(channelId, data);
        }
    });
    connect(socket, &QAbstractSocket::errorOccurred, this,
            [this, channelId](QAbstractSocket::SocketError) {
                QTcpSocket* current = socketFor(channelId);
                emit stateChanged(channelId, false,
                                  current ? current->errorString()
                                          : QStringLiteral("套接字错误"));
            });

    emit stateChanged(channelId, false, QStringLiteral("连接中"));
    socket->connectToHost(host, static_cast<quint16>(port));
    return true;
}

void TransportTcpPlugin::close(const QString& channelId)
{
    QTcpSocket* socket = m_sockets.take(channelId);
    if (!socket) {
        return;
    }
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
    emit stateChanged(channelId, false, QStringLiteral("已关闭"));
}

bool TransportTcpPlugin::isOpen(const QString& channelId) const
{
    QTcpSocket* socket = socketFor(channelId);
    return socket && socket->state() == QAbstractSocket::ConnectedState;
}

bool TransportTcpPlugin::write(const QString& channelId, const QByteArray& data, QString* err)
{
    QTcpSocket* socket = socketFor(channelId);
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        if (err) {
            *err = QStringLiteral("TCP 通道“%1”未连接").arg(channelId);
        }
        return false;
    }
    const qint64 written = socket->write(data);
    if (written < 0) {
        if (err) {
            *err = socket->errorString();
        }
        return false;
    }
    socket->flush();
    if (written != data.size()) {
        if (err) {
            *err = QStringLiteral("TCP 套接字仅接受 %1/%2 字节")
                       .arg(written)
                       .arg(data.size());
        }
        return false;
    }
    return true;
}
