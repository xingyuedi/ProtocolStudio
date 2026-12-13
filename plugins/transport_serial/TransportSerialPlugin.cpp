#include "TransportSerialPlugin.h"

#include <QSerialPort>

namespace {

QSerialPort::DataBits dataBitsFromInt(int value, bool* ok)
{
    *ok = true;
    switch (value) {
    case 5: return QSerialPort::Data5;
    case 6: return QSerialPort::Data6;
    case 7: return QSerialPort::Data7;
    case 8: return QSerialPort::Data8;
    default:
        *ok = false;
        return QSerialPort::Data8;
    }
}

QSerialPort::Parity parityFromString(const QString& value, bool* ok)
{
    const QString lower = value.trimmed().toLower();
    *ok = true;
    if (lower.isEmpty() || lower == QStringLiteral("none")) return QSerialPort::NoParity;
    if (lower == QStringLiteral("even")) return QSerialPort::EvenParity;
    if (lower == QStringLiteral("odd")) return QSerialPort::OddParity;
    if (lower == QStringLiteral("mark")) return QSerialPort::MarkParity;
    if (lower == QStringLiteral("space")) return QSerialPort::SpaceParity;
    *ok = false;
    return QSerialPort::NoParity;
}

QSerialPort::StopBits stopBitsFromDouble(double value, bool* ok)
{
    *ok = true;
    if (qFuzzyCompare(value, 1.0)) return QSerialPort::OneStop;
    if (qFuzzyCompare(value, 1.5)) return QSerialPort::OneAndHalfStop;
    if (qFuzzyCompare(value, 2.0)) return QSerialPort::TwoStop;
    *ok = false;
    return QSerialPort::OneStop;
}

QSerialPort::FlowControl flowFromString(const QString& value, bool* ok)
{
    const QString lower = value.trimmed().toLower();
    *ok = true;
    if (lower.isEmpty() || lower == QStringLiteral("none")) return QSerialPort::NoFlowControl;
    if (lower == QStringLiteral("hardware")) return QSerialPort::HardwareControl;
    if (lower == QStringLiteral("software")) return QSerialPort::SoftwareControl;
    *ok = false;
    return QSerialPort::NoFlowControl;
}

} // namespace

TransportSerialPlugin::TransportSerialPlugin(QObject* parent)
    : QObject(parent)
{
}

TransportSerialPlugin::~TransportSerialPlugin()
{
    const QList<QSerialPort*> ports = m_ports.values();
    m_ports.clear();
    for (QSerialPort* port : ports) {
        if (port->isOpen()) {
            port->close();
        }
        delete port;
    }
}

QSerialPort* TransportSerialPlugin::portFor(const QString& channelId) const
{
    return m_ports.value(channelId, nullptr);
}

bool TransportSerialPlugin::open(const QString& channelId, const QVariantMap& cfg, QString* err)
{
    if (channelId.isEmpty()) {
        if (err) {
            *err = QStringLiteral("通道 ID 不能为空");
        }
        return false;
    }

    const QString portName = cfg.value(QStringLiteral("portName"),
                                       cfg.value(QStringLiteral("port")))
                                 .toString().trimmed();
    if (portName.isEmpty()) {
        if (err) {
            *err = QStringLiteral("串口传输需要 'portName' 设置");
        }
        return false;
    }

    bool baudOk = false;
    const int baudRate = cfg.value(QStringLiteral("baudRate"), 115200).toInt(&baudOk);
    if (!baudOk || baudRate <= 0) {
        if (err) {
            *err = QStringLiteral("串口传输需要正数 baudRate");
        }
        return false;
    }

    bool dataOk = false;
    const QSerialPort::DataBits dataBits =
        dataBitsFromInt(cfg.value(QStringLiteral("dataBits"), 8).toInt(), &dataOk);
    bool parityOk = false;
    const QSerialPort::Parity parity =
        parityFromString(cfg.value(QStringLiteral("parity")).toString(), &parityOk);
    bool stopOk = false;
    const QSerialPort::StopBits stopBits =
        stopBitsFromDouble(cfg.value(QStringLiteral("stopBits"), 1).toDouble(), &stopOk);
    bool flowOk = false;
    const QSerialPort::FlowControl flow =
        flowFromString(cfg.value(QStringLiteral("flowControl")).toString(), &flowOk);

    if (!dataOk || !parityOk || !stopOk || !flowOk) {
        if (err) {
            *err = QStringLiteral("串口的 dataBits/parity/stopBits/flowControl 设置无效");
        }
        return false;
    }

    QSerialPort* existing = portFor(channelId);
    if (existing && existing->isOpen()) {
        return true;
    }
    if (existing) {
        m_ports.remove(channelId);
        existing->deleteLater();
    }

    auto* port = new QSerialPort(this);
    port->setPortName(portName);
    const bool configured = port->setBaudRate(baudRate)
        && port->setDataBits(dataBits)
        && port->setParity(parity)
        && port->setStopBits(stopBits)
        && port->setFlowControl(flow);
    if (!configured) {
        if (err) {
            *err = QStringLiteral("无法配置串口“%1”：%2")
                       .arg(portName, port->errorString());
        }
        delete port;
        return false;
    }

    if (!port->open(QIODevice::ReadWrite)) {
        if (err) {
            *err = QStringLiteral("无法打开串口“%1”：%2")
                       .arg(portName, port->errorString());
        }
        delete port;
        return false;
    }

    m_ports.insert(channelId, port);
    connect(port, &QSerialPort::readyRead, this, [this, channelId, port] {
        const QByteArray data = port->readAll();
        if (!data.isEmpty()) {
            emit bytesReceived(channelId, data);
        }
    });
    connect(port, &QSerialPort::errorOccurred, this,
            [this, channelId, port](QSerialPort::SerialPortError error) {
                if (error == QSerialPort::NoError) {
                    return;
                }
                emit stateChanged(channelId, port->isOpen(), port->errorString());
            });

    emit stateChanged(channelId, true, QStringLiteral("已打开"));
    return true;
}

void TransportSerialPlugin::close(const QString& channelId)
{
    QSerialPort* port = m_ports.take(channelId);
    if (!port) {
        return;
    }
    port->disconnect(this);
    if (port->isOpen()) {
        port->close();
    }
    port->deleteLater();
    emit stateChanged(channelId, false, QStringLiteral("已关闭"));
}

bool TransportSerialPlugin::isOpen(const QString& channelId) const
{
    QSerialPort* port = portFor(channelId);
    return port && port->isOpen();
}

bool TransportSerialPlugin::write(const QString& channelId, const QByteArray& data, QString* err)
{
    QSerialPort* port = portFor(channelId);
    if (!port || !port->isOpen()) {
        if (err) {
            *err = QStringLiteral("串口通道“%1”未打开").arg(channelId);
        }
        return false;
    }
    const qint64 written = port->write(data);
    if (written != data.size()) {
        if (err) {
            *err = written < 0
                ? port->errorString()
                : QStringLiteral("串口仅接受 %1/%2 字节")
                      .arg(written).arg(data.size());
        }
        return false;
    }
    port->flush();
    return true;
}
