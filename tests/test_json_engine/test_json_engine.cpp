#include "core/JsonConfigEngine.h"
#include "core/JsonProtocolAdapter.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

class TestJsonEngine : public QObject {
    Q_OBJECT

private slots:
    void delimiterFramingAndPartialBuffer();
    void delimiterEncodeKeepsDelimiters();
    void fixedFramingExtractsSeveralFrames();
    void lengthFieldFraming();
    void sum8ChecksumMarksInvalidFrame();
    void crc16ModbusChecksum();
    void fieldEndianAndScale();
    void encodesFields();
    void rawEncodeBypassesRules();
    void adapterLoadsSampleProtocol();
    void bitfieldsDecodeAndEncode();
    void rejectsInvalidBitfields();
    void rejectsInvalidRules();
};

namespace {

JsonConfigEngine makeEngine(const QByteArray& json, QString* error = nullptr)
{
    JsonConfigEngine engine;
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = parseError.errorString();
        }
        return engine;
    }
    QString loadError;
    if (!engine.loadFromJson(document.object(), &loadError)) {
        if (error) {
            *error = loadError;
        }
    }
    return engine;
}

} // namespace

void TestJsonEngine::delimiterFramingAndPartialBuffer()
{
    QString error;
    JsonConfigEngine engine = makeEngine(R"({
        "id": "delim",
        "framing": {"type": "delimiter", "start": "AA55", "end": "0D0A",
                     "includeDelimiters": false},
        "fields": [
            {"name": "temperature", "offset": 0, "size": 2, "type": "int16",
             "endian": "little", "scale": 0.1},
            {"name": "humidity", "offset": 2, "size": 1, "type": "uint8"}
        ]
    })", &error);
    QVERIFY2(engine.isValid(), qPrintable(error));

    QByteArray buffer = QByteArray::fromHex("AA552C");
    QVERIFY(engine.decode(QStringLiteral("ch"), buffer).isEmpty());
    QCOMPARE(buffer, QByteArray::fromHex("AA552C"));

    buffer.append(QByteArray::fromHex("015A0D0A"));
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("ch"), buffer);
    QCOMPARE(messages.size(), 1);
    QVERIFY(buffer.isEmpty());
    QCOMPARE(messages.first().raw, QByteArray::fromHex("2C015A"));
    QCOMPARE(messages.first().parsed.value(QStringLiteral("temperature")).toDouble(), 30.0);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("humidity")).toInt(), 90);
}

void TestJsonEngine::delimiterEncodeKeepsDelimiters()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "delimiter", "start": "AA55", "end": "0D0A",
                     "includeDelimiters": false},
        "fields": [
            {"name": "temperature", "offset": 0, "size": 2, "type": "int16",
             "endian": "little", "scale": 0.1},
            {"name": "humidity", "offset": 2, "size": 1, "type": "uint8"}
        ]
    })");
    QVERIFY(engine.isValid());

    QString err;
    const QByteArray frame = engine.encode(QStringLiteral("env"),
                                           {{QStringLiteral("temperature"), 25.0},
                                            {QStringLiteral("humidity"), 60}},
                                           &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(frame, QByteArray::fromHex("AA55FA003C0D0A"));

    QByteArray buffer = frame;
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("env"), buffer);
    QCOMPARE(messages.size(), 1);
    QVERIFY2(messages.first().valid, qPrintable(messages.first().error));
    QCOMPARE(messages.first().parsed.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("humidity")).toInt(), 60);
}

void TestJsonEngine::fixedFramingExtractsSeveralFrames()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 4},
        "fields": [
            {"name": "a", "offset": 0, "size": 2, "type": "uint16", "endian": "big"},
            {"name": "b", "offset": 2, "size": 2, "type": "int16", "endian": "little"}
        ]
    })");
    QVERIFY(engine.isValid());

    QByteArray buffer = QByteArray::fromHex("00010002" "0003FEFF" "00");
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("ch"), buffer);
    QCOMPARE(messages.size(), 2);
    QCOMPARE(buffer, QByteArray::fromHex("00"));
    QCOMPARE(messages.at(0).parsed.value(QStringLiteral("a")).toInt(), 1);
    QCOMPARE(messages.at(0).parsed.value(QStringLiteral("b")).toInt(), 512);
    QCOMPARE(messages.at(1).parsed.value(QStringLiteral("a")).toInt(), 3);
    QCOMPARE(messages.at(1).parsed.value(QStringLiteral("b")).toInt(), -2);
}

void TestJsonEngine::lengthFieldFraming()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "lengthField", "offset": 0, "size": 1,
                     "includesHeader": false, "endian": "big"},
        "fields": [
            {"name": "length", "offset": 0, "size": 1, "type": "uint8"},
            {"name": "value", "offset": 1, "size": 2, "type": "uint16", "endian": "big"}
        ]
    })");
    QVERIFY(engine.isValid());

    QByteArray buffer = QByteArray::fromHex("021234");
    QCOMPARE(engine.decode(QStringLiteral("ch"), buffer).size(), 1);
    QVERIFY(buffer.isEmpty());

    buffer = QByteArray::fromHex("0212"); // incomplete payload
    QVERIFY(engine.decode(QStringLiteral("ch"), buffer).isEmpty());
    QCOMPARE(buffer.size(), 2);
}

void TestJsonEngine::sum8ChecksumMarksInvalidFrame()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 4},
        "fields": [{"name": "a", "offset": 0, "size": 2, "type": "uint16"}],
        "checksum": {"type": "sum8", "offset": 3, "range": [0, 3], "field": "checksum"}
    })");
    QVERIFY(engine.isValid());

    QByteArray valid = QByteArray::fromHex("00010001");
    const QList<ProtocolMessage> good = engine.decode(QStringLiteral("ch"), valid);
    QCOMPARE(good.size(), 1);
    QVERIFY(good.first().valid);
    QCOMPARE(good.first().parsed.value(QStringLiteral("checksum")).toInt(), 1);

    QByteArray invalid = QByteArray::fromHex("00010002");
    const QList<ProtocolMessage> bad = engine.decode(QStringLiteral("ch"), invalid);
    QCOMPARE(bad.size(), 1);
    QVERIFY(!bad.first().valid);
    QVERIFY(bad.first().error.contains(QStringLiteral("checksum")));
}

void TestJsonEngine::crc16ModbusChecksum()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 8},
        "checksum": {"type": "crc16", "algorithm": "modbus", "offset": -2,
                      "range": [0, -2], "byteOrder": "little"}
    })");
    QVERIFY(engine.isValid());

    QByteArray frame = QByteArray::fromHex("01030000000AC5CD");
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("ch"), frame);
    QCOMPARE(messages.size(), 1);
    QVERIFY2(messages.first().valid, qPrintable(messages.first().error));

    QByteArray corrupt = QByteArray::fromHex("01030000000AC5CE");
    const QList<ProtocolMessage> bad = engine.decode(QStringLiteral("ch"), corrupt);
    QCOMPARE(bad.size(), 1);
    QVERIFY(!bad.first().valid);
}

void TestJsonEngine::fieldEndianAndScale()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 8},
        "fields": [
            {"name": "big", "offset": 0, "size": 2, "type": "uint16", "endian": "big"},
            {"name": "little", "offset": 2, "size": 2, "type": "uint16", "endian": "little"},
            {"name": "scaled", "offset": 4, "size": 2, "type": "int16", "endian": "big",
             "scale": 0.1},
            {"name": "text", "offset": 6, "size": 2, "type": "string"}
        ]
    })");
    QVERIFY(engine.isValid());

    QByteArray frame = QByteArray::fromHex("12343412FFF6" "4F4B");
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("ch"), frame);
    QCOMPARE(messages.size(), 1);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("big")).toInt(), 0x1234);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("little")).toInt(), 0x1234);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("scaled")).toDouble(), -1.0);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("text")).toString(),
             QStringLiteral("OK"));
}

void TestJsonEngine::encodesFields()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 4},
        "fields": [
            {"name": "a", "offset": 0, "size": 2, "type": "uint16", "endian": "big"},
            {"name": "b", "offset": 2, "size": 2, "type": "uint16", "endian": "little"}
        ]
    })");
    QVERIFY(engine.isValid());

    QString err;
    const QByteArray frame = engine.encode(QStringLiteral("ch"),
                                           {{QStringLiteral("a"), 0x1234},
                                            {QStringLiteral("b"), 0x5678}},
                                           &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(frame, QByteArray::fromHex("12347856"));

    QByteArray buffer = frame;
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("ch"), buffer);
    QCOMPARE(messages.size(), 1);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("a")).toInt(), 0x1234);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("b")).toInt(), 0x5678);
}

void TestJsonEngine::rawEncodeBypassesRules()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 2},
        "fields": [{"name": "a", "offset": 0, "size": 2, "type": "uint16"}]
    })");
    QVERIFY(engine.isValid());
    QString err;
    QCOMPARE(engine.encode(QStringLiteral("ch"),
                           {{QStringLiteral("rawHex"), QStringLiteral("AA BB")}}, &err),
             QByteArray::fromHex("AABB"));
    QVERIFY(err.isEmpty());
}

void TestJsonEngine::adapterLoadsSampleProtocol()
{
    const QString path = QStringLiteral(PS_PLUGIN_DIR)
        + QStringLiteral("/json_protocols/json_sensor.json");
    JsonProtocolAdapter adapter;
    QString err;
    QVERIFY2(adapter.loadFromFile(path, &err), qPrintable(err));
    QCOMPARE(adapter.pluginId(), QStringLiteral("json_sensor"));
    QVERIFY2(adapter.init({}, &err), qPrintable(err));

    QByteArray buffer = QByteArray::fromHex("000100FA010000FC");
    const QList<ProtocolMessage> messages = adapter.decode(QStringLiteral("sensor"), buffer);
    QCOMPARE(messages.size(), 1);
    QVERIFY2(messages.first().valid, qPrintable(messages.first().error));
    QCOMPARE(messages.first().parsed.value(QStringLiteral("deviceId")).toInt(), 1);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("status")).toInt(), 1);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("enabled")).toBool(), false);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("mode")).toInt(), 0);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("alarm")).toBool(), false);
    QCOMPARE(messages.first().protocolId, QStringLiteral("json_sensor"));
    adapter.shutdown();
}

void TestJsonEngine::bitfieldsDecodeAndEncode()
{
    JsonConfigEngine engine = makeEngine(R"({
        "framing": {"type": "fixed", "size": 2},
        "fields": [
            { "name": "flags", "offset": 0, "size": 2, "type": "uint16",
              "endian": "big",
              "bits": [
                { "name": "enabled", "bitOffset": 0, "bitSize": 1 },
                { "name": "mode", "bitOffset": 1, "bitSize": 3 },
                { "name": "alarm", "bitOffset": 4, "bitSize": 1 }
              ] }
        ]
    })");
    QVERIFY(engine.isValid());

    QByteArray buffer = QByteArray::fromHex("0017");
    const QList<ProtocolMessage> messages = engine.decode(QStringLiteral("ch"), buffer);
    QCOMPARE(messages.size(), 1);
    QVERIFY2(messages.first().valid, qPrintable(messages.first().error));
    QCOMPARE(messages.first().parsed.value(QStringLiteral("flags")).toInt(), 0x17);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("mode")).toInt(), 3);
    QCOMPARE(messages.first().parsed.value(QStringLiteral("alarm")).toBool(), true);

    QString err;
    const QByteArray frame = engine.encode(QStringLiteral("ch"),
                                           {{QStringLiteral("enabled"), true},
                                            {QStringLiteral("mode"), 3},
                                            {QStringLiteral("alarm"), true}},
                                           &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(frame, QByteArray::fromHex("0017"));
}

void TestJsonEngine::rejectsInvalidBitfields()
{
    JsonConfigEngine engine;
    QString err;
    QVERIFY(!engine.loadFromJson(QJsonDocument::fromJson(R"({
        "framing": {"type": "fixed", "size": 2},
        "fields": [
            { "name": "flags", "offset": 0, "size": 2, "type": "uint16",
              "bits": [
                { "name": "a", "bitOffset": 0, "bitSize": 4 },
                { "name": "b", "bitOffset": 3, "bitSize": 2 }
              ] }
        ]
    })").object(), &err));

    QVERIFY(!engine.loadFromJson(QJsonDocument::fromJson(R"({
        "framing": {"type": "fixed", "size": 2},
        "fields": [
            { "name": "flags", "offset": 0, "size": 2, "type": "uint16",
              "bits": [ { "name": "a", "bitOffset": 15, "bitSize": 2 } ] }
        ]
    })").object(), &err));

    QVERIFY(!engine.loadFromJson(QJsonDocument::fromJson(R"({
        "framing": {"type": "fixed", "size": 4},
        "fields": [
            { "name": "text", "offset": 0, "size": 4, "type": "string",
              "bits": [ { "name": "a", "bitOffset": 0, "bitSize": 1 } ] }
        ]
    })").object(), &err));
}

void TestJsonEngine::rejectsInvalidRules()
{
    JsonConfigEngine engine;
    QString err;
    QVERIFY(!engine.loadFromJson(QJsonObject{}, &err));
    QVERIFY(err.contains(QStringLiteral("framing")));

    QJsonObject object = QJsonDocument::fromJson(R"({"framing":{"type":"fixed","size":0}})")
                             .object();
    QVERIFY(!engine.loadFromJson(object, &err));

    object = QJsonDocument::fromJson(
        R"({"framing":{"type":"delimiter"},"fields":[]})").object();
    QVERIFY(!engine.loadFromJson(object, &err));
}

QTEST_GUILESS_MAIN(TestJsonEngine)
#include "test_json_engine.moc"
