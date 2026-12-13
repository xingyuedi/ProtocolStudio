#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

/**
 * @brief Metadata read from the JSON file that sits next to a plugin binary.
 *
 * Example file (`protocol_echo.json`):
 * @code{.json}
 * {
 *   "id": "protocol_echo",
 *   "type": "protocol",
 *   "name": "Echo Protocol",
 *   "version": "1.0.0",
 *   "dependencies": [],
 *   "capabilities": ["framing:newline"]
 * }
 * @endcode
 *
 * @note Value type; safe to copy across threads. Parsing itself touches the file
 *       system and must be done on the owning thread.
 */
struct PluginMeta {
    QString id;
    QString type;  ///< "transport" or "protocol"
    QString name;
    QString version;
    QStringList dependencies;
    QStringList capabilities;
    /// Optional defaults for the host's generated configuration form.
    QVariantMap defaultConfig;
    /// Absolute path of the metadata file.
    QString filePath;
    /// True only when every required field passed validation.
    bool valid = false;

    bool isTransport() const { return type == QStringLiteral("transport"); }
    bool isProtocol() const { return type == QStringLiteral("protocol"); }
};

/**
 * @brief Parse and validate a plugin metadata JSON file.
 * @param path Path to the JSON file.
 * @param err Optional error detail; cleared on success.
 * @return A fully populated PluginMeta on success. On failure the returned object has
 *         valid == false and @p err contains a human readable reason.
 * @note Thread-safe with respect to other calls as long as each caller passes its own
 *       error pointer; only reads the file system.
 */
PluginMeta parseMetaFile(const QString& path, QString* err);
