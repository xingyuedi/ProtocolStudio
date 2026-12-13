#include "core/ConfigManager.h"
#include "core/PluginManager.h"
#include "core/SessionManager.h"
#include "core/ChannelService.h"
#include "core/MessageBus.h"

#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

class TestConfigSession : public QObject {
    Q_OBJECT

private slots:
    void configRoundTrip();
    void configMissingFileUsesDefaults();
    void sessionJsonRoundTrip();
    void sessionFileRoundTrip();
    void sessionRejectsMissingFields();
    void applyRebuildsChannels();
};

void TestConfigSession::configRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("config/app.json"));

    ConfigManager manager;
    QString err;
    QVERIFY2(manager.load(path, &err), qPrintable(err));
    QVERIFY(QFile::exists(path) == false);
    manager.setPluginEnabled(QStringLiteral("transport_tcp"), false);
    manager.setPluginEnabled(QStringLiteral("transport_echo"), true);
    manager.setSessionPath(QStringLiteral("config/sessions/demo.json"));
    QVERIFY2(manager.save(&err), qPrintable(err));
    QVERIFY(QFile::exists(path));

    ConfigManager restored;
    QVERIFY2(restored.load(path, &err), qPrintable(err));
    QVERIFY(!restored.isPluginEnabled(QStringLiteral("transport_tcp")));
    QVERIFY(restored.isPluginEnabled(QStringLiteral("transport_echo")));
    QVERIFY(restored.isPluginEnabled(QStringLiteral("unlisted_plugin")));
    QCOMPARE(restored.sessionPath(), QStringLiteral("config/sessions/demo.json"));
    QCOMPARE(restored.knownPlugins().size(), 2);
}

void TestConfigSession::configMissingFileUsesDefaults()
{
    QTemporaryDir dir;
    ConfigManager manager;
    QString err;
    QVERIFY(manager.load(dir.filePath(QStringLiteral("missing.json")), &err));
    QVERIFY(err.isEmpty());
    QVERIFY(manager.isPluginEnabled(QStringLiteral("anything")));
    QCOMPARE(manager.value(QStringLiteral("version")).toInt(), 1);
    QVERIFY(manager.sessionPath().endsWith(QStringLiteral("default.json")));
}

void TestConfigSession::sessionJsonRoundTrip()
{
    Session session;
    session.name = QStringLiteral("demo");

    ChannelConfig first;
    first.channelId = QStringLiteral("ch1");
    first.name = QStringLiteral("Channel 1");
    first.transportPluginId = QStringLiteral("transport_tcp");
    first.protocolPluginId = QStringLiteral("json_sensor");
    first.transportConfig = {{QStringLiteral("host"), QStringLiteral("localhost")},
                             {QStringLiteral("port"), 1234},
                             {QStringLiteral("tls"), false}};
    first.protocolConfig = {{QStringLiteral("scale"), 0.5}};
    first.enabled = true;
    first.autoOpen = false;
    session.channels.append(first);

    const QJsonObject object = SessionManager::toJson(session);
    Session parsed;
    QString err;
    QVERIFY2(SessionManager::fromJson(object, &parsed, &err), qPrintable(err));
    QCOMPARE(parsed.name, QStringLiteral("demo"));
    QCOMPARE(parsed.channels.size(), 1);
    QCOMPARE(parsed.channels.first(), first);
    QCOMPARE(parsed.channels.first().transportConfig.value(QStringLiteral("port")).toInt(), 1234);
}

void TestConfigSession::sessionFileRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("sessions/default.json"));

    Session session;
    session.channels.append(ChannelConfig{
        QStringLiteral("echo"), QStringLiteral("Echo"),
        QStringLiteral("transport_echo"), QStringLiteral("protocol_echo"),
        QVariantMap{}, QVariantMap{}, true, false});
    QString err;
    QVERIFY2(SessionManager::saveFile(path, session, &err), qPrintable(err));
    QVERIFY(QFile::exists(path));

    Session loaded;
    QVERIFY2(SessionManager::loadFile(path, &loaded, &err), qPrintable(err));
    QCOMPARE(loaded.channels.size(), 1);
    QCOMPARE(loaded.channels.first(), session.channels.first());
}

void TestConfigSession::sessionRejectsMissingFields()
{
    QJsonObject object;
    object.insert(QStringLiteral("channels"), QJsonArray{QJsonObject{
        {QStringLiteral("channelId"), QStringLiteral("x")}}});
    Session session;
    QString err;
    QVERIFY(!SessionManager::fromJson(object, &session, &err));
    QVERIFY(err.contains(QStringLiteral("transportPluginId")));
}

void TestConfigSession::applyRebuildsChannels()
{
    PluginManager plugins;
    QStringList loadErrors;
    QVERIFY(plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &loadErrors));

    MessageBus bus;
    ChannelService channels(&plugins, &bus);
    SessionManager sessions(&channels);

    Session session;
    ChannelConfig config;
    config.channelId = QStringLiteral("restored");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("protocol_echo");
    config.autoOpen = false;
    session.channels.append(config);

    QStringList errors;
    QVERIFY2(sessions.apply(session.channels, &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));
    QCOMPARE(channels.channelCount(), 1);
    QVERIFY(!channels.isChannelOpen(QStringLiteral("restored")));

    QVERIFY(sessions.apply({}, &errors));
    QCOMPARE(channels.channelCount(), 0);
}

QTEST_GUILESS_MAIN(TestConfigSession)
#include "test_config_session.moc"
