#include "ProtocolEchoPlugin.h"

#include <QDateTime>

ProtocolEchoPlugin::ProtocolEchoPlugin(QObject* parent)
    : QObject(parent)
{
}

bool ProtocolEchoPlugin::init(const QVariantMap& cfg, QString* err)
{
    Q_UNUSED(cfg)
    if (err) {
        err->clear();
    }
    return true;
}

void ProtocolEchoPlugin::shutdown()
{
}

QList<ProtocolMessage> ProtocolEchoPlugin::decode(const QString& channelId, QByteArray& buffer)
{
    QList<ProtocolMessage> result;
    while (true) {
        const qsizetype newline = buffer.indexOf('\n');
        if (newline < 0) {
            break;
        }
        const QByteArray frame = buffer.left(newline + 1);
        buffer.remove(0, newline + 1);

        QByteArray text = frame.left(newline);
        if (text.endsWith('\r')) {
            text.chop(1);
        }

        ProtocolMessage message;
        message.channelId = channelId;
        message.direction = Direction::Inbound;
        message.protocolId = pluginId();
        message.raw = frame;
        message.parsed.insert(QStringLiteral("text"), QString::fromUtf8(text));
        message.parsed.insert(QStringLiteral("length"), text.size());
        message.timestamp = QDateTime::currentDateTime();
        message.valid = true;
        result.append(message);
    }
    return result;
}

QByteArray ProtocolEchoPlugin::encode(const QString& channelId, const QVariantMap& input,
                                      QString* err)
{
    Q_UNUSED(channelId)
    if (err) {
        err->clear();
    }
    if (input.contains(QStringLiteral("raw"))) {
        return input.value(QStringLiteral("raw")).toByteArray();
    }
    if (!input.contains(QStringLiteral("text"))) {
        if (err) {
            *err = QStringLiteral("回显协议需要 'text' 或 'raw' 字段");
        }
        return {};
    }
    QByteArray data = input.value(QStringLiteral("text")).toString().toUtf8();
    if (!data.endsWith('\n')) {
        data.append('\n');
    }
    return data;
}

QWidget* ProtocolEchoPlugin::createConfigWidget(QWidget* parent)
{
    Q_UNUSED(parent)
    return nullptr;
}
