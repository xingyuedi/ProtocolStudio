#pragma once

#include "ProtocolMessage.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>

class PluginManager;
class MessageBus;
class ITransportPlugin;
class IProtocolPlugin;

/**
 * @brief Binds transports to protocols and owns the per-channel receive buffers.
 *
 * ChannelService is the only component that calls into both plugin types. Inbound
 * bytes are appended to a channel buffer, decoded in a loop and published on the
 * MessageBus. Outbound field maps are encoded, written to the transport and published
 * as Direction::Outbound messages.
 *
 * @note Thread safety: all public methods must be called on the thread that created the
 *       service. Transport signals are connected with Qt::QueuedConnection and are
 *       therefore delivered on that same thread.
 */
class ChannelService : public QObject {
    Q_OBJECT

public:
    ChannelService(PluginManager* plugins, MessageBus* bus, QObject* parent = nullptr);
    ~ChannelService() override;

    /**
     * @brief Resolve plugin ids and bind a channel.
     * @param config Channel configuration. @c channelId must be unique and non-empty.
     * @param err Optional error detail.
     * @return true when both plugins were found and connected and protocol init succeeded.
     */
    bool addChannel(const ChannelConfig& config, QString* err);

    /// Close and unbind a channel. Returns false when the id is unknown.
    bool removeChannel(const QString& channelId, QString* err);

    /// Open a channel through its transport. Idempotent.
    bool openChannel(const QString& channelId, QString* err);

    /// Close a channel through its transport. Idempotent.
    bool closeChannel(const QString& channelId, QString* err);

    /**
     * @brief Encode and transmit a field map, then publish the outbound message.
     * @return true only when encoding succeeded and the transport accepted the bytes.
     */
    bool send(const QString& channelId, const QVariantMap& input, QString* err);

    /// True when the transport reports the channel open.
    bool isChannelOpen(const QString& channelId) const;

    /// Channel configuration by id; false when absent.
    bool channelConfig(const QString& channelId, ChannelConfig* config) const;

    /// Configured channels in insertion order.
    QList<ChannelConfig> channels() const;

    /// Number of configured channels.
    int channelCount() const { return m_order.size(); }

signals:
    void channelAdded(const QString& channelId);
    void channelRemoved(const QString& channelId);
    void channelStateChanged(const QString& channelId, bool open, const QString& detail);
    /// Non-fatal runtime problem, for example a protocol that stopped consuming bytes.
    void errorOccurred(const QString& channelId, const QString& detail);

private slots:
    void onBytes(const QString& channelId, const QByteArray& data);
    void onTransportStateChanged(const QString& channelId, bool open, const QString& detail);

private:
    struct ChannelRuntime {
        ChannelConfig config;
        ITransportPlugin* transport = nullptr;
        IProtocolPlugin* protocol = nullptr;
        QByteArray buffer;
        bool open = false;
    };

    void publishOutbound(const ChannelRuntime& runtime, const QVariantMap& input,
                         const QByteArray& raw, bool valid, const QString& error);

    PluginManager* m_plugins = nullptr;
    MessageBus* m_bus = nullptr;
    QHash<QString, ChannelRuntime> m_channels;
    QList<QString> m_order;
    QHash<QString, int> m_protocolUseCount;
    QHash<QString, int> m_transportUseCount;
};
