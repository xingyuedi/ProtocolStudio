#include "core/ChannelService.h"
#include "core/MessageBus.h"
#include "core/PluginManager.h"
#include "interfaces/IProtocolPlugin.h"
#include "ui/AppTheme.h"
#include "ui/SendDialog.h"

#include <QSignalSpy>
#include <QLocale>
#include <QTranslator>
#include <QtTest>

class TestSendDialog : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void buildsJsonSensorFields();
    void validatesNumericFields();
    void buildsEchoTextField();
    void sendsGeneratedJsonPayload();
    void fallbackKeyValueMode();
    void captureDialogForDocs();

private:
    PluginManager m_plugins;
};

void TestSendDialog::initTestCase()
{
    QStringList errors;
    QVERIFY2(m_plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));
}

void TestSendDialog::buildsJsonSensorFields()
{
    IProtocolPlugin* protocol = m_plugins.protocol(QStringLiteral("json_sensor"));
    QVERIFY(protocol);

    SendDialog dialog(protocol, QStringLiteral("传感器"));
    const QStringList expectedFields{QStringLiteral("deviceId"), QStringLiteral("temperature"),
                                     QStringLiteral("status"), QStringLiteral("enabled"),
                                     QStringLiteral("mode"), QStringLiteral("alarm")};
    QCOMPARE(dialog.fieldNames(), expectedFields);

    dialog.setPayload({{QStringLiteral("deviceId"), 1},
                       {QStringLiteral("temperature"), 25.0},
                       {QStringLiteral("status"), 1},
                       {QStringLiteral("enabled"), true},
                       {QStringLiteral("mode"), 3},
                       {QStringLiteral("alarm"), true}});
    QString err;
    QVERIFY2(dialog.validate(&err), qPrintable(err));
    const QVariantMap payload = dialog.payload();
    QCOMPARE(payload.value(QStringLiteral("deviceId")).toInt(), 1);
    QCOMPARE(payload.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(payload.value(QStringLiteral("status")).toInt(), 1);
    QCOMPARE(payload.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(payload.value(QStringLiteral("mode")).toInt(), 3);
    QCOMPARE(payload.value(QStringLiteral("alarm")).toBool(), true);
}

void TestSendDialog::validatesNumericFields()
{
    IProtocolPlugin* protocol = m_plugins.protocol(QStringLiteral("json_sensor"));
    QVERIFY(protocol);
    SendDialog dialog(protocol, QStringLiteral("传感器"));
    dialog.setPayload({{QStringLiteral("temperature"), QStringLiteral("not-a-number")}});
    QString err;
    QVERIFY(!dialog.validate(&err));
    QVERIFY(!err.isEmpty());

    dialog.setPayload({{QStringLiteral("temperature"), 25.0},
                       {QStringLiteral("mode"), 99}});
    QVERIFY(!dialog.validate(&err));
    QVERIFY(err.contains(QStringLiteral("3 位")));
}

void TestSendDialog::buildsEchoTextField()
{
    IProtocolPlugin* protocol = m_plugins.protocol(QStringLiteral("protocol_echo"));
    QVERIFY(protocol);
    SendDialog dialog(protocol, QStringLiteral("回显"));
    QCOMPARE(dialog.fieldNames(), QStringList{QStringLiteral("text")});
    dialog.setPayload({{QStringLiteral("text"), QStringLiteral("你好")}});
    QString err;
    QVERIFY(dialog.validate(&err));
    QCOMPARE(dialog.payload().value(QStringLiteral("text")).toString(), QStringLiteral("你好"));
}

void TestSendDialog::sendsGeneratedJsonPayload()
{
    IProtocolPlugin* protocol = m_plugins.protocol(QStringLiteral("json_sensor"));
    QVERIFY(protocol);

    MessageBus bus;
    ChannelService service(&m_plugins, &bus);
    ChannelConfig config;
    config.channelId = QStringLiteral("auto_send");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("json_sensor");
    QString err;
    QVERIFY2(service.addChannel(config, &err), qPrintable(err));
    QVERIFY2(service.openChannel(config.channelId, &err), qPrintable(err));

    QList<ProtocolMessage> published;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        published.append(message);
    });

    SendDialog dialog(protocol, QStringLiteral("传感器"));
    dialog.setPayload({{QStringLiteral("deviceId"), 1},
                       {QStringLiteral("temperature"), 25.0},
                       {QStringLiteral("status"), 1},
                       {QStringLiteral("enabled"), true},
                       {QStringLiteral("mode"), 3},
                       {QStringLiteral("alarm"), true}});
    QVERIFY2(dialog.validate(&err), qPrintable(err));
    QVERIFY2(service.send(config.channelId, dialog.payload(), &err), qPrintable(err));

    QTRY_COMPARE_WITH_TIMEOUT(published.size(), 2, 3000);
    QCOMPARE(published.at(0).raw, QByteArray::fromHex("000100FA01001713"));
    QCOMPARE(published.at(1).direction, Direction::Inbound);
    QCOMPARE(published.at(1).parsed.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(published.at(1).parsed.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(published.at(1).parsed.value(QStringLiteral("mode")).toInt(), 3);
    QCOMPARE(published.at(1).parsed.value(QStringLiteral("alarm")).toBool(), true);
}

void TestSendDialog::fallbackKeyValueMode()
{
    // No built-in plugin lacks field metadata today, but an empty JSON protocol has
    // no fields and should still produce a clean empty payload.
    IProtocolPlugin* protocol = m_plugins.protocol(QStringLiteral("json_sensor"));
    QVERIFY(protocol);
    SendDialog dialog(protocol, QStringLiteral("空"));
    dialog.setPayload({});
    QVERIFY(dialog.validate(nullptr));
    QVERIFY(!dialog.payload().isEmpty());
}

void TestSendDialog::captureDialogForDocs()
{
    if (!qEnvironmentVariableIsSet("PS_CAPTURE_SEND_DIALOG")) {
        QSKIP("Set PS_CAPTURE_SEND_DIALOG=1 to regenerate the documentation screenshot");
    }
    IProtocolPlugin* protocol = m_plugins.protocol(QStringLiteral("json_sensor"));
    QVERIFY(protocol);
    AppTheme::apply(*qApp);
    QTranslator translator;
    if (translator.load(QLocale(QLocale::Chinese, QLocale::China), QStringLiteral("qt"),
                        QStringLiteral("_"),
                        QCoreApplication::applicationDirPath()
                            + QStringLiteral("/translations"))) {
        qApp->installTranslator(&translator);
    }
    SendDialog dialog(protocol, QStringLiteral("传感器（JSON）"));
    dialog.setPayload({{QStringLiteral("deviceId"), 1},
                       {QStringLiteral("temperature"), 25.0},
                       {QStringLiteral("status"), 1},
                       {QStringLiteral("mode"), 3}});
    dialog.show();
    QTest::qWait(300);
    QVERIFY(dialog.grab().save(QStringLiteral(PS_SOURCE_DIR "/docs/images/发送字段.png")));
}

QTEST_MAIN(TestSendDialog)
#include "test_send_dialog.moc"
