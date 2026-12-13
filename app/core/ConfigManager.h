#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

/**
 * @brief Application configuration stored in `app.json`.
 *
 * The file currently stores plugin enable flags, an optional plugin directory override
 * and the default session path. Unknown keys are preserved when the file is saved again.
 *
 * @note Thread safety: GUI-thread object; load()/save() perform synchronous file I/O.
 */
class ConfigManager : public QObject {
    Q_OBJECT

public:
    explicit ConfigManager(QObject* parent = nullptr);

    /**
     * @brief Load `app.json`.
     * @return true when the file was loaded or did not exist (defaults are then used).
     *         Returns false for unreadable or malformed JSON.
     */
    bool load(const QString& path, QString* err);

    /// Save the current configuration atomically. Creates parent directories.
    bool save(QString* err);

    /// Path used by the last load()/save().
    QString path() const { return m_path; }
    void setPath(const QString& path) { m_path = path; }

    /// True when an arbitrary key exists in the raw configuration map.
    bool contains(const QString& key) const;
    /// Read an arbitrary key with a fallback.
    QVariant value(const QString& key, const QVariant& defaultValue = {}) const;
    /// Write an arbitrary key (preserved on save).
    void setValue(const QString& key, const QVariant& value);
    /// Full raw configuration map.
    QVariantMap values() const { return m_data; }
    /// True unless the plugin has an explicit false entry.
    bool isPluginEnabled(const QString& pluginId) const;
    /// Persist a plugin enable flag.
    void setPluginEnabled(const QString& pluginId, bool enabled);
    /// Plugin ids explicitly marked true, sorted.
    QStringList enabledPlugins() const;
    /// All plugin ids that have an explicit entry, sorted.
    QStringList knownPlugins() const;

    /// Default Session path, relative to the executable unless absolute.
    QString sessionPath() const;
    /// Change the default Session path.
    void setSessionPath(const QString& path);
    /// Optional plugin directory override, or an empty string.
    QString pluginDirectoryOverride() const;

    /// Create `app.json` with defaults when it is missing. Safe to call repeatedly.
    static bool ensureDefaultFile(const QString& path, QString* err);

private:
    QString m_path;
    QVariantMap m_data;
};
