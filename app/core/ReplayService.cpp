#include "ReplayService.h"

#include "MessageBus.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

namespace {

void setError(QString* err, const QString& text)
{
    if (err) {
        *err = text;
    }
}

QJsonObject messageToJson(const ProtocolMessage& message)
{
    QJsonObject object;
    object.insert(QStringLiteral("channelId"), message.channelId);
    object.insert(QStringLiteral("direction"), directionToString(message.direction));
    object.insert(QStringLiteral("protocolId"), message.protocolId);
    object.insert(QStringLiteral("timestamp"),
                  message.timestamp.toUTC().toString(Qt::ISODateWithMs));
    object.insert(QStringLiteral("rawBase64"), QString::fromLatin1(message.raw.toBase64()));
    object.insert(QStringLiteral("parsed"), QJsonObject::fromVariantMap(message.parsed));
    object.insert(QStringLiteral("valid"), message.valid);
    object.insert(QStringLiteral("error"), message.error);
    object.insert(QStringLiteral("replay"), message.replay);
    return object;
}

bool messageFromJson(const QJsonObject& object, ProtocolMessage* message, QString* err)
{
    if (!object.contains(QStringLiteral("channelId"))) {
        setError(err, QStringLiteral("replay message is missing channelId"));
        return false;
    }
    message->channelId = object.value(QStringLiteral("channelId")).toString();
    message->direction = directionFromString(object.value(QStringLiteral("direction")).toString())
                             .value_or(Direction::Inbound);
    message->protocolId = object.value(QStringLiteral("protocolId")).toString();
    message->timestamp = QDateTime::fromString(
        object.value(QStringLiteral("timestamp")).toString(), Qt::ISODateWithMs);
    if (!message->timestamp.isValid()) {
        message->timestamp = QDateTime::currentDateTime();
    }
    message->raw = QByteArray::fromBase64(
        object.value(QStringLiteral("rawBase64")).toString().toLatin1());
    message->parsed = object.value(QStringLiteral("parsed")).toObject().toVariantMap();
    message->valid = object.value(QStringLiteral("valid")).toBool(true);
    message->error = object.value(QStringLiteral("error")).toString();
    message->replay = object.value(QStringLiteral("replay")).toBool(true);
    return true;
}

} // namespace

ReplayService::ReplayService(MessageBus* bus, QObject* parent)
    : QObject(parent)
    , m_bus(bus)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ReplayService::tick);
}

bool ReplayService::start(const QList<ProtocolMessage>& messages, int intervalMs, QString* err)
{
    if (err) {
        err->clear();
    }
    if (!m_bus) {
        setError(err, QStringLiteral("no message bus available"));
        return false;
    }
    if (m_running) {
        setError(err, QStringLiteral("a replay is already running"));
        return false;
    }
    if (messages.isEmpty()) {
        setError(err, QStringLiteral("nothing to replay"));
        return false;
    }
    if (intervalMs < 0) {
        setError(err, QStringLiteral("interval must not be negative"));
        return false;
    }

    m_queue = messages;
    m_position = 0;
    m_running = true;
    emit started(static_cast<int>(m_queue.size()));

    if (intervalMs == 0) {
        for (ProtocolMessage message : m_queue) {
            message.replay = true;
            m_bus->publish(message);
            ++m_position;
            emit progress(m_position, static_cast<int>(m_queue.size()));
        }
        m_running = false;
        m_queue.clear();
        m_position = 0;
        emit finished();
        return true;
    }

    m_timer.start(intervalMs);
    return true;
}

bool ReplayService::startFromStore(const LogStore& store, const LogFilter& filter, int intervalMs,
                                   QString* err)
{
    return start(store.filtered(filter), intervalMs, err);
}

bool ReplayService::startFromFile(const QString& path, int intervalMs, QString* err)
{
    QList<ProtocolMessage> messages;
    if (!loadFile(path, &messages, err)) {
        return false;
    }
    return start(messages, intervalMs, err);
}

void ReplayService::stop()
{
    if (!m_running) {
        return;
    }
    m_timer.stop();
    m_running = false;
    m_queue.clear();
    m_position = 0;
    emit finished();
}

void ReplayService::tick()
{
    if (!m_running || !m_bus) {
        return;
    }
    if (m_position >= m_queue.size()) {
        m_timer.stop();
        m_running = false;
        m_queue.clear();
        m_position = 0;
        emit finished();
        return;
    }

    ProtocolMessage message = m_queue.at(m_position);
    message.replay = true;
    ++m_position;
    const int total = static_cast<int>(m_queue.size());
    m_bus->publish(message);
    emit progress(m_position, total);

    if (m_position >= total) {
        m_timer.stop();
        m_running = false;
        m_queue.clear();
        m_position = 0;
        emit finished();
    }
}

bool ReplayService::saveFile(const QString& path, const QList<ProtocolMessage>& messages,
                             QString* err)
{
    if (err) {
        err->clear();
    }
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        setError(err, QStringLiteral("cannot create directory '%1'").arg(info.absolutePath()));
        return false;
    }

    QJsonArray array;
    for (const ProtocolMessage& message : messages) {
        array.append(messageToJson(message));
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("messages"), array);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(err, QStringLiteral("cannot open '%1': %2").arg(path, file.errorString()));
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setError(err, QStringLiteral("cannot commit '%1': %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

bool ReplayService::loadFile(const QString& path, QList<ProtocolMessage>* messages, QString* err)
{
    if (err) {
        err->clear();
    }
    if (!messages) {
        setError(err, QStringLiteral("null message output"));
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(err, QStringLiteral("cannot open '%1': %2").arg(path, file.errorString()));
        return false;
    }
    const QByteArray data = file.readAll();

    QJsonParseError parseError{};
    QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    QJsonArray array;

    if (parseError.error == QJsonParseError::NoError) {
        if (document.isObject()) {
            const QJsonValue value = document.object().value(QStringLiteral("messages"));
            if (!value.isArray()) {
                setError(err, QStringLiteral("%1: object must contain a 'messages' array").arg(path));
                return false;
            }
            array = value.toArray();
        } else if (document.isArray()) {
            array = document.array();
        } else {
            setError(err, QStringLiteral("%1: unsupported replay JSON root").arg(path));
            return false;
        }
    } else {
        // NDJSON fallback: one message object per line.
        const QList<QByteArray> lines = data.split('\n');
        for (const QByteArray& rawLine : lines) {
            const QByteArray line = rawLine.trimmed();
            if (line.isEmpty()) {
                continue;
            }
            QJsonParseError lineError{};
            const QJsonDocument lineDocument = QJsonDocument::fromJson(line, &lineError);
            if (lineError.error != QJsonParseError::NoError || !lineDocument.isObject()) {
                setError(err, QStringLiteral("%1: invalid replay JSON at offset %2: %3")
                                  .arg(path)
                                  .arg(parseError.offset)
                                  .arg(parseError.errorString()));
                return false;
            }
            array.append(lineDocument.object());
        }
        if (array.isEmpty()) {
            setError(err, QStringLiteral("%1: invalid replay JSON at offset %2: %3")
                              .arg(path)
                              .arg(parseError.offset)
                              .arg(parseError.errorString()));
            return false;
        }
    }

    QList<ProtocolMessage> loaded;
    for (int i = 0; i < array.size(); ++i) {
        if (!array.at(i).isObject()) {
            setError(err, QStringLiteral("%1: messages[%2] must be an object").arg(path).arg(i));
            return false;
        }
        ProtocolMessage message;
        if (!messageFromJson(array.at(i).toObject(), &message, err)) {
            return false;
        }
        message.replay = true;
        loaded.append(message);
    }
    *messages = loaded;
    return true;
}
