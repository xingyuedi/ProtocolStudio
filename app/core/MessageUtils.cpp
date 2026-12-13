#include "MessageUtils.h"

#include <QStringList>
#include <QVariant>

namespace MessageUtils {

QString bytesToHex(const QByteArray& data, bool spaced, int maxBytes)
{
    if (data.isEmpty()) {
        return {};
    }
    const int limit = maxBytes < 0 ? data.size() : qMin(maxBytes, data.size());
    QString text;
    text.reserve(limit * (spaced ? 3 : 2));
    for (int i = 0; i < limit; ++i) {
        if (spaced && i > 0) {
            text.append(QLatin1Char(' '));
        }
        text.append(QStringLiteral("%1").arg(static_cast<quint8>(data.at(i)), 2, 16,
                                             QLatin1Char('0')).toUpper());
    }
    if (limit < data.size()) {
        text.append(QStringLiteral(" ..."));
    }
    return text;
}

QString formatTimestamp(const QDateTime& timestamp)
{
    if (!timestamp.isValid()) {
        return QStringLiteral("-");
    }
    return timestamp.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
}

QString directionDisplayName(Direction direction)
{
    return direction == Direction::Outbound ? QStringLiteral("发送") : QStringLiteral("接收");
}

QString summary(const ProtocolMessage& message)
{
    if (!message.valid) {
        return QStringLiteral("错误：%1")
            .arg(message.error.isEmpty() ? QStringLiteral("无效消息") : message.error);
    }

    if (message.parsed.contains(QStringLiteral("text"))) {
        QString text = message.parsed.value(QStringLiteral("text")).toString();
        text.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
        text.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
        return text;
    }

    if (!message.parsed.isEmpty()) {
        QStringList parts;
        QStringList keys = message.parsed.keys();
        keys.sort();
        for (const QString& key : keys) {
            if (parts.size() >= 4) {
                parts.append(QStringLiteral("..."));
                break;
            }
            const QVariant value = message.parsed.value(key);
            QString rendered;
            if (value.typeId() == QMetaType::QByteArray) {
                rendered = QStringLiteral("0x") + bytesToHex(value.toByteArray(), false, 12);
            } else if (value.canConvert<QString>()) {
                rendered = value.toString();
                rendered.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
            }
            parts.append(QStringLiteral("%1=%2").arg(key, rendered));
        }
        return parts.join(QStringLiteral(", "));
    }

    return QStringLiteral("%1 字节").arg(message.raw.size());
}

} // namespace MessageUtils
