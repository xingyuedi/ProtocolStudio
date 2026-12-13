#include "core/PluginManager.h"

#include "core/JsonProtocolAdapter.h"
#include "interfaces/IProtocolPlugin.h"
#include "interfaces/ITransportPlugin.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestPluginManager : public QObject {
    Q_OBJECT

private slots:
    void loadsBuiltPlugins();
    void findsJsonProtocol();
    void badPluginsDoNotAbortLoading();
    void missingDirectoryReturnsFalse();
    void unloadAllIsIdempotent();
};

void TestPluginManager::loadsBuiltPlugins()
{
    PluginManager manager;
    QStringList errors;
    QVERIFY2(manager.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));

    QVERIFY(manager.transport(QStringLiteral("transport_echo")) != nullptr);
    QVERIFY(manager.transport(QStringLiteral("transport_tcp")) != nullptr);
    QVERIFY(manager.transport(QStringLiteral("transport_serial")) != nullptr);
    QVERIFY(manager.protocol(QStringLiteral("protocol_echo")) != nullptr);

    ITransportPlugin* echo = manager.transport(QStringLiteral("transport_echo"));
    QVERIFY(echo);
    QCOMPARE(echo->displayName(), QStringLiteral("回环传输"));
    QVERIFY(echo->version().startsWith(QStringLiteral("1.")));
    QVERIFY(echo->asQObject() != nullptr);

    const PluginMeta meta = manager.meta(QStringLiteral("transport_echo"));
    QVERIFY(meta.valid);
    QCOMPARE(meta.type, QStringLiteral("transport"));
}

void TestPluginManager::findsJsonProtocol()
{
    PluginManager manager;
    QStringList errors;
    QVERIFY(manager.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors));

    IProtocolPlugin* json = manager.protocol(QStringLiteral("json_sensor"));
    QVERIFY2(json, qPrintable(errors.join(QLatin1Char('\n'))));
    QCOMPARE(json->displayName(), QStringLiteral("传感器定长帧"));
    auto* adapter = dynamic_cast<JsonProtocolAdapter*>(json);
    QVERIFY(adapter != nullptr);
    QVERIFY(adapter->engine().isValid());
    QCOMPARE(adapter->engine().framing().type, QStringLiteral("fixed"));

    QVERIFY(manager.protocol(QStringLiteral("json_delimiter_demo")) != nullptr);
    QVERIFY(manager.protocol(QStringLiteral("json_length_demo")) != nullptr);

    const PluginMeta meta = manager.meta(QStringLiteral("json_sensor"));
    QVERIFY(meta.valid);
    QCOMPARE(meta.type, QStringLiteral("protocol"));
}

void TestPluginManager::badPluginsDoNotAbortLoading()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // A binary without metadata.
    QFile orphan(dir.filePath(QStringLiteral("orphan.dll")));
    QVERIFY(orphan.open(QIODevice::WriteOnly));
    orphan.write("not a plugin");
    orphan.close();

    // A binary with valid metadata but garbage contents.
    QFile broken(dir.filePath(QStringLiteral("broken.dll")));
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("definitely not a shared library");
    broken.close();
    QFile brokenMeta(dir.filePath(QStringLiteral("broken.json")));
    QVERIFY(brokenMeta.open(QIODevice::WriteOnly));
    brokenMeta.write(R"({"id":"broken","type":"transport","name":"Broken","version":"1.0"})");
    brokenMeta.close();

    PluginManager manager;
    QStringList errors;
    QVERIFY(manager.loadAll(dir.path(), &errors));
    QVERIFY(errors.size() >= 2);
    QVERIFY(manager.transports().isEmpty());
    QVERIFY(manager.protocols().isEmpty());
}

void TestPluginManager::missingDirectoryReturnsFalse()
{
    PluginManager manager;
    QStringList errors;
    QVERIFY(!manager.loadAll(QStringLiteral("Z:/definitely/missing/protocolstudio-plugins"),
                             &errors));
    QVERIFY(!errors.isEmpty());
}

void TestPluginManager::unloadAllIsIdempotent()
{
    PluginManager manager;
    QStringList errors;
    QVERIFY(manager.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors));
    QVERIFY(!manager.transports().isEmpty());
    manager.unloadAll();
    QVERIFY(manager.transports().isEmpty());
    QVERIFY(manager.protocols().isEmpty());
    manager.unloadAll();
    QVERIFY(manager.transport(QStringLiteral("transport_echo")) == nullptr);

    // A second load must not reuse a dangling root component or stale loader.
    QVERIFY(manager.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors));
    QVERIFY(manager.transport(QStringLiteral("transport_echo")) != nullptr);
    QVERIFY(manager.protocol(QStringLiteral("json_sensor")) != nullptr);
}

QTEST_GUILESS_MAIN(TestPluginManager)
#include "test_plugin_manager.moc"
