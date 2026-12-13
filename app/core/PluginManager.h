#pragma once

#include "PluginMeta.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>

class ITransportPlugin;
class IProtocolPlugin;
class QPluginLoader;
class JsonProtocolAdapter;

/**
 * @brief Discovers, loads and owns transport/protocol plugins.
 *
 * Binaries are loaded with QPluginLoader. For each binary a sibling `<name>.json`
 * metadata file must exist. A broken binary, a missing/invalid metadata file or a
 * plugin that does not implement the declared interface is recorded in the error list
 * and skipped; it never aborts the process.
 *
 * JSON protocol rule files found in `<pluginDir>/json_protocols/*.json` are wrapped in
 * JsonProtocolAdapter instances and registered as protocol plugins without compilation.
 *
 * @note Thread safety: PluginManager, and the plugin objects it owns, must be used from
 *       the thread that created the manager (normally the GUI thread). The returned
 *       interface pointers remain valid until unloadAll() or destruction.
 */
class PluginManager : public QObject {
    Q_OBJECT

public:
    explicit PluginManager(QObject* parent = nullptr);
    ~PluginManager() override;

    /**
     * @brief Scan @p pluginDir and load every valid plugin.
     * @param pluginDir Directory containing plugin binaries and their metadata files.
     * @param errors Optional list receiving one human readable line per skipped plugin.
     * @return true when the directory itself could be scanned. Individual plugin
     *         failures do not make this return false.
     * @note A previous load is unloaded first.
     */
    bool loadAll(const QString& pluginDir, QStringList* errors);

    /// Loaded transport plugins, in load order.
    QList<ITransportPlugin*> transports() const;

    /// Loaded protocol plugins (C++ plugins followed by JSON adapters).
    QList<IProtocolPlugin*> protocols() const;

    /// Find a transport by plugin id, or nullptr.
    ITransportPlugin* transport(const QString& pluginId) const;

    /// Find a protocol by plugin id, or nullptr.
    IProtocolPlugin* protocol(const QString& pluginId) const;

    /// Metadata for a successfully loaded plugin, or an invalid PluginMeta.
    PluginMeta meta(const QString& pluginId) const;

    /// Metadata of all loaded plugins, sorted by type then id.
    QList<PluginMeta> allMeta() const;

    /// The directory passed to the last loadAll() call.
    QString pluginDirectory() const { return m_pluginDir; }

    /// Close and unload every plugin and JSON adapter. Safe to call repeatedly.
    void unloadAll();

signals:
    /// Emitted after a loadAll() call changed the set of available plugins.
    void pluginsChanged();

private:
    bool loadBinary(const QString& path, QStringList* errors);
    bool loadJsonProtocols(const QString& directory, QStringList* errors);

    QString m_pluginDir;
    QHash<QString, QPluginLoader*> m_loaders;
    QHash<QString, ITransportPlugin*> m_transports;
    QHash<QString, IProtocolPlugin*> m_protocols;
    QHash<QString, PluginMeta> m_meta;
    QList<JsonProtocolAdapter*> m_jsonAdapters;
    QHash<QString, JsonProtocolAdapter*> m_jsonById;
    QHash<QString, PluginMeta> m_jsonMeta;
};
