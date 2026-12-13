#include "core/ChannelService.h"
#include "core/MessageBus.h"
#include "core/PluginManager.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QtTest>

class TestChannelService : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void roundTripEchoChannel();
    void delimiterJsonLoopback();
    void rejectsInvalidConfiguration();
    void sendOnClosedChannelPublishesInvalidMessage();
    void isolatesMultipleChannels();

private:
    PluginManager m_plugins;
};

void TestChannelService::initTestCase()
{
    QStringList errors;
    QVERIFY2(m_plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));
    QVERIFY(m_plugins.transport(QStringLiteral("transport_echo")));
    QVERIFY(m_plugins.protocol(QStringLiteral("protocol_echo")));
}

void TestChannelService::roundTripEchoChannel()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);

    ChannelConfig config;
    config.channelId = QStringLiteral("echo1");
    config.name = QStringLiteral("Echo One");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("protocol_echo");

    QString err;
    QVERIFY2(service.addChannel(config, &err), qPrintable(err));
    QCOMPARE(service.channelCount(), 1);
    QVERIFY2(service.openChannel(config.channelId, &err), qPrintable(err));
    QVERIFY(service.isChannelOpen(config.channelId));

    QList<ProtocolMessage> messages;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        messages.append(message);
    });

    QVERIFY2(service.send(config.channelId, {{QStringLiteral("text"), QStringLiteral("hello")}},
                          &err),
             qPrintable(err));

    QTRY_COMPARE_WITH_TIMEOUT(messages.size(), 2, 3000);

    const ProtocolMessage outbound = messages.at(0);
    QCOMPARE(outbound.direction, Direction::Outbound);
    QCOMPARE(outbound.channelId, QStringLiteral("echo1"));
    QCOMPARE(outbound.raw, QByteArray("hello\n"));
    QCOMPARE(outbound.parsed.value(QStringLiteral("text")).toString(), QStringLiteral("hello"));
    QVERIFY(outbound.valid);

    const ProtocolMessage inbound = messages.at(1);
    QCOMPARE(inbound.direction, Direction::Inbound);
    QCOMPARE(inbound.channelId, QStringLiteral("echo1"));
    QCOMPARE(inbound.protocolId, QStringLiteral("protocol_echo"));
    QCOMPARE(inbound.raw, QByteArray("hello\n"));
    QCOMPARE(inbound.parsed.value(QStringLiteral("text")).toString(), QStringLiteral("hello"));
    QVERIFY(inbound.valid);
    QVERIFY(inbound.timestamp.isValid());

    QVERIFY(service.removeChannel(config.channelId, &err));
    QCOMPARE(service.channelCount(), 0);
    QVERIFY(!service.removeChannel(config.channelId, &err));
}

void TestChannelService::delimiterJsonLoopback()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);

    ChannelConfig config;
    config.channelId = QStringLiteral("environment");
    config.name = QStringLiteral("环境数据");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("json_delimiter_demo");
    QString err;
    QVERIFY2(service.addChannel(config, &err), qPrintable(err));
    QVERIFY2(service.openChannel(config.channelId, &err), qPrintable(err));

    QList<ProtocolMessage> messages;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        messages.append(message);
    });
    QVERIFY2(service.send(config.channelId,
                          {{QStringLiteral("temperature"), 25.0},
                           {QStringLiteral("humidity"), 60}},
                          &err),
             qPrintable(err));

    QTRY_COMPARE_WITH_TIMEOUT(messages.size(), 2, 3000);
    QCOMPARE(messages.at(0).raw, QByteArray::fromHex("AA55FA003C0D0A"));
    QCOMPARE(messages.at(1).direction, Direction::Inbound);
    QCOMPARE(messages.at(1).parsed.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(messages.at(1).parsed.value(QStringLiteral("humidity")).toInt(), 60);
    QVERIFY2(messages.at(1).valid, qPrintable(messages.at(1).error));
}

void TestChannelService::rejectsInvalidConfiguration()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);
    QString err;

    ChannelConfig config;
    config.channelId = QStringLiteral("bad");
    config.transportPluginId = QStringLiteral("does_not_exist");
    config.protocolPluginId = QStringLiteral("protocol_echo");
    QVERIFY(!service.addChannel(config, &err));
    QVERIFY(err.contains(QStringLiteral("传输插件")));

    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("nope");
    QVERIFY(!service.addChannel(config, &err));
    QVERIFY(err.contains(QStringLiteral("协议插件")));

    config.channelId.clear();
    config.protocolPluginId = QStringLiteral("protocol_echo");
    QVERIFY(!service.addChannel(config, &err));
    QVERIFY(err.contains(QStringLiteral("通道 ID")));

    config.channelId = QStringLiteral("ok");
    QVERIFY(service.addChannel(config, &err));
    QVERIFY(!service.addChannel(config, &err));
    QVERIFY(err.contains(QStringLiteral("已存在")));
}

void TestChannelService::sendOnClosedChannelPublishesInvalidMessage()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);

    ChannelConfig config;
    config.channelId = QStringLiteral("closed");
    config.transportPluginId = QStringLiteral("transport_echo");
    config.protocolPluginId = QStringLiteral("protocol_echo");
    QString err;
    QVERIFY(service.addChannel(config, &err));

    QList<ProtocolMessage> messages;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        messages.append(message);
    });

    QVERIFY(!service.send(config.channelId, {{QStringLiteral("text"), QStringLiteral("x")}}, &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(messages.size(), 1);
    QVERIFY(!messages.first().valid);
    QCOMPARE(messages.first().direction, Direction::Outbound);
}

void TestChannelService::isolatesMultipleChannels()
{
    MessageBus bus;
    ChannelService service(&m_plugins, &bus);

    for (const QString& id : {QStringLiteral("A"), QStringLiteral("B")}) {
        ChannelConfig config;
        config.channelId = id;
        config.transportPluginId = QStringLiteral("transport_echo");
        config.protocolPluginId = QStringLiteral("protocol_echo");
        QString err;
        QVERIFY2(service.addChannel(config, &err), qPrintable(err));
        QVERIFY2(service.openChannel(id, &err), qPrintable(err));
    }

    int channelA = 0;
    int channelB = 0;
    bus.subscribeChannel(QStringLiteral("A"), [&](const ProtocolMessage&) { ++channelA; });
    bus.subscribeChannel(QStringLiteral("B"), [&](const ProtocolMessage&) { ++channelB; });

    QString err;
    QVERIFY(service.send(QStringLiteral("A"), {{QStringLiteral("text"), QStringLiteral("a")}},
                         &err));
    QTRY_COMPARE_WITH_TIMEOUT(channelA, 2, 3000);
    QCOMPARE(channelB, 0);
}

QTEST_GUILESS_MAIN(TestChannelService)
#include "test_channel_service.moc"
