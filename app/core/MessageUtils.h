#pragma once

#include "ProtocolMessage.h"

#include <QByteArray>
#include <QString>

/// Small shared formatting helpers used by the log view, detail view and exports.
namespace MessageUtils {

/**
 * @brief Format bytes as uppercase hexadecimal.
 * @param spaced Insert a space between bytes.
 * @param maxBytes When non-negative, stop after this many bytes and append "...".
 * @note Thread-safe: pure function.
 */
QString bytesToHex(const QByteArray& data, bool spaced = true, int maxBytes = -1);

/// Format a timestamp for the log table ("yyyy-MM-dd HH:mm:ss.zzz").
QString formatTimestamp(const QDateTime& timestamp);

/// Chinese display label for a direction ("接收" / "发送").
QString directionDisplayName(Direction direction);

/// One-line human readable summary of a message.
QString summary(const ProtocolMessage& message);

} // namespace MessageUtils
