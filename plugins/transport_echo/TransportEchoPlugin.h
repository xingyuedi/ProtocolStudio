#pragma once

#include "ITransportPlugin.h"

#include <QHash>
#include <QObject>

/**
 * @brief Loopback transport used by tests and for UI experimentation.
 *
 * Every successful write() is emitted verbatim through bytesReceived(). The plugin is
 * deliberately simple and has no platform dependencies.
 *
 * @note Thread safety: QObject methods are called on the channel thread.
 */
class TransportEchoPlugin : public QObject, public ITransportPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.example.ITransportPlugin/1.0" FILE "transport_echo.json")
    Q_INTERFACES(ITransportPlugin)

public:
    explicit TransportEchoPlugin(QObject* parent = nullptr);

    QString pluginId() const override { return QStringLiteral("transport_echo"); }
    QString displayName() const override { return QStringLiteral("回环传输"); }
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
    QHash<QString, bool> m_open;
};
