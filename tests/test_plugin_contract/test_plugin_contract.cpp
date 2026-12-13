#include "core/PluginManager.h"

#include "interfaces/IProtocolPlugin.h"
#include "interfaces/ITransportPlugin.h"

#include <QMetaObject>
#include <QSignalSpy>
#include <QtTest>

class TestPluginContract : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void transportMetadataAndSignals();
    void echoTransportIsIdempotent();
    void tcpRejectsInvalidConfiguration();
    void serialRejectsInvalidConfiguration();
    void protocolContract();
    void configWidgetsAreSafe();

private:
    PluginManager m_plugins;
};

void TestPluginContract::initTestCase()
{
    QStringList errors;
    QVERIFY2(m_plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &errors),
             qPrintable(errors.join(QLatin1Char('\n'))));
    QVERIFY(!m_plugins.transports().isEmpty());
    QVERIFY(!m_plugins.protocols().isEmpty());
}

void TestPluginContract::transportMetadataAndSignals()
{
    for (ITransportPlugin* transport : m_plugins.transports()) {
        QVERIFY(transport);
        QVERIFY(!transport->pluginId().isEmpty());
        QVERIFY(!transport->displayName().isEmpty());
        QVERIFY(!transport->version().isEmpty());
        QObject* object = transport->asQObject();
        QVERIFY(object);
        const QMetaObject* meta = object->metaObject();
        QVERIFY2(meta->indexOfSignal("bytesReceived(QString,QByteArray)") >= 0,
                 qPrintable(transport->pluginId()));
        QVERIFY2(meta->indexOfSignal("stateChanged(QString,bool,QString)") >= 0,
                 qPrintable(transport->pluginId()));
        QVERIFY(transport->isOpen(QStringLiteral("never-opened")) == false);
        transport->close(QStringLiteral("never-opened"));
        transport->close(QStringLiteral("never-opened"));
    }
}

void TestPluginContract::echoTransportIsIdempotent()
{
    ITransportPlugin* echo = m_plugins.transport(QStringLiteral("transport_echo"));
    QVERIFY(echo);
    QSignalSpy received(echo->asQObject(), SIGNAL(bytesReceived(QString,QByteArray)));
    QSignalSpy state(echo->asQObject(), SIGNAL(stateChanged(QString,bool,QString)));

    QString err;
    QVERIFY2(echo->open(QStringLiteral("c"), {}, &err), qPrintable(err));
    QVERIFY(echo->isOpen(QStringLiteral("c")));
    QVERIFY2(echo->open(QStringLiteral("c"), {}, &err), qPrintable(err));
    QVERIFY2(echo->write(QStringLiteral("c"), QByteArray("abc"), &err), qPrintable(err));
    QCOMPARE(received.count(), 1);
    QCOMPARE(received.at(0).at(1).toByteArray(), QByteArray("abc"));
    echo->close(QStringLiteral("c"));
    echo->close(QStringLiteral("c"));
    QVERIFY(!echo->isOpen(QStringLiteral("c")));
    QVERIFY(!echo->write(QStringLiteral("c"), QByteArray("abc"), &err));
    QVERIFY(!err.isEmpty());
    QVERIFY(state.count() >= 2);

    QVERIFY(!echo->open(QStringLiteral("fail"), {{QStringLiteral("failOpen"), true}}, &err));
    QVERIFY(!err.isEmpty());
}

void TestPluginContract::tcpRejectsInvalidConfiguration()
{
    ITransportPlugin* tcp = m_plugins.transport(QStringLiteral("transport_tcp"));
    QVERIFY(tcp);
    QString err;
    QVERIFY(!tcp->open(QStringLiteral("bad"), {{QStringLiteral("port"), 0}}, &err));
    QVERIFY(!err.isEmpty());
    QVERIFY(!tcp->isOpen(QStringLiteral("bad")));
    tcp->close(QStringLiteral("bad"));
    tcp->close(QStringLiteral("bad"));
}

void TestPluginContract::serialRejectsInvalidConfiguration()
{
    ITransportPlugin* serial = m_plugins.transport(QStringLiteral("transport_serial"));
    QVERIFY(serial);
    QString err;
    QVERIFY(!serial->open(QStringLiteral("bad"), {{QStringLiteral("portName"), QString()}}, &err));
    QVERIFY(!err.isEmpty());
    QVERIFY(!serial->open(QStringLiteral("bad"),
                          {{QStringLiteral("portName"), QStringLiteral("COM_DOES_NOT_EXIST_999")}},
                          &err));
    QVERIFY(!err.isEmpty());
    serial->close(QStringLiteral("bad"));
}

void TestPluginContract::protocolContract()
{
    for (IProtocolPlugin* protocol : m_plugins.protocols()) {
        QVERIFY(protocol);
        QVERIFY(!protocol->pluginId().isEmpty());
        QVERIFY(!protocol->displayName().isEmpty());
        QVERIFY(!protocol->version().isEmpty());
        QVERIFY(protocol->asQObject());

        QString err;
        QVERIFY2(protocol->init({}, &err), qPrintable(protocol->pluginId() + ": " + err));
        QByteArray buffer;
        protocol->decode(QStringLiteral("empty"), buffer);
        protocol->shutdown();
        protocol->shutdown();
    }

    IProtocolPlugin* echo = m_plugins.protocol(QStringLiteral("protocol_echo"));
    QVERIFY(echo);
    QString err;
    QVERIFY(echo->init({}, &err));
    QByteArray buffer("one\ntwo\npartial");
    const QList<ProtocolMessage> messages = echo->decode(QStringLiteral("c"), buffer);
    QCOMPARE(messages.size(), 2);
    QCOMPARE(messages.at(0).parsed.value(QStringLiteral("text")).toString(),
             QStringLiteral("one"));
    QCOMPARE(buffer, QByteArray("partial"));

    QByteArray encoded = echo->encode(QStringLiteral("c"),
                                      {{QStringLiteral("text"), QStringLiteral("hello")}}, &err);
    QCOMPARE(encoded, QByteArray("hello\n"));
    QVERIFY(echo->encode(QStringLiteral("c"), {}, &err).isEmpty());
    QVERIFY(!err.isEmpty());
}

void TestPluginContract::configWidgetsAreSafe()
{
    for (IProtocolPlugin* protocol : m_plugins.protocols()) {
        QWidget* widget = protocol->createConfigWidget(nullptr);
        if (widget) {
            delete widget;
        }
    }
}

QTEST_GUILESS_MAIN(TestPluginContract)
#include "test_plugin_contract.moc"
