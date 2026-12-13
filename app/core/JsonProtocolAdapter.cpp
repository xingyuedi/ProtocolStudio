#include "JsonProtocolAdapter.h"

#include <QFileInfo>
#include <QWidget>

JsonProtocolAdapter::JsonProtocolAdapter(QObject* parent)
    : QObject(parent)
{
}

bool JsonProtocolAdapter::loadFromFile(const QString& path, QString* err)
{
    if (!m_engine.loadFromFile(path, err)) {
        return false;
    }
    m_id = m_engine.id().trimmed();
    if (m_id.isEmpty()) {
        m_id = QStringLiteral("json_") + QFileInfo(path).completeBaseName();
    }
    return true;
}

bool JsonProtocolAdapter::loadFromJson(const QJsonObject& rules, const QString& fallbackId,
                                       QString* err)
{
    if (!m_engine.loadFromJson(rules, err)) {
        return false;
    }
    m_id = m_engine.id().trimmed();
    if (m_id.isEmpty()) {
        m_id = fallbackId.trimmed();
    }
    if (m_id.isEmpty()) {
        if (err) {
            *err = QStringLiteral("JSON protocol has no id and no fallback id was supplied");
        }
        return false;
    }
    return true;
}

QString JsonProtocolAdapter::displayName() const
{
    return m_engine.name().isEmpty() ? m_id : m_engine.name();
}

bool JsonProtocolAdapter::init(const QVariantMap& cfg, QString* err)
{
    Q_UNUSED(cfg)
    if (!m_engine.isValid()) {
        if (err) {
            *err = QStringLiteral("JSON protocol '%1' is not configured").arg(m_id);
        }
        return false;
    }
    m_initialized = true;
    return true;
}

void JsonProtocolAdapter::shutdown()
{
    m_initialized = false;
}

QList<ProtocolMessage> JsonProtocolAdapter::decode(const QString& channelId, QByteArray& buffer)
{
    if (!m_initialized) {
        return {};
    }
    return m_engine.decode(channelId, buffer);
}

QByteArray JsonProtocolAdapter::encode(const QString& channelId, const QVariantMap& input,
                                       QString* err)
{
    if (!m_initialized) {
        if (err) {
            *err = QStringLiteral("JSON protocol '%1' is not initialized").arg(m_id);
        }
        return {};
    }
    return m_engine.encode(channelId, input, err);
}

QWidget* JsonProtocolAdapter::createConfigWidget(QWidget* parent)
{
    Q_UNUSED(parent)
    return nullptr;
}
