#include "JsonConfigEngine.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <limits>

namespace {

void setError(QString* err, const QString& text)
{
    if (err) {
        *err = text;
    }
}

void appendError(ProtocolMessage* message, const QString& text)
{
    message->valid = false;
    if (message->error.isEmpty()) {
        message->error = text;
    } else {
        message->error += QStringLiteral("; ") + text;
    }
}

QString normalizedType(const QString& type)
{
    const QString lower = type.trimmed().toLower();
    if (lower == QStringLiteral("u8")) return QStringLiteral("uint8");
    if (lower == QStringLiteral("u16")) return QStringLiteral("uint16");
    if (lower == QStringLiteral("u32")) return QStringLiteral("uint32");
    if (lower == QStringLiteral("u64")) return QStringLiteral("uint64");
    if (lower == QStringLiteral("i8")) return QStringLiteral("int8");
    if (lower == QStringLiteral("i16")) return QStringLiteral("int16");
    if (lower == QStringLiteral("i32")) return QStringLiteral("int32");
    if (lower == QStringLiteral("i64")) return QStringLiteral("int64");
    if (lower == QStringLiteral("float")) return QStringLiteral("float32");
    if (lower == QStringLiteral("double")) return QStringLiteral("float64");
    return lower;
}

bool isNumericType(const QString& type)
{
    return type == QStringLiteral("uint8") || type == QStringLiteral("uint16")
        || type == QStringLiteral("uint32") || type == QStringLiteral("uint64")
        || type == QStringLiteral("int8") || type == QStringLiteral("int16")
        || type == QStringLiteral("int32") || type == QStringLiteral("int64")
        || type == QStringLiteral("float32") || type == QStringLiteral("float64")
        || type == QStringLiteral("bool");
}

bool isSignedType(const QString& type)
{
    return type == QStringLiteral("int8") || type == QStringLiteral("int16")
        || type == QStringLiteral("int32") || type == QStringLiteral("int64");
}

int resolveIndex(int index, int frameSize)
{
    return index < 0 ? frameSize + index : index;
}

quint64 readUnsigned(const QByteArray& data, int offset, int size, bool littleEndian)
{
    quint64 value = 0;
    for (int i = 0; i < size; ++i) {
        const quint64 byte = static_cast<quint8>(data.at(offset + i));
        const int shift = littleEndian ? i * 8 : (size - 1 - i) * 8;
        value |= byte << shift;
    }
    return value;
}

void writeUnsigned(QByteArray* data, int offset, int size, quint64 value, bool littleEndian)
{
    for (int i = 0; i < size; ++i) {
        const int shift = littleEndian ? i * 8 : (size - 1 - i) * 8;
        (*data)[offset + i] = static_cast<char>((value >> shift) & 0xFFu);
    }
}

quint16 crc16Modbus(const QByteArray& data, int begin, int end)
{
    quint16 crc = 0xFFFF;
    for (int i = begin; i < end; ++i) {
        crc ^= static_cast<quint8>(data.at(i));
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x0001) {
                crc = static_cast<quint16>((crc >> 1) ^ 0xA001);
            } else {
                crc = static_cast<quint16>(crc >> 1);
            }
        }
    }
    return crc;
}

bool parseObjectInteger(const QJsonObject& object, const QString& key, int* value,
                        QString* err, const QString& context, bool required,
                        int fallback = 0)
{
    if (!object.contains(key)) {
        if (required) {
            setError(err, QStringLiteral("%1: missing required field '%2'").arg(context, key));
            return false;
        }
        *value = fallback;
        return true;
    }
    const QJsonValue json = object.value(key);
    if (!json.isDouble()) {
        setError(err, QStringLiteral("%1: field '%2' must be a number").arg(context, key));
        return false;
    }
    const double number = json.toDouble();
    if (number != static_cast<double>(static_cast<int>(number))) {
        setError(err, QStringLiteral("%1: field '%2' must be an integer").arg(context, key));
        return false;
    }
    *value = static_cast<int>(number);
    return true;
}

bool parseByteOrder(const QJsonObject& object, const QString& key, bool* littleEndian,
                    QString* err, const QString& context)
{
    if (!object.contains(key)) {
        *littleEndian = false;
        return true;
    }
    const QString order = object.value(key).toString().toLower();
    if (order == QStringLiteral("little") || order == QStringLiteral("le")) {
        *littleEndian = true;
        return true;
    }
    if (order == QStringLiteral("big") || order == QStringLiteral("be")) {
        *littleEndian = false;
        return true;
    }
    setError(err, QStringLiteral("%1: field '%2' must be 'big' or 'little'").arg(context, key));
    return false;
}

QString jsonContext(const QString& path, const QString& section)
{
    return path.isEmpty() ? section : QStringLiteral("%1: %2").arg(path, section);
}

} // namespace

QByteArray JsonConfigEngine::parseHex(const QString& text, bool* ok)
{
    if (ok) {
        *ok = true;
    }
    QString cleaned = text.trimmed();
    cleaned.remove(QRegularExpression(QStringLiteral("0[xX]")));
    cleaned.remove(QRegularExpression(QStringLiteral("[\\s,;:_-]")));
    if (cleaned.isEmpty()) {
        return {};
    }
    static const QRegularExpression valid(QStringLiteral("^[0-9A-Fa-f]+$"));
    if (!valid.match(cleaned).hasMatch() || (cleaned.size() % 2) != 0) {
        if (ok) {
            *ok = false;
        }
        return {};
    }
    return QByteArray::fromHex(cleaned.toLatin1());
}

bool JsonConfigEngine::loadFromFile(const QString& path, QString* err)
{
    if (err) {
        err->clear();
    }
    m_valid = false;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(err, QStringLiteral("cannot open JSON protocol '%1': %2")
                          .arg(path, file.errorString()));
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

    QString detail;
    if (!loadFromJson(document.object(), &detail)) {
        setError(err, QStringLiteral("%1: %2").arg(path, detail));
        return false;
    }
    return true;
}

bool JsonConfigEngine::loadFromJson(const QJsonObject& rules, QString* err)
{
    if (err) {
        err->clear();
    }
    m_valid = false;
    m_rules = {};
    m_id.clear();
    m_name.clear();
    m_version.clear();
    m_fields.clear();
    m_framing = FramingRule{};
    m_checksum = ChecksumRule{};

    const QString context = QStringLiteral("protocol rules");
    m_id = rules.value(QStringLiteral("id")).toString();
    m_name = rules.value(QStringLiteral("name")).toString();
    m_version = rules.value(QStringLiteral("version")).toString(QStringLiteral("1.0"));

    const QJsonValue framingValue = rules.value(QStringLiteral("framing"));
    if (!framingValue.isObject()) {
        setError(err, QStringLiteral("%1: 'framing' must be an object").arg(context));
        return false;
    }
    const QJsonObject framingObject = framingValue.toObject();
    m_framing.type = framingObject.value(QStringLiteral("type")).toString().toLower();
    if (m_framing.type.isEmpty()) {
        setError(err, QStringLiteral("%1: framing.type is required").arg(context));
        return false;
    }
    if (!parseObjectInteger(framingObject, QStringLiteral("maxFrame"), &m_framing.maxFrame,
                            err, context, false, 1024 * 1024)) {
        return false;
    }
    if (m_framing.maxFrame <= 0 || m_framing.maxFrame > 64 * 1024 * 1024) {
        setError(err, QStringLiteral("%1: framing.maxFrame must be between 1 and 67108864")
                          .arg(context));
        return false;
    }

    if (m_framing.type == QStringLiteral("delimiter")) {
        bool startOk = true;
        bool endOk = true;
        m_framing.startDelimiter = parseHex(framingObject.value(QStringLiteral("start")).toString(),
                                            &startOk);
        m_framing.endDelimiter = parseHex(framingObject.value(QStringLiteral("end")).toString(),
                                          &endOk);
        if (!startOk || !endOk) {
            setError(err, QStringLiteral("%1: delimiter start/end must be hexadecimal").arg(context));
            return false;
        }
        if (m_framing.startDelimiter.isEmpty() && m_framing.endDelimiter.isEmpty()) {
            setError(err, QStringLiteral("%1: delimiter framing needs 'start' or 'end'").arg(context));
            return false;
        }
        m_framing.includeDelimiters =
            framingObject.value(QStringLiteral("includeDelimiters")).toBool(true);
    } else if (m_framing.type == QStringLiteral("fixed")) {
        if (!parseObjectInteger(framingObject, QStringLiteral("size"), &m_framing.fixedSize,
                                err, context, true)) {
            return false;
        }
        if (m_framing.fixedSize <= 0 || m_framing.fixedSize > m_framing.maxFrame) {
            setError(err, QStringLiteral("%1: fixed size must be between 1 and maxFrame")
                              .arg(context));
            return false;
        }
    } else if (m_framing.type == QStringLiteral("lengthfield")) {
        if (!parseObjectInteger(framingObject, QStringLiteral("offset"), &m_framing.lengthOffset,
                                err, context, true)
            || !parseObjectInteger(framingObject, QStringLiteral("size"), &m_framing.lengthSize,
                                   err, context, true)
            || !parseObjectInteger(framingObject, QStringLiteral("adjust"),
                                   &m_framing.lengthAdjust, err, context, false, 0)
            || !parseByteOrder(framingObject, QStringLiteral("endian"),
                               &m_framing.lengthLittleEndian, err, context)) {
            return false;
        }
        if (m_framing.lengthOffset < 0 || m_framing.lengthSize < 1
            || m_framing.lengthSize > 8
            || m_framing.lengthOffset + m_framing.lengthSize > m_framing.maxFrame) {
            setError(err, QStringLiteral("%1: invalid lengthField offset/size").arg(context));
            return false;
        }
        m_framing.lengthIncludesHeader =
            framingObject.value(QStringLiteral("includesHeader"))
                .toBool(framingObject.value(QStringLiteral("lengthIncludesHeader")).toBool(false));
    } else {
        setError(err, QStringLiteral("%1: unsupported framing.type '%2'")
                          .arg(context, m_framing.type));
        return false;
    }

    if (rules.contains(QStringLiteral("fields"))) {
        const QJsonValue fieldsValue = rules.value(QStringLiteral("fields"));
        if (!fieldsValue.isArray()) {
            setError(err, QStringLiteral("%1: 'fields' must be an array").arg(context));
            return false;
        }
        QSet<QString> names;
        const QJsonArray fieldArray = fieldsValue.toArray();
        for (int i = 0; i < fieldArray.size(); ++i) {
            if (!fieldArray.at(i).isObject()) {
                setError(err, QStringLiteral("%1: fields[%2] must be an object").arg(context).arg(i));
                return false;
            }
            const QJsonObject object = fieldArray.at(i).toObject();
            const QString fieldContext = QStringLiteral("%1: fields[%2]").arg(context).arg(i);
            FieldRule rule;
            rule.name = object.value(QStringLiteral("name")).toString().trimmed();
            rule.label = object.value(QStringLiteral("label")).toString();
            if (rule.name.isEmpty()) {
                setError(err, QStringLiteral("%1: name is required").arg(fieldContext));
                return false;
            }
            if (names.contains(rule.name)) {
                setError(err, QStringLiteral("%1: duplicate field name '%2'")
                                  .arg(fieldContext, rule.name));
                return false;
            }
            names.insert(rule.name);

            if (!parseObjectInteger(object, QStringLiteral("offset"), &rule.offset,
                                    err, fieldContext, true)
                || !parseObjectInteger(object, QStringLiteral("size"), &rule.size,
                                       err, fieldContext, true)
                || !parseByteOrder(object, QStringLiteral("endian"),
                                   &rule.littleEndian, err, fieldContext)) {
                return false;
            }
            rule.type = normalizedType(object.value(QStringLiteral("type"))
                                           .toString(QStringLiteral("bytes")));
            if (rule.offset < 0 || rule.size <= 0 || rule.offset + rule.size > m_framing.maxFrame) {
                setError(err, QStringLiteral("%1: invalid offset/size").arg(fieldContext));
                return false;
            }
            if (m_framing.type == QStringLiteral("fixed")
                && rule.offset + rule.size > m_framing.fixedSize) {
                setError(err, QStringLiteral("%1: field exceeds fixed frame size").arg(fieldContext));
                return false;
            }
            const bool supported = isNumericType(rule.type)
                || rule.type == QStringLiteral("string")
                || rule.type == QStringLiteral("bytes")
                || rule.type == QStringLiteral("bcd");
            if (!supported) {
                setError(err, QStringLiteral("%1: unsupported field type '%2'")
                                  .arg(fieldContext, rule.type));
                return false;
            }
            if ((rule.type == QStringLiteral("float32") && rule.size != 4)
                || (rule.type == QStringLiteral("float64") && rule.size != 8)) {
                setError(err, QStringLiteral("%1: float field has invalid size").arg(fieldContext));
                return false;
            }
            if (rule.type == QStringLiteral("bool") && rule.size != 1) {
                setError(err, QStringLiteral("%1: bool field size must be 1").arg(fieldContext));
                return false;
            }
            if (isNumericType(rule.type) && (rule.size < 1 || rule.size > 8)) {
                setError(err, QStringLiteral("%1: numeric field size must be 1..8")
                                  .arg(fieldContext));
                return false;
            }
            if (object.contains(QStringLiteral("scale"))) {
                const QJsonValue scale = object.value(QStringLiteral("scale"));
                if (!scale.isDouble() || scale.toDouble() == 0.0) {
                    setError(err, QStringLiteral("%1: scale must be a non-zero number")
                                      .arg(fieldContext));
                    return false;
                }
                rule.scale = scale.toDouble();
            }
            rule.encoding = object.value(QStringLiteral("encoding"))
                                .toString(QStringLiteral("utf-8"));
            rule.unit = object.value(QStringLiteral("unit")).toString();

            if (object.contains(QStringLiteral("bits"))) {
                const bool integerType = rule.type.startsWith(QStringLiteral("int"))
                    || rule.type.startsWith(QStringLiteral("uint"));
                if (!integerType || rule.type == QStringLiteral("bool")) {
                    setError(err, QStringLiteral("%1: bit fields require an integer field")
                                      .arg(fieldContext));
                    return false;
                }
                if (rule.scale != 1.0) {
                    setError(err, QStringLiteral("%1: bit fields cannot use scale")
                                      .arg(fieldContext));
                    return false;
                }
                const QJsonValue bitsValue = object.value(QStringLiteral("bits"));
                if (!bitsValue.isArray()) {
                    setError(err, QStringLiteral("%1: 'bits' must be an array")
                                      .arg(fieldContext));
                    return false;
                }
                const QJsonArray bitsArray = bitsValue.toArray();
                QList<QPair<int, int>> occupied;
                for (int bitIndex = 0; bitIndex < bitsArray.size(); ++bitIndex) {
                    const QString bitContext = QStringLiteral("%1.bits[%2]")
                                                   .arg(fieldContext).arg(bitIndex);
                    if (!bitsArray.at(bitIndex).isObject()) {
                        setError(err, QStringLiteral("%1: must be an object").arg(bitContext));
                        return false;
                    }
                    const QJsonObject bitObject = bitsArray.at(bitIndex).toObject();
                    BitFieldRule bit;
                    bit.name = bitObject.value(QStringLiteral("name")).toString().trimmed();
                    bit.label = bitObject.value(QStringLiteral("label")).toString();
                    if (bit.name.isEmpty()) {
                        setError(err, QStringLiteral("%1: name is required").arg(bitContext));
                        return false;
                    }
                    if (names.contains(bit.name)) {
                        setError(err, QStringLiteral("%1: duplicate name '%2'")
                                          .arg(bitContext, bit.name));
                        return false;
                    }
                    if (!parseObjectInteger(bitObject, QStringLiteral("bitOffset"),
                                            &bit.bitOffset, err, bitContext, true)
                        || !parseObjectInteger(bitObject, QStringLiteral("bitSize"),
                                               &bit.bitSize, err, bitContext, true)) {
                        return false;
                    }
                    if (bit.bitOffset < 0 || bit.bitSize < 1 || bit.bitSize > 64
                        || bit.bitOffset + bit.bitSize > rule.size * 8) {
                        setError(err, QStringLiteral("%1: bitOffset/bitSize out of range")
                                          .arg(bitContext));
                        return false;
                    }
                    for (const auto& range : occupied) {
                        if (bit.bitOffset < range.second
                            && bit.bitOffset + bit.bitSize > range.first) {
                            setError(err, QStringLiteral("%1: bit range overlaps a previous bit field")
                                              .arg(bitContext));
                            return false;
                        }
                    }
                    occupied.append(qMakePair(bit.bitOffset, bit.bitOffset + bit.bitSize));
                    names.insert(bit.name);
                    rule.bits.append(bit);
                }
            }

            m_fields.append(rule);
        }
    }

    m_checksum = ChecksumRule{};
    m_checksum.type = QStringLiteral("none");
    if (rules.contains(QStringLiteral("checksum"))) {
        const QJsonValue checksumValue = rules.value(QStringLiteral("checksum"));
        if (!checksumValue.isObject()) {
            setError(err, QStringLiteral("%1: 'checksum' must be an object").arg(context));
            return false;
        }
        const QJsonObject object = checksumValue.toObject();
        const QString checksumContext = QStringLiteral("%1: checksum").arg(context);
        m_checksum.type = object.value(QStringLiteral("type")).toString(QStringLiteral("none"))
                              .toLower();
        if (m_checksum.type == QStringLiteral("crc16modbus")) {
            m_checksum.type = QStringLiteral("crc16");
            m_checksum.algorithm = QStringLiteral("modbus");
        }
        if (m_checksum.type == QStringLiteral("crc16")) {
            m_checksum.algorithm = object.value(QStringLiteral("algorithm"))
                                       .toString(QStringLiteral("modbus")).toLower();
            if (m_checksum.algorithm != QStringLiteral("modbus")) {
                setError(err, QStringLiteral("%1: only the modbus crc16 algorithm is supported")
                                  .arg(checksumContext));
                return false;
            }
            m_checksum.fieldOffset = -2;
            m_checksum.rangeEnd = -2;
            m_checksum.littleEndian = true;
        } else if (m_checksum.type == QStringLiteral("sum8")) {
            m_checksum.fieldOffset = -1;
            m_checksum.rangeEnd = -1;
            m_checksum.littleEndian = true;
        } else if (m_checksum.type != QStringLiteral("none")) {
            setError(err, QStringLiteral("%1: unsupported checksum type '%2'")
                              .arg(checksumContext, m_checksum.type));
            return false;
        }

        if (!parseObjectInteger(object, QStringLiteral("offset"), &m_checksum.fieldOffset,
                                err, checksumContext, false, m_checksum.fieldOffset)) {
            return false;
        }
        if (!parseByteOrder(object, QStringLiteral("byteOrder"),
                            &m_checksum.littleEndian, err, checksumContext)) {
            return false;
        }
        m_checksum.fieldName = object.value(QStringLiteral("field")).toString();
        const QJsonValue rangeValue = object.value(QStringLiteral("range"));
        if (!rangeValue.isUndefined()) {
            if (!rangeValue.isArray() || rangeValue.toArray().size() != 2
                || !rangeValue.toArray().at(0).isDouble()
                || !rangeValue.toArray().at(1).isDouble()) {
                setError(err, QStringLiteral("%1: range must be [begin, end]").arg(checksumContext));
                return false;
            }
            m_checksum.rangeBegin = rangeValue.toArray().at(0).toInt();
            m_checksum.rangeEnd = rangeValue.toArray().at(1).toInt();
        }
    }

    m_rules = rules;
    m_valid = true;
    return true;
}

QList<ProtocolMessage> JsonConfigEngine::decode(const QString& channelId, QByteArray& buffer)
{
    if (!m_valid) {
        return {};
    }
    if (m_framing.type == QStringLiteral("delimiter")) {
        return decodeDelimiter(channelId, buffer);
    }
    if (m_framing.type == QStringLiteral("fixed")) {
        return decodeFixed(channelId, buffer);
    }
    if (m_framing.type == QStringLiteral("lengthfield")) {
        return decodeLengthField(channelId, buffer);
    }
    return {};
}

QList<ProtocolMessage> JsonConfigEngine::decodeDelimiter(const QString& channelId,
                                                         QByteArray& buffer)
{
    QList<ProtocolMessage> result;
    const QByteArray& start = m_framing.startDelimiter;
    const QByteArray& end = m_framing.endDelimiter;

    for (int guard = 0; guard < 10000 && !buffer.isEmpty(); ++guard) {
        qsizetype frameSize = 0;
        if (start.isEmpty()) {
            const qsizetype endIndex = buffer.indexOf(end);
            if (endIndex < 0) {
                if (buffer.size() > m_framing.maxFrame) {
                    ProtocolMessage message = makeMessage(channelId, buffer);
                    appendError(&message, QStringLiteral("frame exceeds maxFrame"));
                    result.append(message);
                    buffer.clear();
                }
                break;
            }
            frameSize = endIndex + end.size();
        } else {
            const qsizetype startIndex = buffer.indexOf(start);
            if (startIndex < 0) {
                // Keep a possible partial start delimiter, discard the rest.
                const qsizetype keep = std::max<qsizetype>(0, start.size() - 1);
                if (buffer.size() > keep) {
                    buffer.remove(0, buffer.size() - keep);
                }
                break;
            }
            if (startIndex > 0) {
                buffer.remove(0, startIndex);
            }
            const qsizetype endIndex = buffer.indexOf(end, start.size());
            if (endIndex < 0) {
                if (buffer.size() > m_framing.maxFrame) {
                    ProtocolMessage message = makeMessage(channelId, buffer);
                    appendError(&message, QStringLiteral("frame exceeds maxFrame"));
                    result.append(message);
                    buffer.clear();
                }
                break;
            }
            frameSize = endIndex + end.size();
        }

        if (frameSize <= 0 || frameSize > buffer.size()) {
            break;
        }

        QByteArray frame = buffer.left(frameSize);
        buffer.remove(0, frameSize);

        if (!m_framing.includeDelimiters) {
            qsizetype left = start.isEmpty() ? 0 : start.size();
            qsizetype right = end.isEmpty() ? 0 : end.size();
            if (left + right <= frame.size()) {
                frame = frame.mid(left, frame.size() - left - right);
            }
        }

        result.append(makeMessage(channelId, frame));
    }
    return result;
}

QList<ProtocolMessage> JsonConfigEngine::decodeFixed(const QString& channelId, QByteArray& buffer)
{
    QList<ProtocolMessage> result;
    while (buffer.size() >= m_framing.fixedSize && result.size() < 10000) {
        const QByteArray frame = buffer.left(m_framing.fixedSize);
        buffer.remove(0, m_framing.fixedSize);
        result.append(makeMessage(channelId, frame));
    }
    return result;
}

QList<ProtocolMessage> JsonConfigEngine::decodeLengthField(const QString& channelId,
                                                           QByteArray& buffer)
{
    QList<ProtocolMessage> result;
    const int headerSize = m_framing.lengthOffset + m_framing.lengthSize;

    for (int guard = 0; guard < 10000; ++guard) {
        if (buffer.size() < headerSize) {
            break;
        }
        const quint64 declared = readUnsigned(buffer, m_framing.lengthOffset,
                                              m_framing.lengthSize,
                                              m_framing.lengthLittleEndian);
        const qint64 totalSigned = m_framing.lengthIncludesHeader
            ? static_cast<qint64>(declared) + m_framing.lengthAdjust
            : static_cast<qint64>(headerSize) + static_cast<qint64>(declared)
                  + m_framing.lengthAdjust;
        if (totalSigned <= 0 || totalSigned > m_framing.maxFrame) {
            ProtocolMessage message = makeMessage(channelId, buffer);
            appendError(&message, QStringLiteral("invalid length field %1 (frame size %2)")
                                      .arg(declared)
                                      .arg(totalSigned));
            result.append(message);
            buffer.clear();
            break;
        }
        const int total = static_cast<int>(totalSigned);
        if (total < headerSize) {
            ProtocolMessage message = makeMessage(channelId, buffer);
            appendError(&message, QStringLiteral("length field yields a frame shorter than "
                                                 "its header"));
            result.append(message);
            buffer.clear();
            break;
        }
        if (buffer.size() < total) {
            break;
        }
        const QByteArray frame = buffer.left(total);
        buffer.remove(0, total);
        result.append(makeMessage(channelId, frame));
    }
    return result;
}

ProtocolMessage JsonConfigEngine::makeMessage(const QString& channelId,
                                              const QByteArray& frame) const
{
    ProtocolMessage message;
    message.channelId = channelId;
    message.direction = Direction::Inbound;
    message.protocolId = m_id;
    message.raw = frame;
    message.timestamp = QDateTime::currentDateTime();
    message.valid = true;
    extractFields(frame, &message);
    verifyChecksum(frame, &message);
    return message;
}

void JsonConfigEngine::extractFields(const QByteArray& frame, ProtocolMessage* message) const
{
    for (const FieldRule& rule : m_fields) {
        if (rule.offset < 0 || rule.size <= 0 || rule.offset + rule.size > frame.size()) {
            appendError(message, QStringLiteral("field '%1' is out of frame bounds").arg(rule.name));
            continue;
        }
        const QByteArray bytes = frame.mid(rule.offset, rule.size);
        QVariant value;
        if (rule.type == QStringLiteral("string")) {
            const int nul = bytes.indexOf('\0');
            const QByteArray textBytes = nul >= 0 ? bytes.left(nul) : bytes;
            if (rule.encoding.compare(QStringLiteral("latin1"), Qt::CaseInsensitive) == 0
                || rule.encoding.compare(QStringLiteral("ascii"), Qt::CaseInsensitive) == 0) {
                value = QString::fromLatin1(textBytes);
            } else {
                value = QString::fromUtf8(textBytes);
            }
        } else if (rule.type == QStringLiteral("bytes")) {
            value = bytes;
        } else if (rule.type == QStringLiteral("bcd")) {
            QString digits;
            digits.reserve(rule.size * 2);
            bool bcdValid = true;
            for (const char raw : bytes) {
                const int high = (static_cast<quint8>(raw) >> 4) & 0x0F;
                const int low = static_cast<quint8>(raw) & 0x0F;
                if (high > 9 || low > 9) {
                    bcdValid = false;
                    break;
                }
                digits.append(QChar('0' + high));
                digits.append(QChar('0' + low));
            }
            if (!bcdValid) {
                appendError(message, QStringLiteral("field '%1' contains invalid BCD")
                                         .arg(rule.name));
            }
            value = digits;
        } else if (rule.type == QStringLiteral("float32")) {
            const quint32 bits = static_cast<quint32>(
                readUnsigned(bytes, 0, 4, rule.littleEndian));
            float number = 0.0f;
            std::memcpy(&number, &bits, sizeof(number));
            value = static_cast<double>(number);
        } else if (rule.type == QStringLiteral("float64")) {
            const quint64 bits = readUnsigned(bytes, 0, 8, rule.littleEndian);
            double number = 0.0;
            std::memcpy(&number, &bits, sizeof(number));
            value = number;
        } else if (rule.type == QStringLiteral("bool")) {
            value = bytes.at(0) != 0;
        } else {
            quint64 raw = readUnsigned(bytes, 0, rule.size, rule.littleEndian);
            const quint64 rawBits = raw;
            if (isSignedType(rule.type) && rule.size < 8
                && (raw & (1ULL << (rule.size * 8 - 1)))) {
                raw |= ~((1ULL << (rule.size * 8)) - 1ULL);
            }
            if (isSignedType(rule.type)) {
                value = static_cast<qint64>(raw);
            } else if (rule.size == 8) {
                value = QVariant::fromValue<qulonglong>(raw);
            } else {
                value = QVariant::fromValue<qulonglong>(raw);
            }
            if (rule.scale != 1.0) {
                value = value.toDouble() * rule.scale;
            }
            message->parsed.insert(rule.name, value);
            for (const BitFieldRule& bit : rule.bits) {
                const quint64 mask = bit.bitSize == 64
                    ? std::numeric_limits<quint64>::max()
                    : ((1ULL << bit.bitSize) - 1ULL);
                const quint64 bitValue = (rawBits >> bit.bitOffset) & mask;
                if (bit.bitSize == 1) {
                    message->parsed.insert(bit.name, QVariant(bitValue != 0));
                } else {
                    message->parsed.insert(bit.name,
                                           QVariant::fromValue<qulonglong>(bitValue));
                }
            }
            continue;
        }
        message->parsed.insert(rule.name, value);
    }
}

bool JsonConfigEngine::verifyChecksum(const QByteArray& frame, ProtocolMessage* message) const
{
    if (m_checksum.type == QStringLiteral("none")) {
        return true;
    }
    const int checksumSize = m_checksum.type == QStringLiteral("crc16") ? 2 : 1;
    int offset = m_checksum.fieldOffset;
    if (offset < 0) {
        offset = frame.size() + offset;
    }
    if (offset < 0 || offset + checksumSize > frame.size()) {
        appendError(message, QStringLiteral("checksum field is out of frame bounds"));
        return false;
    }

    int begin = resolveIndex(m_checksum.rangeBegin, frame.size());
    int end = resolveIndex(m_checksum.rangeEnd, frame.size());
    if (begin < 0 || end > frame.size() || begin >= end) {
        appendError(message, QStringLiteral("checksum range [%1,%2) is invalid")
                                 .arg(begin)
                                 .arg(end));
        return false;
    }

    quint64 stored = 0;
    quint64 computed = 0;
    if (m_checksum.type == QStringLiteral("sum8")) {
        quint8 sum = 0;
        for (int i = begin; i < end; ++i) {
            sum = static_cast<quint8>(sum + static_cast<quint8>(frame.at(i)));
        }
        computed = sum;
        stored = static_cast<quint8>(frame.at(offset));
    } else {
        const quint16 crc = crc16Modbus(frame, begin, end);
        computed = crc;
        stored = readUnsigned(frame, offset, 2, m_checksum.littleEndian);
    }

    if (!m_checksum.fieldName.isEmpty()) {
        message->parsed.insert(m_checksum.fieldName, QVariant::fromValue<qulonglong>(stored));
    }

    if (stored != computed) {
        appendError(message, QStringLiteral("checksum mismatch (expected 0x%1, got 0x%2)")
                                 .arg(computed, 0, 16)
                                 .arg(stored, 0, 16));
        return false;
    }
    return true;
}

QByteArray JsonConfigEngine::encode(const QString& channelId, const QVariantMap& input,
                                    QString* err) const
{
    Q_UNUSED(channelId)
    if (err) {
        err->clear();
    }
    if (!m_valid) {
        setError(err, QStringLiteral("protocol engine is not configured"));
        return {};
    }

    if (input.contains(QStringLiteral("rawHex"))) {
        bool ok = false;
        const QByteArray raw = parseHex(input.value(QStringLiteral("rawHex")).toString(), &ok);
        if (!ok) {
            setError(err, QStringLiteral("rawHex is not valid hexadecimal"));
            return {};
        }
        return raw;
    }
    if (input.contains(QStringLiteral("raw"))) {
        const QVariant raw = input.value(QStringLiteral("raw"));
        if (raw.canConvert<QByteArray>()) {
            return raw.toByteArray();
        }
        return raw.toString().toUtf8();
    }

    return buildFrame(input, err);
}

bool JsonConfigEngine::writeFields(QByteArray* target, const QVariantMap& input,
                                   QString* err) const
{
    for (const FieldRule& rule : m_fields) {
        QVariant value;
        if (!rule.bits.isEmpty()) {
            quint64 combined = input.value(rule.name, 0).toULongLong();
            for (const BitFieldRule& bit : rule.bits) {
                if (!input.contains(bit.name)) {
                    continue;
                }
                const QVariant rawBitValue = input.value(bit.name);
                const quint64 bitValue = rawBitValue.typeId() == QMetaType::Bool
                    ? (rawBitValue.toBool() ? 1ULL : 0ULL)
                    : rawBitValue.toULongLong();
                const quint64 mask = bit.bitSize == 64
                    ? std::numeric_limits<quint64>::max()
                    : ((1ULL << bit.bitSize) - 1ULL);
                combined = (combined & ~(mask << bit.bitOffset))
                    | ((bitValue & mask) << bit.bitOffset);
            }
            value = QVariant::fromValue<qulonglong>(combined);
        } else {
            if (!input.contains(rule.name)) {
                continue;
            }
            value = input.value(rule.name);
        }
        if (!writeField(target, rule, value, err)) {
            return false;
        }
    }
    return true;
}

QByteArray JsonConfigEngine::buildFrame(const QVariantMap& input, QString* err) const
{
    int fieldEnd = 0;
    for (const FieldRule& rule : m_fields) {
        fieldEnd = std::max(fieldEnd, rule.offset + rule.size);
    }

    // When delimiters are excluded from the frame, field offsets and the checksum
    // range are relative to the payload. Build the payload first, then wrap it;
    // writing fields directly into the framed buffer would overwrite the start
    // delimiter for offset 0 and make the Echo round trip undecodable.
    if (m_framing.type == QStringLiteral("delimiter")
        && !m_framing.includeDelimiters) {
        const int payloadSize = std::max(fieldEnd,
                                         input.value(QStringLiteral("payloadSize"), 0).toInt());
        if (payloadSize < 0) {
            setError(err, QStringLiteral("cannot infer delimiter payload size"));
            return {};
        }
        QByteArray payload(payloadSize, '\0');
        if (!writeFields(&payload, input, err)) {
            return {};
        }
        QByteArray frame;
        frame.reserve(m_framing.startDelimiter.size() + payload.size()
                      + m_framing.endDelimiter.size());
        frame.append(m_framing.startDelimiter);
        frame.append(payload);
        frame.append(m_framing.endDelimiter);
        if (frame.size() > m_framing.maxFrame) {
            setError(err, QStringLiteral("frame size %1 exceeds maxFrame").arg(frame.size()));
            return {};
        }
        if (!appendChecksum(&frame, err)) {
            return {};
        }
        return frame;
    }

    int frameSize = fieldEnd;
    if (m_framing.type == QStringLiteral("fixed")) {
        frameSize = m_framing.fixedSize;
    } else if (m_framing.type == QStringLiteral("lengthfield")) {
        frameSize = std::max(frameSize, m_framing.lengthOffset + m_framing.lengthSize);
    } else if (m_framing.type == QStringLiteral("delimiter")) {
        frameSize = std::max(frameSize, static_cast<int>(m_framing.startDelimiter.size()));
        frameSize = std::max(frameSize, input.value(QStringLiteral("payloadSize"), 0).toInt());
    }
    frameSize = std::max(frameSize, input.value(QStringLiteral("frameSize"), 0).toInt());
    if (frameSize <= 0) {
        setError(err, QStringLiteral("cannot infer frame size; provide fields or frameSize"));
        return {};
    }
    if (frameSize > m_framing.maxFrame) {
        setError(err, QStringLiteral("frame size %1 exceeds maxFrame").arg(frameSize));
        return {};
    }

    QByteArray frame(frameSize, '\0');

    if (m_framing.type == QStringLiteral("delimiter")
        && !m_framing.startDelimiter.isEmpty()) {
        if (m_framing.startDelimiter.size() > frame.size()) {
            frame.resize(m_framing.startDelimiter.size());
        }
        frame.replace(0, m_framing.startDelimiter.size(), m_framing.startDelimiter);
    }

    if (!writeFields(&frame, input, err)) {
        return {};
    }
    if (m_framing.type == QStringLiteral("delimiter")
        && !m_framing.endDelimiter.isEmpty()) {
        frame.append(m_framing.endDelimiter);
    }

    if (!appendChecksum(&frame, err)) {
        return {};
    }

    if (m_framing.type == QStringLiteral("lengthfield")) {
        const int headerSize = m_framing.lengthOffset + m_framing.lengthSize;
        qint64 lengthValue = m_framing.lengthIncludesHeader
            ? static_cast<qint64>(frame.size()) - m_framing.lengthAdjust
            : static_cast<qint64>(frame.size()) - headerSize - m_framing.lengthAdjust;
        if (lengthValue < 0) {
            setError(err, QStringLiteral("computed negative length field"));
            return {};
        }
        const quint64 maxValue = m_framing.lengthSize >= 8
            ? std::numeric_limits<quint64>::max()
            : ((1ULL << (m_framing.lengthSize * 8)) - 1ULL);
        if (static_cast<quint64>(lengthValue) > maxValue) {
            setError(err, QStringLiteral("frame is too large for the length field"));
            return {};
        }
        writeUnsigned(&frame, m_framing.lengthOffset, m_framing.lengthSize,
                      static_cast<quint64>(lengthValue), m_framing.lengthLittleEndian);
    }

    return frame;
}

bool JsonConfigEngine::appendChecksum(QByteArray* frame, QString* err) const
{
    if (m_checksum.type == QStringLiteral("none")) {
        return true;
    }
    const int checksumSize = m_checksum.type == QStringLiteral("crc16") ? 2 : 1;
    int offset = m_checksum.fieldOffset;
    if (offset < 0) {
        offset = frame->size() + offset;
    }
    if (offset < 0) {
        setError(err, QStringLiteral("checksum offset is before the frame"));
        return false;
    }
    if (offset + checksumSize > frame->size()) {
        frame->resize(offset + checksumSize);
    }

    int begin = resolveIndex(m_checksum.rangeBegin, frame->size());
    int end = resolveIndex(m_checksum.rangeEnd, frame->size());
    if (begin < 0 || end > frame->size() || begin >= end) {
        setError(err, QStringLiteral("checksum range is invalid for the encoded frame"));
        return false;
    }

    if (m_checksum.type == QStringLiteral("sum8")) {
        quint8 sum = 0;
        for (int i = begin; i < end; ++i) {
            sum = static_cast<quint8>(sum + static_cast<quint8>(frame->at(i)));
        }
        (*frame)[offset] = static_cast<char>(sum);
    } else {
        const quint16 crc = crc16Modbus(*frame, begin, end);
        writeUnsigned(frame, offset, 2, crc, m_checksum.littleEndian);
    }
    return true;
}

bool JsonConfigEngine::writeField(QByteArray* frame, const FieldRule& rule,
                                  const QVariant& value, QString* err) const
{
    if (rule.offset < 0 || rule.size <= 0) {
        setError(err, QStringLiteral("field '%1' has invalid bounds").arg(rule.name));
        return false;
    }
    if (rule.offset + rule.size > frame->size()) {
        frame->resize(rule.offset + rule.size);
    }

    if (rule.type == QStringLiteral("string")) {
        QByteArray bytes = value.toString().toUtf8();
        bytes.truncate(rule.size);
        bytes.resize(rule.size, '\0');
        for (int i = 0; i < rule.size; ++i) {
            (*frame)[rule.offset + i] = bytes.at(i);
        }
        return true;
    }
    if (rule.type == QStringLiteral("bytes")) {
        QByteArray bytes = value.toByteArray();
        if (bytes.isEmpty() && value.typeId() == QMetaType::QString) {
            bytes = value.toString().toLatin1();
        }
        bytes.truncate(rule.size);
        bytes.resize(rule.size, '\0');
        for (int i = 0; i < rule.size; ++i) {
            (*frame)[rule.offset + i] = bytes.at(i);
        }
        return true;
    }
    if (rule.type == QStringLiteral("bcd")) {
        const QString digits = value.toString();
        QByteArray bytes(rule.size, '\0');
        for (int i = 0; i < rule.size; ++i) {
            const int highIndex = i * 2;
            const int lowIndex = highIndex + 1;
            int high = 0;
            int low = 0;
            if (highIndex < digits.size() && digits.at(highIndex).isDigit()) {
                high = digits.at(highIndex).digitValue();
            }
            if (lowIndex < digits.size() && digits.at(lowIndex).isDigit()) {
                low = digits.at(lowIndex).digitValue();
            }
            bytes[i] = static_cast<char>((high << 4) | low);
        }
        for (int i = 0; i < rule.size; ++i) {
            (*frame)[rule.offset + i] = bytes.at(i);
        }
        return true;
    }
    if (rule.type == QStringLiteral("bool")) {
        (*frame)[rule.offset] = static_cast<char>(value.toBool() ? 1 : 0);
        return true;
    }
    if (rule.type == QStringLiteral("float32")) {
        const float number = static_cast<float>(value.toDouble() / rule.scale);
        quint32 bits = 0;
        std::memcpy(&bits, &number, sizeof(bits));
        writeUnsigned(frame, rule.offset, 4, bits, rule.littleEndian);
        return true;
    }
    if (rule.type == QStringLiteral("float64")) {
        const double number = value.toDouble() / rule.scale;
        quint64 bits = 0;
        std::memcpy(&bits, &number, sizeof(bits));
        writeUnsigned(frame, rule.offset, 8, bits, rule.littleEndian);
        return true;
    }

    const double scaled = value.toDouble() / (rule.scale == 0.0 ? 1.0 : rule.scale);
    if (isSignedType(rule.type)) {
        writeUnsigned(frame, rule.offset, rule.size,
                      static_cast<quint64>(static_cast<qint64>(scaled)),
                      rule.littleEndian);
    } else {
        writeUnsigned(frame, rule.offset, rule.size,
                      static_cast<quint64>(static_cast<qulonglong>(scaled)),
                      rule.littleEndian);
    }
    return true;
}
