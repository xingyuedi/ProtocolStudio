#include "core/LogStore.h"
#include "core/MessageBus.h"
#include "core/ReplayService.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestLogReplay : public QObject {
    Q_OBJECT

private slots:
    void ringBufferDropsOldest();
    void filtersByChannelDirectionAndKeyword();
    void exportsCsvAndHex();
    void replayMarksAndPublishesSynchronously();
    void replayFileRoundTrip();
    void replayAsynchronouslyFinishes();
};

namespace {

ProtocolMessage makeMessage(int index, const QString& channel = QStringLiteral("A"),
                            Direction direction = Direction::Inbound)
{
    ProtocolMessage message;
    message.channelId = channel;
    message.direction = direction;
    message.protocolId = QStringLiteral("protocol_echo");
    message.raw = QStringLiteral("frame-%1\n").arg(index).toUtf8();
    message.parsed.insert(QStringLiteral("text"), QStringLiteral("frame-%1").arg(index));
    message.parsed.insert(QStringLiteral("index"), index);
    message.timestamp = QDateTime::currentDateTime().addMSecs(index);
    message.valid = true;
    return message;
}

} // namespace

void TestLogReplay::ringBufferDropsOldest()
{
    LogStore store;
    store.setCapacity(3);
    QCOMPARE(store.capacity(), 3);
    for (int i = 0; i < 5; ++i) {
        store.append(makeMessage(i));
    }
    QCOMPARE(store.count(), 3);
    const QList<ProtocolMessage> messages = store.messages();
    QCOMPARE(messages.size(), 3);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("index")).toInt(), 2);
    QCOMPARE(messages.last().parsed.value(QStringLiteral("index")).toInt(), 4);

    store.setCapacity(2);
    QCOMPARE(store.count(), 2);
    store.clear();
    QCOMPARE(store.count(), 0);
}

void TestLogReplay::filtersByChannelDirectionAndKeyword()
{
    LogStore store;
    store.append(makeMessage(0, QStringLiteral("A"), Direction::Inbound));
    store.append(makeMessage(1, QStringLiteral("B"), Direction::Inbound));
    store.append(makeMessage(2, QStringLiteral("A"), Direction::Outbound));

    LogFilter filter;
    filter.channelId = QStringLiteral("A");
    QCOMPARE(store.filtered(filter).size(), 2);

    filter.hasDirection = true;
    filter.direction = Direction::Outbound;
    QCOMPARE(store.filtered(filter).size(), 1);

    LogFilter keyword;
    keyword.keyword = QStringLiteral("frame-1");
    QCOMPARE(store.filtered(keyword).size(), 1);
    keyword.keyword = QStringLiteral("nope");
    QVERIFY(store.filtered(keyword).isEmpty());
}

void TestLogReplay::exportsCsvAndHex()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LogStore store;
    store.append(makeMessage(0));
    store.append(makeMessage(1, QStringLiteral("B"), Direction::Outbound));
    store.append([] {
        ProtocolMessage message = makeMessage(2);
        message.valid = false;
        message.error = QStringLiteral("bad, \"frame\"");
        return message;
    }());

    const QString csv = dir.filePath(QStringLiteral("log.csv"));
    QString err;
    QVERIFY2(store.exportCsv(csv, LogFilter{}, &err), qPrintable(err));
    QFile csvFile(csv);
    QVERIFY(csvFile.open(QIODevice::ReadOnly));
    const QByteArray csvData = csvFile.readAll();
    QVERIFY(csvData.contains("timestamp,direction,channel"));
    QVERIFY(csvData.contains("bad, \"\"frame\"\""));
    QVERIFY(csvData.contains("frame-1"));

    const QString hex = dir.filePath(QStringLiteral("log.txt"));
    QVERIFY2(store.exportHex(hex, LogFilter{}, &err), qPrintable(err));
    QFile hexFile(hex);
    QVERIFY(hexFile.open(QIODevice::ReadOnly));
    const QByteArray hexData = hexFile.readAll();
    QVERIFY(hexData.contains("66 72 61 6D 65 2D 31"));
}

void TestLogReplay::replayMarksAndPublishesSynchronously()
{
    MessageBus bus;
    ReplayService replay(&bus);
    QSignalSpy finished(&replay, &ReplayService::finished);
    QList<ProtocolMessage> published;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        published.append(message);
    });

    const QList<ProtocolMessage> input{makeMessage(0), makeMessage(1), makeMessage(2)};
    QString err;
    QVERIFY2(replay.start(input, 0, &err), qPrintable(err));
    QCOMPARE(published.size(), 3);
    QCOMPARE(finished.count(), 1);
    QVERIFY(!replay.isRunning());
    for (int i = 0; i < published.size(); ++i) {
        QVERIFY(published.at(i).replay);
        QCOMPARE(published.at(i).raw, input.at(i).raw);
        QCOMPARE(published.at(i).parsed.value(QStringLiteral("index")).toInt(), i);
    }
}

void TestLogReplay::replayFileRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("replay.json"));

    QList<ProtocolMessage> input{makeMessage(0), makeMessage(1, QStringLiteral("B"),
                                                             Direction::Outbound)};
    input[1].parsed.insert(QStringLiteral("flag"), true);
    QString err;
    QVERIFY2(ReplayService::saveFile(path, input, &err), qPrintable(err));

    QList<ProtocolMessage> loaded;
    QVERIFY2(ReplayService::loadFile(path, &loaded, &err), qPrintable(err));
    QCOMPARE(loaded.size(), 2);
    QCOMPARE(loaded.at(0).channelId, input.at(0).channelId);
    QCOMPARE(loaded.at(0).raw, input.at(0).raw);
    QCOMPARE(loaded.at(1).direction, Direction::Outbound);
    QCOMPARE(loaded.at(1).parsed.value(QStringLiteral("flag")).toBool(), true);
    QVERIFY(loaded.at(0).replay);
}

void TestLogReplay::replayAsynchronouslyFinishes()
{
    MessageBus bus;
    ReplayService replay(&bus);
    QSignalSpy finished(&replay, &ReplayService::finished);
    QList<ProtocolMessage> published;
    bus.subscribe(MessageFilter{}, [&](const ProtocolMessage& message) {
        published.append(message);
    });

    QString err;
    QVERIFY(replay.start({makeMessage(0), makeMessage(1)}, 1, &err));
    QVERIFY(replay.isRunning());
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 3000);
    QCOMPARE(published.size(), 2);
    QVERIFY(!replay.isRunning());
}

QTEST_GUILESS_MAIN(TestLogReplay)
#include "test_log_replay.moc"
