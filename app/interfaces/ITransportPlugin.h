#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QObject;

/**
 * @brief Contract implemented by every transport plugin.
 *
 * A transport owns byte-level I/O only. It must never decode protocol frames, touch
 * widgets, or include UI headers. The host binds a transport to a protocol through
 * ChannelService to form a channel.
 *
 * Implementations are QObjects that also derive from this interface. They must expose
 * the following signals (declared on the implementation class, not on this interface):
 * @code
 * void bytesReceived(const QString& channelId, const QByteArray& data);
 * void stateChanged(const QString& channelId, bool open, const QString& detail);
 * @endcode
 *
 * @note Thread safety: ChannelService serializes open/close/write calls for a channel
 *       on its own thread. A transport implementation may perform blocking I/O, but
 *       must emit its signals in a thread-safe manner. Every signal fired from an I/O
 *       thread must be consumed through an explicitly queued connection. asQObject()
 *       returns the implementation object whose thread affinity defines its I/O thread.
 */
class ITransportPlugin {
public:
    virtual ~ITransportPlugin() = default;

    /// Stable plugin identifier, for example "transport_tcp".
    virtual QString pluginId() const = 0;

    /// User visible plugin name.
    virtual QString displayName() const = 0;

    /// Plugin semantic version, for example "1.0.0".
    virtual QString version() const = 0;

    /**
     * @brief Open a channel.
     * @param channelId Channel instance identifier.
     * @param cfg Transport configuration (host/port/baud rate/...).
     * @param err Optional error detail; set only when returning false.
     * @return true when the request was accepted. Asynchronous transports may still
     *         be connecting and report completion through stateChanged().
     * @note Thread safety: called from the ChannelService thread.
     */
    virtual bool open(const QString& channelId, const QVariantMap& cfg, QString* err) = 0;

    /// Close a channel. Must be idempotent and must never throw.
    virtual void close(const QString& channelId) = 0;

    /// True while the channel is fully usable for write().
    virtual bool isOpen(const QString& channelId) const = 0;

    /**
     * @brief Queue bytes for transmission.
     * @return true when all bytes were accepted by the underlying transport.
     * @note Thread safety: called from the ChannelService thread.
     */
    virtual bool write(const QString& channelId, const QByteArray& data, QString* err) = 0;

    /// Return the QObject used to connect signals. Never returns nullptr in practice.
    virtual QObject* asQObject() = 0;
};

#define ITransportPlugin_iid "com.example.ITransportPlugin/1.0"
Q_DECLARE_INTERFACE(ITransportPlugin, "com.example.ITransportPlugin/1.0")
