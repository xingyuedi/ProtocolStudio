#include "core/MessageBus.h"

#include <QSignalSpy>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <thread>

class TestMessageBus : public QObject {
    Q_OBJECT

private slots:
    void dispatchesToFilteredSubscribers();
    void filtersByDirection();
    void unsubscribes();
    void publishesAcrossThreads();
    void metatypeIsRegistered();
};

namespace {
ProtocolMessage makeMessage(const QString& channel, Direction direction, const QByteArray& raw)
{
    ProtocolMessage message;
    message.channelId = channel;
    message.direction = direction;
    message.raw = raw;
    message.timestamp = QDateTime::currentDateTime();
    return message;
}
} // namespace

void TestMessageBus::dispatchesToFilteredSubscribers()
{
    MessageBus bus;
    QSignalSpy spy(&bus, &MessageBus::messagePublished);

    int all = 0;
    int channelA = 0;
    int channelB = 0;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage&) { ++all; });
    bus.subscribeChannel(QStringLiteral("A"), [&](const ProtocolMessage&) { ++channelA; });
    bus.subscribeChannel(QStringLiteral("B"), [&](const ProtocolMessage&) { ++channelB; });

    bus.publish(makeMessage(QStringLiteral("A"), Direction::Inbound, "one"));
    bus.publish(makeMessage(QStringLiteral("B"), Direction::Outbound, "two"));
    bus.publish(makeMessage(QStringLiteral("A"), Direction::Outbound, "three"));

    QCOMPARE(spy.count(), 3);
    QCOMPARE(all, 3);
    QCOMPARE(channelA, 2);
    QCOMPARE(channelB, 1);
}

void TestMessageBus::filtersByDirection()
{
    MessageBus bus;
    MessageFilter inbound;
    inbound.hasDirection = true;
    inbound.direction = Direction::Inbound;
    int count = 0;
    bus.subscribe(inbound, [&](const ProtocolMessage& message) {
        QCOMPARE(message.direction, Direction::Inbound);
        ++count;
    });

    bus.publish(makeMessage(QStringLiteral("A"), Direction::Inbound, "in"));
    bus.publish(makeMessage(QStringLiteral("A"), Direction::Outbound, "out"));
    QCOMPARE(count, 1);
}

void TestMessageBus::unsubscribes()
{
    MessageBus bus;
    int count = 0;
    const int id = bus.subscribe(MessageFilter{}, [&](const ProtocolMessage&) { ++count; });
    QCOMPARE(bus.subscriberCount(), 1);
    bus.publish(makeMessage(QStringLiteral("A"), Direction::Inbound, "x"));
    bus.unsubscribe(id);
    bus.unsubscribe(id);
    bus.unsubscribe(9999);
    QCOMPARE(bus.subscriberCount(), 0);
    bus.publish(makeMessage(QStringLiteral("A"), Direction::Inbound, "x"));
    QCOMPARE(count, 1);
}

void TestMessageBus::publishesAcrossThreads()
{
    MessageBus bus;
    QSignalSpy spy(&bus, &MessageBus::messagePublished);
    std::atomic_bool invoked{false};
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage&) { invoked = true; });

    std::thread worker([&] {
        bus.publish(makeMessage(QStringLiteral("thread"), Direction::Inbound, "async"));
    });
    worker.join();

    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(invoked.load(), 3000);
    const auto message = spy.at(0).at(0).value<ProtocolMessage>();
    QCOMPARE(message.channelId, QStringLiteral("thread"));
}

void TestMessageBus::metatypeIsRegistered()
{
    QVERIFY(QMetaType::fromType<ProtocolMessage>().isValid());
    QVERIFY(QMetaType::fromType<ChannelConfig>().isValid());
    const QVariant variant = QVariant::fromValue(
        makeMessage(QStringLiteral("A"), Direction::Inbound, "x"));
    QCOMPARE(variant.value<ProtocolMessage>().channelId, QStringLiteral("A"));
}

QTEST_GUILESS_MAIN(TestMessageBus)
#include "test_message_bus.moc"
