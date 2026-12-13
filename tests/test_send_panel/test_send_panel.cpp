#include "core/ChannelService.h"
#include "core/MessageBus.h"
#include "core/PluginManager.h"
#include "ui/SendPanel.h"

#include <QSignalSpy>
#include <QtTest>

class TestSendPanel : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void sendOnceUsesCurrentEditor();
    void periodicSendStopsAndRestarts();
    void keepsValuesPerChannel();

private:
    PluginManager m_plugins;
};

void TestSendPanel::initTestCase()
{
    QStringList errors;
    QVERIFY2(m_plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));
}

void TestSendPanel::sendOnceUsesCurrentEditor()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);
    ChannelConfig config;
    config.channelId = QStringLiteral("panel_echo");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("protocol_echo");
    QString err;
    QVERIFY2(service.addChannel(config, &err), qPrintable(err));
    QVERIFY2(service.openChannel(config.channelId, &err), qPrintable(err));

    QList<ProtocolMessage> messages;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        messages.append(message);
    });

    SendPanel panel(&m_plugins, &service);
    panel.selectChannel(config);
    panel.setPayload({{QStringLiteral("text"), QStringLiteral("persistent")}});
    panel.sendOnce();

    QTRY_COMPARE_WITH_TIMEOUT(messages.size(), 2, 3000);
    QCOMPARE(messages.at(0).raw, QByteArray("persistent\n"));
    QCOMPARE(messages.at(1).raw, QByteArray("persistent\n"));
}

void TestSendPanel::periodicSendStopsAndRestarts()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);
    ChannelConfig config;
    config.channelId = QStringLiteral("panel_periodic");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("protocol_echo");
    QString err;
    QVERIFY2(service.addChannel(config, &err), qPrintable(err));
    QVERIFY2(service.openChannel(config.channelId, &err), qPrintable(err));

    QList<ProtocolMessage> messages;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        messages.append(message);
    });

    SendPanel panel(&m_plugins, &service);
    panel.selectChannel(config);
    panel.setPayload({{QStringLiteral("text"), QStringLiteral("tick")}});
    panel.setInterval(20);
    panel.startAutoSend();
    QVERIFY(panel.isAutoSending());
    QTRY_VERIFY_WITH_TIMEOUT(messages.size() >= 4, 2000);
    panel.stopAutoSend();
    QVERIFY(!panel.isAutoSending());

    QTest::qWait(60); // drain already queued inbound messages
    const int afterStop = messages.size();
    QTest::qWait(80);
    QCOMPARE(messages.size(), afterStop);
}

void TestSendPanel::keepsValuesPerChannel()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);

    ChannelConfig first;
    first.channelId = QStringLiteral("panel_a");
    first.transportPluginId = QStringLiteral("transport_echo");
    first.protocolPluginId = QStringLiteral("protocol_echo");
    ChannelConfig second = first;
    second.channelId = QStringLiteral("panel_b");
    QString err;
    QVERIFY2(service.addChannel(first, &err), qPrintable(err));
    QVERIFY2(service.addChannel(second, &err), qPrintable(err));

    SendPanel panel(&m_plugins, &service);
    panel.selectChannel(first);
    panel.setPayload({{QStringLiteral("text"), QStringLiteral("first")}});
    panel.setInterval(500);

    panel.selectChannel(second);
    panel.setPayload({{QStringLiteral("text"), QStringLiteral("second")}});
    panel.setInterval(200);

    panel.selectChannel(first);
    QCOMPARE(panel.payload().value(QStringLiteral("text")).toString(), QStringLiteral("first"));
    QCOMPARE(panel.interval(), 500);
    panel.selectChannel(second);
    QCOMPARE(panel.payload().value(QStringLiteral("text")).toString(), QStringLiteral("second"));
    QCOMPARE(panel.interval(), 200);
}

QTEST_MAIN(TestSendPanel)
#include "test_send_panel.moc"
