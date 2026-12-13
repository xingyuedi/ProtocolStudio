#pragma once

#include "IProtocolPlugin.h"

#include <QObject>

/**
 * @brief Newline framed echo protocol used by tests and demos.
 *
 * Frames are separated by '\n'. Each inbound frame is preserved including its
 * delimiter; parsed["text"] contains the line without CR/LF. encode() accepts
 * `{"text": "..."}` (a newline is appended) or `{"raw": QByteArray}` (returned as-is).
 *
 * @note Thread safety: decode()/encode() run on the ChannelService thread.
 */
class ProtocolEchoPlugin : public QObject, public IProtocolPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.example.IProtocolPlugin/1.0" FILE "protocol_echo.json")
    Q_INTERFACES(IProtocolPlugin)

public:
    explicit ProtocolEchoPlugin(QObject* parent = nullptr);

    QString pluginId() const override { return QStringLiteral("protocol_echo"); }
    QString displayName() const override { return QStringLiteral("回显协议"); }
    QString version() const override { return QStringLiteral("1.0.0"); }

    bool init(const QVariantMap& cfg, QString* err) override;
    void shutdown() override;
    QList<ProtocolMessage> decode(const QString& channelId, QByteArray& buffer) override;
    QByteArray encode(const QString& channelId, const QVariantMap& input, QString* err) override;
    QWidget* createConfigWidget(QWidget* parent) override;
    QObject* asQObject() override { return this; }
};
