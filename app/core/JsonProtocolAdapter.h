#pragma once

#include "IProtocolPlugin.h"
#include "JsonConfigEngine.h"

#include <QObject>
#include <QString>

/**
 * @brief IProtocolPlugin adapter around a JsonConfigEngine rule set.
 *
 * The adapter is created by PluginManager from every `*.json` file in
 * `<pluginDir>/json_protocols/`. It contains no protocol-specific code and can be
 * configured purely with JSON.
 *
 * @note Thread safety: configuration must be completed before the adapter is handed to
 *       ChannelService. decode()/encode() are then called from the ChannelService
 *       thread only.
 */
class JsonProtocolAdapter : public QObject, public IProtocolPlugin {
    Q_OBJECT
    Q_INTERFACES(IProtocolPlugin)

public:
    explicit JsonProtocolAdapter(QObject* parent = nullptr);

    /// Load rules and derive the plugin id from the file name when JSON has no id.
    bool loadFromFile(const QString& path, QString* err);

    /// Load rules directly. @p fallbackId is used when the JSON object has no id.
    bool loadFromJson(const QJsonObject& rules, const QString& fallbackId, QString* err);

    QString pluginId() const override { return m_id; }
    QString displayName() const override;
    QString version() const override { return m_engine.version().isEmpty()
                                                  ? QStringLiteral("1.0")
                                                  : m_engine.version(); }

    bool init(const QVariantMap& cfg, QString* err) override;
    void shutdown() override;
    QList<ProtocolMessage> decode(const QString& channelId, QByteArray& buffer) override;
    QByteArray encode(const QString& channelId, const QVariantMap& input, QString* err) override;
    QWidget* createConfigWidget(QWidget* parent) override;
    QObject* asQObject() override { return this; }

    const JsonConfigEngine& engine() const { return m_engine; }

private:
    JsonConfigEngine m_engine;
    QString m_id;
    bool m_initialized = false;
};
