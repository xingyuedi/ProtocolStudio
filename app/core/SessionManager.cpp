#include "SessionManager.h"

#include "ChannelService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace {

void setError(QString* err, const QString& text)
{
    if (err) {
        *err = text;
    }
}

QJsonObject channelToJson(const ChannelConfig& channel)
{
    QJsonObject object;
    object.insert(QStringLiteral("channelId"), channel.channelId);
    object.insert(QStringLiteral("name"), channel.name);
    object.insert(QStringLiteral("transportPluginId"), channel.transportPluginId);
    object.insert(QStringLiteral("protocolPluginId"), channel.protocolPluginId);
    object.insert(QStringLiteral("transportConfig"),
                  QJsonObject::fromVariantMap(channel.transportConfig));
    object.insert(QStringLiteral("protocolConfig"),
                  QJsonObject::fromVariantMap(channel.protocolConfig));
    object.insert(QStringLiteral("enabled"), channel.enabled);
    object.insert(QStringLiteral("autoOpen"), channel.autoOpen);
    return object;
}

bool channelFromJson(const QJsonObject& object, int index, ChannelConfig* channel, QString* err)
{
    auto requireString = [&](const QString& key, QString* target) -> bool {
        const QJsonValue value = object.value(key);
        if (!value.isString() || value.toString().trimmed().isEmpty()) {
            setError(err, QStringLiteral("channels[%1]: missing string field '%2'")
                              .arg(index)
                              .arg(key));
            return false;
        }
        *target = value.toString().trimmed();
        return true;
    };

    if (!requireString(QStringLiteral("channelId"), &channel->channelId)
        || !requireString(QStringLiteral("transportPluginId"), &channel->transportPluginId)
        || !requireString(QStringLiteral("protocolPluginId"), &channel->protocolPluginId)) {
        return false;
    }
    channel->name = object.value(QStringLiteral("name")).toString();
    channel->transportConfig = object.value(QStringLiteral("transportConfig")).toObject().toVariantMap();
    channel->protocolConfig = object.value(QStringLiteral("protocolConfig")).toObject().toVariantMap();
    channel->enabled = object.value(QStringLiteral("enabled")).toBool(true);
    channel->autoOpen = object.value(QStringLiteral("autoOpen")).toBool(true);
    return true;
}

} // namespace

SessionManager::SessionManager(ChannelService* channels, QObject* parent)
    : QObject(parent)
    , m_channels(channels)
{
}

QJsonObject SessionManager::toJson(const Session& session)
{
    QJsonArray channels;
    for (const ChannelConfig& channel : session.channels) {
        channels.append(channelToJson(channel));
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("name"), session.name);
    root.insert(QStringLiteral("channels"), channels);
    return root;
}

bool SessionManager::fromJson(const QJsonObject& object, Session* session, QString* err)
{
    if (err) {
        err->clear();
    }
    if (!session) {
        setError(err, QStringLiteral("null session output"));
        return false;
    }
    const QJsonValue channelsValue = object.value(QStringLiteral("channels"));
    if (!channelsValue.isArray()) {
        setError(err, QStringLiteral("session: 'channels' must be an array"));
        return false;
    }

    Session parsed;
    parsed.name = object.value(QStringLiteral("name")).toString(QStringLiteral("default"));
    const QJsonArray array = channelsValue.toArray();
    for (int i = 0; i < array.size(); ++i) {
        if (!array.at(i).isObject()) {
            setError(err, QStringLiteral("channels[%1] must be an object").arg(i));
            return false;
        }
        ChannelConfig channel;
        if (!channelFromJson(array.at(i).toObject(), i, &channel, err)) {
            return false;
        }
        parsed.channels.append(channel);
    }

    *session = parsed;
    return true;
}

bool SessionManager::saveFile(const QString& path, const Session& session, QString* err)
{
    if (err) {
        err->clear();
    }
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        setError(err, QStringLiteral("cannot create directory '%1'").arg(info.absolutePath()));
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(err, QStringLiteral("cannot open '%1': %2").arg(path, file.errorString()));
        return false;
    }
    file.write(QJsonDocument(toJson(session)).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setError(err, QStringLiteral("cannot commit '%1': %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

bool SessionManager::loadFile(const QString& path, Session* session, QString* err)
{
    if (err) {
        err->clear();
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(err, QStringLiteral("cannot open '%1': %2").arg(path, file.errorString()));
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(err, QStringLiteral("%1: invalid JSON at offset %2: %3")
                          .arg(path)
                          .arg(parseError.offset)
                          .arg(parseError.errorString()));
        return false;
    }
    if (!document.isObject()) {
        setError(err, QStringLiteral("%1: root must be a JSON object").arg(path));
        return false;
    }
    return fromJson(document.object(), session, err);
}

bool SessionManager::save(const QString& path, const QList<ChannelConfig>& channels,
                          const QString& name, QString* err) const
{
    Session session;
    session.name = name;
    session.channels = channels;
    return saveFile(path, session, err);
}

bool SessionManager::load(const QString& path, QList<ChannelConfig>* channels, QString* err) const
{
    Session session;
    if (!loadFile(path, &session, err)) {
        return false;
    }
    if (channels) {
        *channels = session.channels;
    }
    return true;
}

bool SessionManager::saveCurrent(const QString& path, const QString& name, QString* err) const
{
    return save(path, currentChannels(), name, err);
}

bool SessionManager::apply(const QList<ChannelConfig>& channels, QStringList* errors)
{
    if (!m_channels) {
        if (errors) {
            errors->append(QStringLiteral("no channel service available"));
        }
        return false;
    }

    const QList<ChannelConfig> existing = m_channels->channels();
    for (const ChannelConfig& channel : existing) {
        m_channels->removeChannel(channel.channelId, nullptr);
    }

    int added = 0;
    int failed = 0;
    for (const ChannelConfig& config : channels) {
        if (!config.enabled) {
            continue;
        }
        QString error;
        if (!m_channels->addChannel(config, &error)) {
            ++failed;
            if (errors) {
                errors->append(QStringLiteral("%1: %2").arg(config.channelId, error));
            }
            continue;
        }
        ++added;
        if (config.autoOpen) {
            if (!m_channels->openChannel(config.channelId, &error)) {
                ++failed;
                if (errors) {
                    errors->append(QStringLiteral("%1: %2").arg(config.channelId, error));
                }
            }
        }
    }

    emit sessionApplied(added, failed);
    return failed == 0;
}

QList<ChannelConfig> SessionManager::currentChannels() const
{
    return m_channels ? m_channels->channels() : QList<ChannelConfig>{};
}
