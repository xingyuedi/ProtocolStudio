#include "ConfigManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

namespace {
const QString kDefaultSessionPath = QStringLiteral("config/sessions/default.json");
}

ConfigManager::ConfigManager(QObject* parent)
    : QObject(parent)
{
    m_data.insert(QStringLiteral("version"), 1);
    m_data.insert(QStringLiteral("plugins"), QVariantMap{});
    m_data.insert(QStringLiteral("session"), kDefaultSessionPath);
}

bool ConfigManager::load(const QString& path, QString* err)
{
    if (err) {
        err->clear();
    }
    m_path = QFileInfo(path).absoluteFilePath();

    QFile file(m_path);
    if (!file.exists()) {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (err) {
            *err = QStringLiteral("cannot open '%1': %2").arg(m_path, file.errorString());
        }
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (err) {
            *err = QStringLiteral("%1: invalid JSON at offset %2: %3")
                       .arg(m_path)
                       .arg(parseError.offset)
                       .arg(parseError.errorString());
        }
        return false;
    }
    if (!document.isObject()) {
        if (err) {
            *err = QStringLiteral("%1: root must be a JSON object").arg(m_path);
        }
        return false;
    }

    m_data = document.object().toVariantMap();
    if (!m_data.contains(QStringLiteral("version"))) {
        m_data.insert(QStringLiteral("version"), 1);
    }
    return true;
}

bool ConfigManager::save(QString* err)
{
    if (err) {
        err->clear();
    }
    if (m_path.isEmpty()) {
        if (err) {
            *err = QStringLiteral("no app.json path configured");
        }
        return false;
    }

    const QFileInfo info(m_path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (err) {
            *err = QStringLiteral("cannot create directory '%1'").arg(info.absolutePath());
        }
        return false;
    }

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (err) {
            *err = QStringLiteral("cannot write '%1': %2").arg(m_path, file.errorString());
        }
        return false;
    }
    const QJsonDocument document(QJsonObject::fromVariantMap(m_data));
    file.write(document.toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (err) {
            *err = QStringLiteral("cannot commit '%1': %2").arg(m_path, file.errorString());
        }
        return false;
    }
    return true;
}

bool ConfigManager::contains(const QString& key) const
{
    return m_data.contains(key);
}

QVariant ConfigManager::value(const QString& key, const QVariant& defaultValue) const
{
    return m_data.value(key, defaultValue);
}

void ConfigManager::setValue(const QString& key, const QVariant& value)
{
    m_data.insert(key, value);
}

bool ConfigManager::isPluginEnabled(const QString& pluginId) const
{
    const QVariantMap plugins = m_data.value(QStringLiteral("plugins")).toMap();
    return plugins.value(pluginId, true).toBool();
}

void ConfigManager::setPluginEnabled(const QString& pluginId, bool enabled)
{
    QVariantMap plugins = m_data.value(QStringLiteral("plugins")).toMap();
    plugins.insert(pluginId, enabled);
    m_data.insert(QStringLiteral("plugins"), plugins);
}

QStringList ConfigManager::enabledPlugins() const
{
    QStringList result;
    const QVariantMap plugins = m_data.value(QStringLiteral("plugins")).toMap();
    for (auto it = plugins.constBegin(); it != plugins.constEnd(); ++it) {
        if (it.value().toBool()) {
            result.append(it.key());
        }
    }
    result.sort();
    return result;
}

QStringList ConfigManager::knownPlugins() const
{
    QStringList result = m_data.value(QStringLiteral("plugins")).toMap().keys();
    result.sort();
    return result;
}

QString ConfigManager::sessionPath() const
{
    return m_data.value(QStringLiteral("session"), kDefaultSessionPath).toString();
}

void ConfigManager::setSessionPath(const QString& path)
{
    m_data.insert(QStringLiteral("session"), path);
}

QString ConfigManager::pluginDirectoryOverride() const
{
    return m_data.value(QStringLiteral("pluginDirectory")).toString();
}

bool ConfigManager::ensureDefaultFile(const QString& path, QString* err)
{
    if (QFileInfo::exists(path)) {
        return true;
    }
    ConfigManager manager;
    manager.setPath(path);
    return manager.save(err);
}
