#include "core/PluginManager.h"
#include "ui/ConfigPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QtTest>

class TestConfigPanel : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void roundTripsChannelConfig();
    void validatesRequiredFields();
    void fallsBackToGeneratedForm();
    void preservesBoolDefaults();
    void appliesPluginDefaultsForEmptyMaps();

private:
    PluginManager m_plugins;
};

void TestConfigPanel::initTestCase()
{
    QStringList errors;
    QVERIFY2(m_plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));
}

void TestConfigPanel::roundTripsChannelConfig()
{
    ConfigPanel panel(&m_plugins);
    panel.refreshPlugins();

    ChannelConfig input;
    input.channelId = QStringLiteral("panel_channel");
    input.name = QStringLiteral("Panel Channel");
    input.transportPluginId = QStringLiteral("transport_echo");
    input.protocolPluginId = QStringLiteral("protocol_echo");
    input.transportConfig = {{QStringLiteral("failOpen"), false}};
    input.protocolConfig = {{QStringLiteral("mode"), QStringLiteral("fast")}};
    input.enabled = true;
    input.autoOpen = false;

    panel.setConfig(input);
    const ChannelConfig output = panel.config();
    QCOMPARE(output.channelId, input.channelId);
    QCOMPARE(output.name, input.name);
    QCOMPARE(output.transportPluginId, input.transportPluginId);
    QCOMPARE(output.protocolPluginId, input.protocolPluginId);
    QCOMPARE(output.transportConfig.value(QStringLiteral("failOpen")).toBool(), false);
    QCOMPARE(output.protocolConfig.value(QStringLiteral("mode")).toString(),
             QStringLiteral("fast"));
    QCOMPARE(output.autoOpen, false);
}

void TestConfigPanel::validatesRequiredFields()
{
    ConfigPanel panel(&m_plugins);
    panel.refreshPlugins();
    QString err;
    QVERIFY(!panel.validate(&err));
    QVERIFY(err.contains(QStringLiteral("通道 ID")));

    ChannelConfig input;
    input.channelId = QStringLiteral("valid");
    input.transportPluginId = QStringLiteral("transport_echo");
    input.protocolPluginId = QStringLiteral("protocol_echo");
    panel.setConfig(input);
    QVERIFY2(panel.validate(&err), qPrintable(err));
}

void TestConfigPanel::fallsBackToGeneratedForm()
{
    ConfigPanel panel(&m_plugins);
    panel.refreshPlugins();
    ChannelConfig input;
    input.channelId = QStringLiteral("json");
    input.transportPluginId = QStringLiteral("transport_echo");
    input.protocolPluginId = QStringLiteral("json_sensor");
    input.protocolConfig = {{QStringLiteral("strict"), true}};
    panel.setConfig(input);
    const ChannelConfig output = panel.config();
    QCOMPARE(output.protocolPluginId, QStringLiteral("json_sensor"));
    QCOMPARE(output.protocolConfig.value(QStringLiteral("strict")).toBool(), true);
}

void TestConfigPanel::preservesBoolDefaults()
{
    ConfigPanel panel(&m_plugins);
    panel.refreshPlugins();
    ChannelConfig input;
    input.channelId = QStringLiteral("bool");
    input.transportPluginId = QStringLiteral("transport_echo");
    input.protocolPluginId = QStringLiteral("protocol_echo");
    input.transportConfig = {{QStringLiteral("flag"), true},
                             {QStringLiteral("disabled"), false},
                             {QStringLiteral("count"), 42}};
    panel.setConfig(input);
    const QVariantMap values = panel.config().transportConfig;
    QCOMPARE(values.value(QStringLiteral("flag")).toBool(), true);
    QCOMPARE(values.value(QStringLiteral("disabled")).toBool(), false);
    QCOMPARE(values.value(QStringLiteral("count")).toInt(), 42);
}

void TestConfigPanel::appliesPluginDefaultsForEmptyMaps()
{
    ConfigPanel panel(&m_plugins);
    panel.refreshPlugins();
    ChannelConfig input;
    input.channelId = QStringLiteral("tcp_defaults");
    input.transportPluginId = QStringLiteral("transport_tcp");
    input.protocolPluginId = QStringLiteral("protocol_echo");
    panel.setConfig(input);

    const QVariantMap transport = panel.config().transportConfig;
    QCOMPARE(transport.value(QStringLiteral("host")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(transport.value(QStringLiteral("port")).toInt(), 9000);
}

QTEST_MAIN(TestConfigPanel)
#include "test_config_panel.moc"
