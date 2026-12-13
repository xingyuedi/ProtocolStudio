#pragma once

#include "ProtocolMessage.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QWidget;

/**
 * @brief Contract implemented by every protocol plugin.
 *
 * A protocol plugin converts raw byte buffers into ProtocolMessages and encodes a
 * field map back into bytes. It owns no transport, performs no UI work (except
 * returning an optional configuration widget) and never includes host UI headers.
 *
 * @note Thread safety: init(), shutdown(), decode() and encode() are called from the
 *       ChannelService thread. Implementations must not block that thread for long.
 *       decode() mutates the supplied buffer: it must remove the bytes belonging to
 *       every frame it returns and leave an incomplete frame in place.
 */
class IProtocolPlugin {
public:
    virtual ~IProtocolPlugin() = default;

    /// Stable plugin identifier, for example "protocol_echo" or "json_sensor".
    virtual QString pluginId() const = 0;

    /// User visible plugin name.
    virtual QString displayName() const = 0;

    /// Plugin semantic version, for example "1.0.0".
    virtual QString version() const = 0;

    /**
     * @brief Initialize the implementation with protocol configuration.
     * @param cfg Protocol settings. May be empty for stateless protocols.
     * @param err Optional error detail; set only when returning false.
     * @note ChannelService calls init() each time a channel is bound. A plugin used
     *       by several channels must therefore treat init() as idempotent for
     *       equivalent configuration.
     */
    virtual bool init(const QVariantMap& cfg, QString* err) = 0;

    /// Release resources. Must be idempotent.
    virtual void shutdown() = 0;

    /**
     * @brief Extract zero or more complete frames from @p buffer.
     * @param channelId Channel the bytes belong to.
     * @param buffer Mutable receive buffer; consumed bytes are removed by the plugin.
     * @return Decoded messages. Incomplete trailing bytes must remain in @p buffer.
     * @note Thread safety: ChannelService thread only.
     */
    virtual QList<ProtocolMessage> decode(const QString& channelId, QByteArray& buffer) = 0;

    /**
     * @brief Encode one frame from a field map.
     * @param channelId Channel the frame is bound to.
     * @param input Protocol specific field map.
     * @param err Optional error detail; set only when returning an empty result on failure.
     * @return Wire bytes, or an empty QByteArray on failure.
     */
    virtual QByteArray encode(const QString& channelId, const QVariantMap& input, QString* err) = 0;

    /**
     * @brief Optional plugin-provided configuration widget.
     * @param parent Parent widget, may be nullptr.
     * @return A newly allocated widget owned by the caller, or nullptr to request the
     *         host's automatically generated QVariantMap form.
     * @note UI access is confined to construction of this widget. Protocol logic must
     *       not read or write it afterwards.
     */
    virtual QWidget* createConfigWidget(QWidget* parent) = 0;

    /// Return the QObject used by the host for lifetime management and casting.
    virtual QObject* asQObject() = 0;
};

#define IProtocolPlugin_iid "com.example.IProtocolPlugin/1.0"
Q_DECLARE_INTERFACE(IProtocolPlugin, "com.example.IProtocolPlugin/1.0")
