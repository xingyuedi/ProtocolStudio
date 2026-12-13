#include "ChannelService.h"

#include "ITransportPlugin.h"
#include "IProtocolPlugin.h"
#include "MessageBus.h"
#include "PluginManager.h"

#include <QDateTime>
#include <QMetaObject>

#include <algorithm>

namespace {

void setError(QString* err, const QString& text)
{
    if (err) {
        *err = text;
    }
}

constexpr int kMaxFramesPerRead = 10000;

} // namespace

ChannelService::ChannelService(PluginManager* plugins, MessageBus* bus, QObject* parent)
    : QObject(parent)
    , m_plugins(plugins)
    , m_bus(bus)
{
}

ChannelService::~ChannelService()
{
    const QList<QString> ids = m_order;
    for (const QString& id : ids) {
        auto it = m_channels.find(id);
        if (it != m_channels.end() && it->transport) {
            it->transport->close(id);
        }
    }
    m_channels.clear();
    m_order.clear();

    for (auto it = m_protocolUseCount.constBegin(); it != m_protocolUseCount.constEnd(); ++it) {
        if (it.value() > 0 && m_plugins) {
            if (IProtocolPlugin* protocol = m_plugins->protocol(it.key())) {
                protocol->shutdown();
            }
        }
    }
    m_protocolUseCount.clear();
}

bool ChannelService::addChannel(const ChannelConfig& config, QString* err)
{
    if (config.channelId.trimmed().isEmpty()) {
        setError(err, QStringLiteral("通道 ID 不能为空"));
        return false;
    }
    if (m_channels.contains(config.channelId)) {
        setError(err, QStringLiteral("通道“%1”已存在").arg(config.channelId));
        return false;
    }
    if (!m_plugins) {
        setError(err, QStringLiteral("没有可用的插件管理器"));
        return false;
    }

    ITransportPlugin* transport = m_plugins->transport(config.transportPluginId);
    if (!transport) {
        setError(err, QStringLiteral("找不到传输插件“%1”")
                          .arg(config.transportPluginId));
        return false;
    }
    IProtocolPlugin* protocol = m_plugins->protocol(config.protocolPluginId);
    if (!protocol) {
        setError(err, QStringLiteral("找不到协议插件“%1”")
                          .arg(config.protocolPluginId));
        return false;
    }

    ChannelRuntime runtime;
    runtime.config = config;
    runtime.transport = transport;
    runtime.protocol = protocol;

    QObject* transportObject = transport->asQObject();
    if (!transportObject) {
        setError(err, QStringLiteral("传输插件“%1”返回了空 QObject")
                          .arg(config.transportPluginId));
        return false;
    }

    // A transport instance may serve several channels; its signals already carry the
    // channelId. Connect exactly once per transport, otherwise every channel would
    // receive every frame N times.
    const bool newlyConnected = m_transportUseCount.value(config.transportPluginId, 0) == 0;
    if (newlyConnected) {
        const bool bytesConnected = QObject::connect(
            transportObject, SIGNAL(bytesReceived(QString, QByteArray)), this,
            SLOT(onBytes(QString, QByteArray)), Qt::QueuedConnection);
        if (!bytesConnected) {
            setError(err, QStringLiteral("传输插件“%1”未提供 bytesReceived(QString,QByteArray) 信号")
                              .arg(config.transportPluginId));
            return false;
        }

        QObject::connect(transportObject, SIGNAL(stateChanged(QString, bool, QString)), this,
                         SLOT(onTransportStateChanged(QString, bool, QString)),
                         Qt::QueuedConnection);
    }

    QString protocolError;
    if (!protocol->init(config.protocolConfig, &protocolError)) {
        if (newlyConnected) {
            QObject::disconnect(transportObject, nullptr, this, nullptr);
        }
        setError(err, protocolError.isEmpty()
                          ? QStringLiteral("协议插件“%1”拒绝了配置")
                                .arg(config.protocolPluginId)
                          : protocolError);
        return false;
    }

    m_channels.insert(config.channelId, runtime);
    m_order.append(config.channelId);
    ++m_protocolUseCount[config.protocolPluginId];
    ++m_transportUseCount[config.transportPluginId];

    emit channelAdded(config.channelId);
    return true;
}

bool ChannelService::removeChannel(const QString& channelId, QString* err)
{
    auto it = m_channels.find(channelId);
    if (it == m_channels.end()) {
        setError(err, QStringLiteral("找不到通道“%1”").arg(channelId));
        return false;
    }

    if (it->transport) {
        it->transport->close(channelId);
    }

    const QString protocolId = it->config.protocolPluginId;
    const QString transportId = it->config.transportPluginId;
    ITransportPlugin* transport = it->transport;
    m_channels.erase(it);
    m_order.removeAll(channelId);

    const auto transportCount = m_transportUseCount.find(transportId);
    if (transportCount != m_transportUseCount.end()) {
        --transportCount.value();
        if (transportCount.value() <= 0) {
            m_transportUseCount.erase(transportCount);
            if (transport) {
                if (QObject* object = transport->asQObject()) {
                    QObject::disconnect(object, nullptr, this, nullptr);
                }
            }
        }
    }

    const auto countIt = m_protocolUseCount.find(protocolId);
    if (countIt != m_protocolUseCount.end()) {
        --countIt.value();
        if (countIt.value() <= 0) {
            m_protocolUseCount.erase(countIt);
            if (m_plugins) {
                if (IProtocolPlugin* protocol = m_plugins->protocol(protocolId)) {
                    protocol->shutdown();
                }
            }
        }
    }

    emit channelRemoved(channelId);
    return true;
}

bool ChannelService::openChannel(const QString& channelId, QString* err)
{
    auto it = m_channels.find(channelId);
    if (it == m_channels.end()) {
        setError(err, QStringLiteral("找不到通道“%1”").arg(channelId));
        return false;
    }
    if (!it->transport) {
        setError(err, QStringLiteral("通道“%1”没有传输插件").arg(channelId));
        return false;
    }
    if (it->open || it->transport->isOpen(channelId)) {
        it->open = true;
        return true;
    }

    QString openError;
    if (!it->transport->open(channelId, it->config.transportConfig, &openError)) {
        setError(err, openError.isEmpty()
                          ? QStringLiteral("传输插件打开通道“%1”失败")
                                .arg(channelId)
                          : openError);
        it->open = false;
        emit channelStateChanged(channelId, false, openError);
        return false;
    }

    it->open = it->transport->isOpen(channelId);
    emit channelStateChanged(channelId, it->open,
                             it->open ? QStringLiteral("已打开")
                                      : QStringLiteral("打开中"));
    return true;
}

bool ChannelService::closeChannel(const QString& channelId, QString* err)
{
    auto it = m_channels.find(channelId);
    if (it == m_channels.end()) {
        setError(err, QStringLiteral("找不到通道“%1”").arg(channelId));
        return false;
    }
    if (it->transport) {
        it->transport->close(channelId);
    }
    it->open = false;
    emit channelStateChanged(channelId, false, QStringLiteral("已关闭"));
    return true;
}

bool ChannelService::send(const QString& channelId, const QVariantMap& input, QString* err)
{
    auto it = m_channels.find(channelId);
    if (it == m_channels.end()) {
        setError(err, QStringLiteral("找不到通道“%1”").arg(channelId));
        return false;
    }
    if (!it->protocol || !it->transport) {
        setError(err, QStringLiteral("通道“%1”未完成绑定").arg(channelId));
        return false;
    }

    QString encodeError;
    const QByteArray data = it->protocol->encode(channelId, input, &encodeError);
    if (!encodeError.isEmpty() || data.isEmpty()) {
        const QString detail = !encodeError.isEmpty()
            ? encodeError
            : QStringLiteral("协议返回了空帧");
        publishOutbound(*it, input, data, false, detail);
        setError(err, detail);
        return false;
    }

    QString writeError;
    const bool accepted = it->transport->write(channelId, data, &writeError);
    if (!accepted) {
        const QString detail = writeError.isEmpty()
            ? QStringLiteral("传输插件拒绝了数据帧")
            : writeError;
        publishOutbound(*it, input, data, false, detail);
        setError(err, detail);
        return false;
    }

    publishOutbound(*it, input, data, true, QString());
    return true;
}

bool ChannelService::isChannelOpen(const QString& channelId) const
{
    const auto it = m_channels.constFind(channelId);
    return it != m_channels.constEnd() && it->open;
}

bool ChannelService::channelConfig(const QString& channelId, ChannelConfig* config) const
{
    const auto it = m_channels.constFind(channelId);
    if (it == m_channels.constEnd()) {
        return false;
    }
    if (config) {
        *config = it->config;
    }
    return true;
}

QList<ChannelConfig> ChannelService::channels() const
{
    QList<ChannelConfig> result;
    result.reserve(m_order.size());
    for (const QString& id : m_order) {
        const auto it = m_channels.constFind(id);
        if (it != m_channels.constEnd()) {
            result.append(it->config);
        }
    }
    return result;
}

void ChannelService::onBytes(const QString& channelId, const QByteArray& data)
{
    auto it = m_channels.find(channelId);
    if (it == m_channels.end() || !it->protocol) {
        return;
    }

    it->buffer.append(data);
    IProtocolPlugin* protocol = it->protocol;
    QByteArray* buffer = &it->buffer;

    QList<ProtocolMessage> decoded;
    int iterations = 0;
    QString runtimeError;
    while (!buffer->isEmpty()) {
        if (++iterations > kMaxFramesPerRead) {
            runtimeError = QStringLiteral("单次读取中协议产生的帧数过多");
            break;
        }

        const qsizetype before = buffer->size();
        const QList<ProtocolMessage> frames = protocol->decode(channelId, *buffer);
        decoded.append(frames);

        if (buffer->size() >= before) {
            if (!frames.isEmpty()) {
                runtimeError = QStringLiteral("协议返回了帧但没有消费缓冲区字节");
            }
            break;
        }
    }

    const QString protocolId = it->config.protocolPluginId;
    for (ProtocolMessage& message : decoded) {
        if (message.channelId.isEmpty()) {
            message.channelId = channelId;
        }
        message.direction = Direction::Inbound;
        if (message.protocolId.isEmpty()) {
            message.protocolId = protocolId;
        }
        if (!message.timestamp.isValid()) {
            message.timestamp = QDateTime::currentDateTime();
        }
        if (m_bus) {
            m_bus->publish(message);
        }
    }

    if (!runtimeError.isEmpty()) {
        emit errorOccurred(channelId, runtimeError);
    }
}

void ChannelService::onTransportStateChanged(const QString& channelId, bool open,
                                             const QString& detail)
{
    auto it = m_channels.find(channelId);
    if (it == m_channels.end()) {
        return;
    }
    it->open = open;
    emit channelStateChanged(channelId, open, detail);
}

void ChannelService::publishOutbound(const ChannelRuntime& runtime, const QVariantMap& input,
                                     const QByteArray& raw, bool valid, const QString& error)
{
    ProtocolMessage message;
    message.channelId = runtime.config.channelId;
    message.direction = Direction::Outbound;
    message.protocolId = runtime.config.protocolPluginId;
    message.raw = raw;
    message.parsed = input;
    message.timestamp = QDateTime::currentDateTime();
    message.valid = valid;
    message.error = error;
    if (m_bus) {
        m_bus->publish(message);
    }
}
