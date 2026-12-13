#pragma once

#include "ITransportPlugin.h"

#include <QHash>
#include <QObject>

class QSerialPort;

/**
 * @brief Serial-port transport based on QSerialPort.
 *
 * Configuration keys: `portName` (or `port`), `baudRate` (default 115200),
 * `dataBits` (5..8, default 8), `parity` (none/even/odd/mark/space),
 * `stopBits` (1/1.5/2) and `flowControl` (none/hardware/software).
 *
 * @note Thread safety: called from the ChannelService thread. QSerialPort notifications
 *       are delivered on that thread and forwarded through queued host connections.
 */
class TransportSerialPlugin : public QObject, public ITransportPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.example.ITransportPlugin/1.0" FILE "transport_serial.json")
    Q_INTERFACES(ITransportPlugin)

public:
    explicit TransportSerialPlugin(QObject* parent = nullptr);
    ~TransportSerialPlugin() override;

    QString pluginId() const override { return QStringLiteral("transport_serial"); }
    QString displayName() const override { return QStringLiteral("串口传输"); }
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
    QSerialPort* portFor(const QString& channelId) const;
    QHash<QString, QSerialPort*> m_ports;
};
