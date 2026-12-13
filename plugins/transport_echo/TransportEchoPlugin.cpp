#include "TransportEchoPlugin.h"

TransportEchoPlugin::TransportEchoPlugin(QObject* parent)
    : QObject(parent)
{
}

bool TransportEchoPlugin::open(const QString& channelId, const QVariantMap& cfg, QString* err)
{
    if (channelId.isEmpty()) {
        if (err) {
            *err = QStringLiteral("通道 ID 不能为空");
        }
        return false;
    }
    if (cfg.value(QStringLiteral("failOpen")).toBool()) {
        if (err) {
            *err = QStringLiteral("回环传输被配置为打开失败");
        }
        return false;
    }
    if (m_open.value(channelId, false)) {
        return true;
    }
    m_open.insert(channelId, true);
    emit stateChanged(channelId, true, QStringLiteral("已打开"));
    return true;
}

void TransportEchoPlugin::close(const QString& channelId)
{
    if (!m_open.value(channelId, false)) {
        return;
    }
    m_open.insert(channelId, false);
    emit stateChanged(channelId, false, QStringLiteral("已关闭"));
}

bool TransportEchoPlugin::isOpen(const QString& channelId) const
{
    return m_open.value(channelId, false);
}

bool TransportEchoPlugin::write(const QString& channelId, const QByteArray& data, QString* err)
{
    if (!isOpen(channelId)) {
        if (err) {
            *err = QStringLiteral("回环传输通道“%1”未打开").arg(channelId);
        }
        return false;
    }
    emit bytesReceived(channelId, data);
    return true;
}
