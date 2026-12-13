#pragma once

#include "ProtocolMessage.h"

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>

class ChannelService;

/**
 * @brief A saveable set of channel configurations.
 */
struct Session {
    QString name = QStringLiteral("default");
    QList<ChannelConfig> channels;
};

/**
 * @brief JSON persistence and rebuild logic for Sessions.
 *
 * The on-disk format is:
 * @code{.json}
 * {"version":1,"name":"default","channels":[{...}]}
 * @endcode
 *
 * @note Thread safety: GUI-thread object. save()/load() perform synchronous file I/O.
 */
class SessionManager : public QObject {
    Q_OBJECT

public:
    explicit SessionManager(ChannelService* channels, QObject* parent = nullptr);

    /// Serialize a session to JSON.
    static QJsonObject toJson(const Session& session);

    /// Parse a session from JSON. Verifies every channel's required fields.
    static bool fromJson(const QJsonObject& object, Session* session, QString* err);

    /// Save a session atomically.
    static bool saveFile(const QString& path, const Session& session, QString* err);

    /// Load a session from disk.
    static bool loadFile(const QString& path, Session* session, QString* err);

    /// Save an explicit channel list.
    bool save(const QString& path, const QList<ChannelConfig>& channels,
              const QString& name, QString* err) const;

    /// Load only the channel list from disk.
    bool load(const QString& path, QList<ChannelConfig>* channels, QString* err) const;

    /// Save the channels currently configured in ChannelService.
    bool saveCurrent(const QString& path, const QString& name, QString* err) const;

    /**
     * @brief Rebuild ChannelService from @p channels.
     *
     * Existing channels are closed and removed first. Every enabled channel is added
     * even when a previous one failed; failures are appended to @p errors. Channels
     * with autoOpen set are opened after a successful add.
     * @return true when every enabled channel was added and (when requested) opened.
     */
    bool apply(const QList<ChannelConfig>& channels, QStringList* errors);

    /// Channels currently registered in ChannelService.
    QList<ChannelConfig> currentChannels() const;

signals:
    /// Emitted after apply(). @p added counts successful adds; @p failed counts
    /// add-or-open failures (a channel may be added and still counted as failed if
    /// its open request fails).
    void sessionApplied(int added, int failed);

private:
    ChannelService* m_channels = nullptr;
};
