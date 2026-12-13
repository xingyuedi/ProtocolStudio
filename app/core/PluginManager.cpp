#include "PluginManager.h"

#include "IProtocolPlugin.h"
#include "ITransportPlugin.h"
#include "JsonProtocolAdapter.h"

#include <QDir>
#include <QFileInfo>
#include <QPluginLoader>
#include <QSet>

#include <algorithm>

namespace {

QStringList metadataCandidates(const QFileInfo& binary)
{
    QStringList names;
    const QString base = binary.completeBaseName();
    names.append(base + QStringLiteral(".json"));
    if (base.startsWith(QStringLiteral("lib")) && base.size() > 3) {
        names.append(base.mid(3) + QStringLiteral(".json"));
    }
    names.append(binary.fileName() + QStringLiteral(".json"));
    return names;
}

} // namespace

PluginManager::PluginManager(QObject* parent)
    : QObject(parent)
{
}

PluginManager::~PluginManager()
{
    unloadAll();
}

bool PluginManager::loadAll(const QString& pluginDir, QStringList* errors)
{
    unloadAll();
    m_pluginDir = QFileInfo(pluginDir).absoluteFilePath();

    QDir directory(m_pluginDir);
    if (!directory.exists()) {
        if (errors) {
            errors->append(QStringLiteral("plugin directory does not exist: %1").arg(m_pluginDir));
        }
        return false;
    }

    const QFileInfoList entries = directory.entryInfoList(QDir::Files, QDir::Name);
    for (const QFileInfo& entry : entries) {
        const QString suffix = entry.suffix().toLower();
        if (suffix != QStringLiteral("dll") && suffix != QStringLiteral("so")
            && suffix != QStringLiteral("dylib")) {
            continue;
        }
        loadBinary(entry.absoluteFilePath(), errors);
    }

    if (!loadJsonProtocols(directory.filePath(QStringLiteral("json_protocols")), errors)) {
        // A missing JSON directory is normal; an unreadable one is reported.
    }

    emit pluginsChanged();
    return true;
}

QList<ITransportPlugin*> PluginManager::transports() const
{
    return m_transports.values();
}

QList<IProtocolPlugin*> PluginManager::protocols() const
{
    QList<IProtocolPlugin*> result = m_protocols.values();
    for (JsonProtocolAdapter* adapter : m_jsonAdapters) {
        result.append(adapter);
    }
    return result;
}

ITransportPlugin* PluginManager::transport(const QString& pluginId) const
{
    return m_transports.value(pluginId, nullptr);
}

IProtocolPlugin* PluginManager::protocol(const QString& pluginId) const
{
    if (IProtocolPlugin* protocol = m_protocols.value(pluginId, nullptr)) {
        return protocol;
    }
    return m_jsonById.value(pluginId, nullptr);
}

PluginMeta PluginManager::meta(const QString& pluginId) const
{
    const auto binary = m_meta.constFind(pluginId);
    if (binary != m_meta.constEnd()) {
        return binary.value();
    }
    return m_jsonMeta.value(pluginId, PluginMeta{});
}

QList<PluginMeta> PluginManager::allMeta() const
{
    QList<PluginMeta> result = m_meta.values();
    result.append(m_jsonMeta.values());
    std::sort(result.begin(), result.end(), [](const PluginMeta& left, const PluginMeta& right) {
        if (left.type != right.type) {
            return left.type < right.type;
        }
        return left.id < right.id;
    });
    return result;
}

void PluginManager::unloadAll()
{
    m_transports.clear();
    m_protocols.clear();
    m_meta.clear();
    m_jsonMeta.clear();

    qDeleteAll(m_jsonAdapters);
    m_jsonAdapters.clear();
    m_jsonById.clear();

    const QList<QPluginLoader*> loaders = m_loaders.values();
    m_loaders.clear();
    for (QPluginLoader* loader : loaders) {
        loader->unload();
        delete loader;
    }
}

bool PluginManager::loadBinary(const QString& path, QStringList* errors)
{
    const QFileInfo binary(path);
    QString metaPath;
    for (const QString& candidate : metadataCandidates(binary)) {
        const QString fullPath = binary.absolutePath() + QLatin1Char('/') + candidate;
        if (QFileInfo::exists(fullPath)) {
            metaPath = fullPath;
            break;
        }
    }

    auto reject = [&](const QString& reason) {
        if (errors) {
            errors->append(QStringLiteral("%1: %2").arg(binary.fileName(), reason));
        }
    };

    if (metaPath.isEmpty()) {
        reject(QStringLiteral("missing sibling JSON metadata file"));
        return false;
    }

    QString metaError;
    const PluginMeta metadata = parseMetaFile(metaPath, &metaError);
    if (!metadata.valid) {
        reject(metaError);
        return false;
    }

    auto* loader = new QPluginLoader(binary.absoluteFilePath(), this);
    QObject* instance = loader->instance();
    if (!instance) {
        reject(QStringLiteral("QPluginLoader failed: %1").arg(loader->errorString()));
        delete loader;
        return false;
    }

    QString pluginId;
    if (metadata.isTransport()) {
        auto* transport = qobject_cast<ITransportPlugin*>(instance);
        if (!transport) {
            reject(QStringLiteral("plugin does not implement ITransportPlugin"));
            delete loader;
            return false;
        }
        pluginId = transport->pluginId();
        if (pluginId.isEmpty()) {
            reject(QStringLiteral("pluginId() returned an empty string"));
            delete loader;
            return false;
        }
        if (m_transports.contains(pluginId) || m_protocols.contains(pluginId)) {
            reject(QStringLiteral("duplicate plugin id '%1'").arg(pluginId));
            delete loader;
            return false;
        }
        if (pluginId != metadata.id) {
            reject(QStringLiteral("metadata id '%1' does not match pluginId '%2'")
                       .arg(metadata.id, pluginId));
            delete loader;
            return false;
        }
        m_transports.insert(pluginId, transport);
    } else {
        auto* protocol = qobject_cast<IProtocolPlugin*>(instance);
        if (!protocol) {
            reject(QStringLiteral("plugin does not implement IProtocolPlugin"));
            delete loader;
            return false;
        }
        pluginId = protocol->pluginId();
        if (pluginId.isEmpty()) {
            reject(QStringLiteral("pluginId() returned an empty string"));
            delete loader;
            return false;
        }
        if (m_transports.contains(pluginId) || m_protocols.contains(pluginId)) {
            reject(QStringLiteral("duplicate plugin id '%1'").arg(pluginId));
            delete loader;
            return false;
        }
        if (pluginId != metadata.id) {
            reject(QStringLiteral("metadata id '%1' does not match pluginId '%2'")
                       .arg(metadata.id, pluginId));
            delete loader;
            return false;
        }
        m_protocols.insert(pluginId, protocol);
    }

    m_loaders.insert(pluginId, loader);
    m_meta.insert(pluginId, metadata);
    return true;
}

bool PluginManager::loadJsonProtocols(const QString& directoryPath, QStringList* errors)
{
    QDir directory(directoryPath);
    if (!directory.exists()) {
        return true;
    }

    const QFileInfoList entries = directory.entryInfoList(
        QStringList{QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QFileInfo& entry : entries) {
        auto* adapter = new JsonProtocolAdapter();
        QString loadError;
        if (!adapter->loadFromFile(entry.absoluteFilePath(), &loadError)) {
            if (errors) {
                errors->append(QStringLiteral("%1: %2").arg(entry.fileName(), loadError));
            }
            delete adapter;
            continue;
        }
        const QString id = adapter->pluginId();
        if (m_transports.contains(id) || m_protocols.contains(id) || m_jsonById.contains(id)) {
            if (errors) {
                errors->append(QStringLiteral("%1: duplicate plugin id '%2'")
                                   .arg(entry.fileName(), id));
            }
            delete adapter;
            continue;
        }

        PluginMeta metadata;
        metadata.id = id;
        metadata.type = QStringLiteral("protocol");
        metadata.name = adapter->displayName();
        metadata.version = adapter->version();
        metadata.filePath = entry.absoluteFilePath();
        metadata.valid = true;

        m_jsonAdapters.append(adapter);
        m_jsonById.insert(id, adapter);
        m_jsonMeta.insert(id, metadata);
    }
    return true;
}
