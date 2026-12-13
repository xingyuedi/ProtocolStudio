#pragma once

#include "ProtocolMessage.h"

#include <QHash>
#include <QWidget>

class PluginManager;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QStackedWidget;
class QTableWidget;

/**
 * @brief Small key/value editor used when a plugin has no native configuration widget.
 *
 * Values keep their JSON-ish type (bool/int/double/string) so plugin configuration can
 * round-trip through QVariantMap without turning booleans into truthy strings.
 *
 * @note GUI-thread widget.
 */
class VariantMapEditor : public QWidget {
public:
    explicit VariantMapEditor(QWidget* parent = nullptr);

    /// Replace the edited map.
    void setValues(const QVariantMap& values);

    /// Current map, skipping rows with an empty key.
    QVariantMap values() const;

    /// Append one editable row (primarily useful for tests and defaults).
    void addRow(const QString& key, const QVariant& value);

private:
    QTableWidget* m_table = nullptr;
};

/**
 * @brief Channel configuration editor embedded in the Add/Edit Channel dialog.
 *
 * The transport tab always uses the generated VariantMapEditor. The protocol tab uses a
 * QStackedWidget: a plugin-provided widget from IProtocolPlugin::createConfigWidget()
 * when available, otherwise the generated VariantMapEditor prefilled with the plugin's
 * metadata defaults.
 *
 * @note GUI-thread widget. It never calls transport/protocol logic beyond
 *       createConfigWidget().
 */
class ConfigPanel : public QWidget {
    Q_OBJECT

public:
    explicit ConfigPanel(PluginManager* plugins, QWidget* parent = nullptr);

    /// Fill the editor from a channel configuration.
    void setConfig(const ChannelConfig& config);

    /// Read the edited channel configuration.
    ChannelConfig config() const;

    /// Validate non-empty channel id and selected plugins.
    bool validate(QString* err) const;

    /// Prevent changing the channel id (used by the edit dialog).
    void setChannelIdEditable(bool editable);

    /// Rebuild the plugin combo boxes from PluginManager.
    void refreshPlugins();

private:
    void onTransportChanged();
    void onProtocolChanged();
    void updateProtocolPage(const QString& protocolId, const QVariantMap& values);

    PluginManager* m_plugins = nullptr;

    QLineEdit* m_channelId = nullptr;
    QLineEdit* m_name = nullptr;
    QComboBox* m_transportCombo = nullptr;
    QComboBox* m_protocolCombo = nullptr;
    QCheckBox* m_enabled = nullptr;
    QCheckBox* m_autoOpen = nullptr;

    VariantMapEditor* m_transportEditor = nullptr;
    VariantMapEditor* m_protocolEditor = nullptr;
    VariantMapEditor* m_protocolAuto = nullptr;
    QStackedWidget* m_protocolStack = nullptr;
    QWidget* m_pluginWidget = nullptr;

    QString m_currentTransportId;
    QString m_currentProtocolId;
    QHash<QString, QVariantMap> m_transportCache;
    QHash<QString, QVariantMap> m_protocolCache;
};
