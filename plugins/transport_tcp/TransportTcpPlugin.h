#pragma once

#include "ITransportPlugin.h"

#include <QHash>
#include <QObject>

class QTcpSocket;

/**
 * @brief TCP client transport.
 *
 * Each channel owns one QTcpSocket. open() starts a non-blocking connect and returns
 * true when the configuration was accepted; connection success/failure is reported by
 * stateChanged(). Incoming bytes are emitted unchanged through bytesReceived().
 *
 * Configuration: `host` (default 127.0.0.1), `port` (default 9000).
 *
 * @note Thread safety: called from the ChannelService thread. Socket signals are
 *       delivered on that thread and forwarded through queued connections by the host.
 */
class TransportTcpPlugin : public QObject, public ITransportPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.example.ITransportPlugin/1.0" FILE "transport_tcp.json")
    Q_INTERFACES(ITransportPlugin)

public:
    explicit TransportTcpPlugin(QObject* parent = nullptr);
    ~TransportTcpPlugin() override;

    QString pluginId() const override { return QStringLiteral("transport_tcp"); }
    QString displayName() const override { return QStringLiteral("TCP 传输"); }
    QString version() const override { return QStringLiteral("1.0.0"); }

    bool open(const QString& channelId, const QVariantMap& cfg, QString* err) override;
    void close(const QString& channelId) override;
    bool isOpen(const QString& channelId) const override;
    bool write(const QString& channelId, const QByteArray& data, QString* err) override;
    QObject* asQObject() override { return this; }

signals:
    void bytesReceived(const QString& channelId, const QByteArray& data);
    void stateChanged(const QString& channelId, bool open, const QString& detail);

private:
    QTcpSocket* socketFor(const QString& channelId) const;
    QHash<QString, QTcpSocket*> m_sockets;
};
