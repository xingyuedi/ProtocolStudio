#include "PluginMeta.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>

namespace {

void setError(QString* err, const QString& text)
{
    if (err) {
        *err = text;
    }
}

bool readStringArray(const QJsonObject& object, const QString& key, QStringList* out,
                     QString* err, const QString& path)
{
    if (!object.contains(key)) {
        return true;
    }
    const QJsonValue value = object.value(key);
    if (!value.isArray()) {
        setError(err, QStringLiteral("%1: field '%2' must be an array").arg(path, key));
        return false;
    }
    for (const QJsonValue& entry : value.toArray()) {
        if (!entry.isString()) {
            setError(err, QStringLiteral("%1: field '%2' must contain only strings")
                              .arg(path, key));
            return false;
        }
        out->append(entry.toString());
    }
    return true;
}

} // namespace

PluginMeta parseMetaFile(const QString& path, QString* err)
{
    if (err) {
        err->clear();
    }

    PluginMeta meta;
    meta.filePath = QFileInfo(path).absoluteFilePath();

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(err, QStringLiteral("cannot open metadata file '%1': %2")
                          .arg(path, file.errorString()));
        return meta;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(err, QStringLiteral("%1: invalid JSON at offset %2: %3")
                          .arg(path)
                          .arg(parseError.offset)
                          .arg(parseError.errorString()));
        return meta;
    }
    if (!document.isObject()) {
        setError(err, QStringLiteral("%1: metadata root must be a JSON object").arg(path));
        return meta;
    }

    const QJsonObject object = document.object();
    auto requiredString = [&](const QString& key, QString* target) -> bool {
        const QJsonValue value = object.value(key);
        if (!value.isString() || value.toString().trimmed().isEmpty()) {
            setError(err, QStringLiteral("%1: missing required string field '%2'")
                              .arg(path, key));
            return false;
        }
        *target = value.toString().trimmed();
        return true;
    };

    if (!requiredString(QStringLiteral("id"), &meta.id)
        || !requiredString(QStringLiteral("type"), &meta.type)
        || !requiredString(QStringLiteral("name"), &meta.name)
        || !requiredString(QStringLiteral("version"), &meta.version)) {
        return meta;
    }

    if (meta.type != QStringLiteral("transport") && meta.type != QStringLiteral("protocol")) {
        setError(err, QStringLiteral("%1: field 'type' must be 'transport' or 'protocol'")
                          .arg(path));
        return meta;
    }

    static const QRegularExpression idPattern(QStringLiteral("^[A-Za-z0-9_.-]+$"));
    if (!idPattern.match(meta.id).hasMatch()) {
        setError(err, QStringLiteral("%1: field 'id' contains unsupported characters").arg(path));
        return meta;
    }

    if (!readStringArray(object, QStringLiteral("dependencies"), &meta.dependencies, err, path)
        || !readStringArray(object, QStringLiteral("capabilities"), &meta.capabilities, err, path)) {
        return meta;
    }

    if (object.contains(QStringLiteral("defaultConfig"))) {
        const QJsonValue defaults = object.value(QStringLiteral("defaultConfig"));
        if (!defaults.isObject()) {
            setError(err, QStringLiteral("%1: field 'defaultConfig' must be an object").arg(path));
            return meta;
        }
        meta.defaultConfig = defaults.toObject().toVariantMap();
    }

    meta.valid = true;
    return meta;
}
