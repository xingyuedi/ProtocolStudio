#pragma once

#include "ProtocolMessage.h"

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariantMap>

/**
 * @brief Configuration-driven framing, field extraction and checksum engine.
 *
 * Rules are supplied as a JSON object. Supported framing modes are `delimiter`
 * (optional start/end byte sequences), `fixed` (constant frame length) and
 * `lengthField` (a length field inside the frame). Fields are extracted with
 * offset/size/type/endian rules; checksums can be `none`, `sum8` or `crc16`.
 *
 * See docs/JSON协议规则说明.md for the complete schema and examples.
 *
 * @note Thread safety: a configured engine is immutable while decoding/encoding and is
 *       safe to use from one channel thread. loadFromJson()/loadFromFile() must not run
 *       concurrently with decode()/encode().
 */
class JsonConfigEngine {
public:
    /// One named bit range inside a numeric field. Bit 0 is the field's LSB.
    struct BitFieldRule {
        QString name;
        QString label;
        int bitOffset = 0;
        int bitSize = 1;
    };

    /// One field extraction rule.
    struct FieldRule {
        QString name;
        QString label;          ///< Optional user-facing label; falls back to name.
        int offset = 0;
        int size = 0;
        QString type = QStringLiteral("bytes");
        bool littleEndian = false;
        double scale = 1.0;
        QString encoding = QStringLiteral("utf-8");
        QString unit;
        QList<BitFieldRule> bits; ///< Optional named bit ranges inside a numeric field.
    };

    /// Checksum verification/generation rule.
    struct ChecksumRule {
        QString type = QStringLiteral("none");
        QString algorithm;          ///< Currently only "modbus" for crc16.
        int rangeBegin = 0;         ///< Inclusive index; negative counts from the end.
        int rangeEnd = -2;          ///< Exclusive index; negative counts from the end.
        int fieldOffset = -2;       ///< Start of the checksum bytes; negative from end.
        bool littleEndian = true;   ///< Byte order of the stored checksum value.
        QString fieldName;          ///< Optional parsed field receiving the stored value.
    };

    /// Frame boundary rule.
    struct FramingRule {
        QString type;
        QByteArray startDelimiter;
        QByteArray endDelimiter;
        bool includeDelimiters = true;
        int fixedSize = 0;
        int lengthOffset = 0;
        int lengthSize = 2;
        bool lengthLittleEndian = false;
        bool lengthIncludesHeader = false;
        int lengthAdjust = 0;
        int maxFrame = 1024 * 1024;
    };

    JsonConfigEngine() = default;

    /**
     * @brief Load a rule file.
     * @return true on success; @p err receives a path-qualified reason on failure.
     */
    bool loadFromFile(const QString& path, QString* err);

    /**
     * @brief Parse and validate a rules object.
     * @note On failure the previously loaded rules are preserved? No: the engine is
     *       cleared first so a failed load never leaves a half-configured engine.
     */
    bool loadFromJson(const QJsonObject& rules, QString* err);

    /// Decode every complete frame in @p buffer, removing consumed bytes.
    QList<ProtocolMessage> decode(const QString& channelId, QByteArray& buffer);

    /// Encode a frame. `raw` (QByteArray) or `rawHex` (hex QString) bypasses the rules.
    QByteArray encode(const QString& channelId, const QVariantMap& input, QString* err) const;

    /// Protocol id from the rules object (may be empty for inline rules).
    QString id() const { return m_id; }
    /// Human readable protocol name from the rules object.
    QString name() const { return m_name; }
    /// Rules version; defaults to "1.0".
    QString version() const { return m_version; }
    /// Active framing rule.
    const FramingRule& framing() const { return m_framing; }
    /// Active field extraction rules.
    QList<FieldRule> fields() const { return m_fields; }
    /// Active checksum rule.
    const ChecksumRule& checksum() const { return m_checksum; }
    /// The original rules object.
    QJsonObject rules() const { return m_rules; }
    /// True after a successful loadFromJson()/loadFromFile().
    bool isValid() const { return m_valid; }

    /// Parse "AA 55 0D 0A", "0xAA,0x55" or "aa550d0a" into bytes.
    static QByteArray parseHex(const QString& text, bool* ok = nullptr);

private:
    QList<ProtocolMessage> decodeDelimiter(const QString& channelId, QByteArray& buffer);
    QList<ProtocolMessage> decodeFixed(const QString& channelId, QByteArray& buffer);
    QList<ProtocolMessage> decodeLengthField(const QString& channelId, QByteArray& buffer);

    ProtocolMessage makeMessage(const QString& channelId, const QByteArray& frame) const;
    void extractFields(const QByteArray& frame, ProtocolMessage* message) const;
    bool verifyChecksum(const QByteArray& frame, ProtocolMessage* message) const;
    bool appendChecksum(QByteArray* frame, QString* err) const;
    QByteArray buildFrame(const QVariantMap& input, QString* err) const;
    bool writeFields(QByteArray* target, const QVariantMap& input, QString* err) const;
    bool writeField(QByteArray* frame, const FieldRule& rule, const QVariant& value,
                    QString* err) const;

    QJsonObject m_rules;
    QString m_id;
    QString m_name;
    QString m_version;
    FramingRule m_framing;
    QList<FieldRule> m_fields;
    ChecksumRule m_checksum;
    bool m_valid = false;
};
