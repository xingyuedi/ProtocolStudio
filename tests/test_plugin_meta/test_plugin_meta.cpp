#include "core/PluginMeta.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestPluginMeta : public QObject {
    Q_OBJECT

private slots:
    void parsesValidFile();
    void rejectsMissingField();
    void rejectsUnknownType();
    void rejectsMalformedJson();
    void acceptsOptionalDefaults();
};

namespace {

QString writeFile(const QTemporaryDir& dir, const QString& name, const QByteArray& data)
{
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(data);
    return path;
}

} // namespace

void TestPluginMeta::parsesValidFile()
{
    QTemporaryDir dir;
    const QString path = writeFile(dir, QStringLiteral("transport_echo.json"), R"({
        "id": "transport_echo",
        "type": "transport",
        "name": "Echo Transport",
        "version": "1.2.3",
        "dependencies": ["core"],
        "capabilities": ["loopback"]
    })");
    QVERIFY(!path.isEmpty());

    QString err;
    const PluginMeta meta = parseMetaFile(path, &err);
    QVERIFY2(meta.valid, qPrintable(err));
    QCOMPARE(meta.id, QStringLiteral("transport_echo"));
    QCOMPARE(meta.type, QStringLiteral("transport"));
    QVERIFY(meta.isTransport());
    QVERIFY(!meta.isProtocol());
    QCOMPARE(meta.name, QStringLiteral("Echo Transport"));
    QCOMPARE(meta.version, QStringLiteral("1.2.3"));
    QCOMPARE(meta.dependencies, QStringList{QStringLiteral("core")});
    QCOMPARE(meta.capabilities, QStringList{QStringLiteral("loopback")});
    QCOMPARE(meta.filePath, QFileInfo(path).absoluteFilePath());
}

void TestPluginMeta::rejectsMissingField()
{
    QTemporaryDir dir;
    const QString path = writeFile(dir, QStringLiteral("bad.json"), R"({
        "id": "bad",
        "type": "transport"
    })");
    QVERIFY(!path.isEmpty());

    QString err;
    const PluginMeta meta = parseMetaFile(path, &err);
    QVERIFY(!meta.valid);
    QVERIFY(err.contains(QStringLiteral("name")));
}

void TestPluginMeta::rejectsUnknownType()
{
    QTemporaryDir dir;
    const QString path = writeFile(dir, QStringLiteral("bad.json"), R"({
        "id": "bad",
        "type": "widget",
        "name": "Bad",
        "version": "1.0"
    })");
    QVERIFY(!path.isEmpty());

    QString err;
    const PluginMeta meta = parseMetaFile(path, &err);
    QVERIFY(!meta.valid);
    QVERIFY(err.contains(QStringLiteral("type")));
}

void TestPluginMeta::rejectsMalformedJson()
{
    QTemporaryDir dir;
    const QString path = writeFile(dir, QStringLiteral("bad.json"), QByteArray("{ not json"));
    QVERIFY(!path.isEmpty());

    QString err;
    const PluginMeta meta = parseMetaFile(path, &err);
    QVERIFY(!meta.valid);
    QVERIFY(!err.isEmpty());
}

void TestPluginMeta::acceptsOptionalDefaults()
{
    QTemporaryDir dir;
    const QString path = writeFile(dir, QStringLiteral("defaults.json"), R"({
        "id": "transport_tcp",
        "type": "transport",
        "name": "TCP",
        "version": "1.0.0",
        "defaultConfig": { "host": "127.0.0.1", "port": 9000 }
    })");
    QVERIFY(!path.isEmpty());

    QString err;
    const PluginMeta meta = parseMetaFile(path, &err);
    QVERIFY2(meta.valid, qPrintable(err));
    QCOMPARE(meta.defaultConfig.value(QStringLiteral("host")).toString(),
             QStringLiteral("127.0.0.1"));
    QCOMPARE(meta.defaultConfig.value(QStringLiteral("port")).toInt(), 9000);
    QVERIFY(meta.dependencies.isEmpty());
}

QTEST_GUILESS_MAIN(TestPluginMeta)
#include "test_plugin_meta.moc"
