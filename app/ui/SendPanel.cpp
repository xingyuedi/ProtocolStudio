#include "SendPanel.h"

#include "ChannelService.h"
#include "IProtocolPlugin.h"
#include "PluginManager.h"
#include "SendEditor.h"
#include "ui/AppTheme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

SendPanel::SendPanel(PluginManager* plugins, ChannelService* channels, QWidget* parent)
    : QFrame(parent)
    , m_plugins(plugins)
    , m_channels(channels)
{
    setObjectName(QStringLiteral("Card"));
    setMinimumWidth(300);
    setMaximumWidth(390);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("发送数据"), this);
    title->setObjectName(QStringLiteral("SectionTitle"));
    layout->addWidget(title);

    auto* subtitle = new QLabel(
        QStringLiteral("编辑一次即可重复发送，支持设置发送间隔。"), this);
    subtitle->setObjectName(QStringLiteral("Hint"));
    subtitle->setWordWrap(true);
    layout->addWidget(subtitle);

    m_protocolLabel = new QLabel(QStringLiteral("未选择通道"), this);
    m_protocolLabel->setObjectName(QStringLiteral("ProtocolPill"));
    m_protocolLabel->setWordWrap(true);
    layout->addWidget(m_protocolLabel);

    m_editor = new SendEditor(this);
    layout->addWidget(m_editor, 1);

    auto* intervalRow = new QHBoxLayout;
    auto* intervalLabel = new QLabel(QStringLiteral("发送间隔"), this);
    intervalLabel->setObjectName(QStringLiteral("Hint"));
    m_intervalSpin = new QSpinBox(this);
    m_intervalSpin->setRange(10, 3600000);
    m_intervalSpin->setSingleStep(100);
    m_intervalSpin->setValue(1000);
    m_intervalSpin->setSuffix(QStringLiteral(" ms"));
    m_intervalSpin->setToolTip(QStringLiteral("周期发送时两次发送之间的间隔"));
    intervalRow->addWidget(intervalLabel);
    intervalRow->addWidget(m_intervalSpin, 1);
    layout->addLayout(intervalRow);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(8);
    m_sendButton = new QPushButton(QStringLiteral("发送一次"), this);
    m_sendButton->setObjectName(QStringLiteral("PrimaryButton"));
    m_sendButton->setIcon(AppTheme::actionIcon(AppTheme::Icon::Send, Qt::white));
    m_sendButton->setMinimumHeight(36);
    m_autoButton = new QPushButton(QStringLiteral("开始周期"), this);
    m_autoButton->setMinimumHeight(36);
    buttonRow->addWidget(m_sendButton, 1);
    buttonRow->addWidget(m_autoButton, 1);
    layout->addLayout(buttonRow);

    m_status = new QLabel(QStringLiteral("选择通道后开始编辑。"), this);
    m_status->setObjectName(QStringLiteral("Hint"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &SendPanel::onTimer);
    connect(m_sendButton, &QPushButton::clicked, this, &SendPanel::sendOnce);
    connect(m_autoButton, &QPushButton::clicked, this, [this] {
        if (m_autoSending) {
            stopAutoSend();
        } else {
            startAutoSend();
        }
    });
    connect(m_intervalSpin, &QSpinBox::valueChanged, this, [this](int value) {
        if (m_autoSending) {
            m_timer->setInterval(value);
            setStatus(QStringLiteral("每 %1 ms 自动发送").arg(value));
        }
    });

    updateControls();
}

SendPanel::~SendPanel()
{
    stopAutoSend();
}

void SendPanel::selectChannel(const ChannelConfig& config)
{
    if (m_channelId == config.channelId && m_protocolId == config.protocolPluginId
        && m_protocol) {
        return;
    }

    saveCurrentState();
    stopAutoSend();

    m_channelId = config.channelId;
    m_protocolId = config.protocolPluginId;
    m_protocol = m_plugins ? m_plugins->protocol(config.protocolPluginId) : nullptr;

    m_editor->setProtocol(m_protocol);
    if (m_protocol) {
        m_editor->setPayload(m_payloadCache.value(m_channelId));
        const QString name = m_protocol->displayName().isEmpty()
            ? m_protocolId : m_protocol->displayName();
        m_protocolLabel->setText(QStringLiteral("%1（%2）").arg(name, m_protocolId));
    } else {
        m_protocolLabel->setText(QStringLiteral("协议不可用：%1").arg(m_protocolId));
    }

    const int cachedInterval = m_intervalCache.value(m_channelId, 1000);
    m_intervalSpin->setValue(cachedInterval);
    updateControls();

    if (m_protocol) {
        setStatus(QStringLiteral("就绪，可编辑后发送。"));
    } else {
        setStatus(QStringLiteral("找不到协议插件：%1").arg(m_protocolId), true);
    }
}

void SendPanel::clearChannel()
{
    saveCurrentState();
    stopAutoSend();
    m_channelId.clear();
    m_protocolId.clear();
    m_protocol = nullptr;
    m_editor->setProtocol(nullptr);
    m_protocolLabel->setText(QStringLiteral("未选择通道"));
    updateControls();
    setStatus(QStringLiteral("选择通道后开始编辑。"));
}

void SendPanel::saveCurrentState()
{
    if (!m_channelId.isEmpty() && m_editor && m_protocol) {
        m_payloadCache.insert(m_channelId, m_editor->payload());
        m_intervalCache.insert(m_channelId, m_intervalSpin->value());
    }
}

void SendPanel::setPayload(const QVariantMap& payload)
{
    m_editor->setPayload(payload);
}

QVariantMap SendPanel::payload() const
{
    return m_editor->payload();
}

void SendPanel::setInterval(int milliseconds)
{
    m_intervalSpin->setValue(milliseconds);
}

int SendPanel::interval() const
{
    return m_intervalSpin->value();
}

bool SendPanel::sendPayload(QString* err)
{
    if (err) {
        err->clear();
    }
    if (m_channelId.isEmpty()) {
        if (err) {
            *err = QStringLiteral("请先选择一个通道。");
        }
        return false;
    }
    if (!m_protocol) {
        if (err) {
            *err = QStringLiteral("找不到协议插件：%1").arg(m_protocolId);
        }
        return false;
    }
    QString validationError;
    if (!m_editor->validate(&validationError)) {
        if (err) {
            *err = validationError;
        }
        return false;
    }
    if (!m_channels) {
        if (err) {
            *err = QStringLiteral("没有可用的通道服务。");
        }
        return false;
    }
    const QVariantMap current = m_editor->payload();
    QString sendError;
    if (!m_channels->send(m_channelId, current, &sendError)) {
        if (err) {
            *err = sendError;
        }
        return false;
    }
    m_payloadCache.insert(m_channelId, current);
    return true;
}

void SendPanel::sendOnce()
{
    QString error;
    if (!sendPayload(&error)) {
        setStatus(QStringLiteral("发送失败：%1").arg(error), true);
        emit errorOccurred(error);
        if (m_autoSending) {
            stopAutoSend();
        }
        return;
    }
    setStatus(QStringLiteral("已发送 · %1")
                  .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
    emit sent(m_channelId);
}

void SendPanel::startAutoSend()
{
    if (m_autoSending) {
        return;
    }
    QString error;
    if (!sendPayload(&error)) {
        setStatus(QStringLiteral("无法开始周期发送：%1").arg(error), true);
        emit errorOccurred(error);
        return;
    }
    m_autoSending = true;
    m_timer->start(m_intervalSpin->value());
    m_autoButton->setText(QStringLiteral("停止周期"));
    setStatus(QStringLiteral("每 %1 ms 自动发送").arg(m_intervalSpin->value()));
}

void SendPanel::stopAutoSend()
{
    const bool wasRunning = m_autoSending;
    m_autoSending = false;
    if (m_timer) {
        m_timer->stop();
    }
    if (m_autoButton) {
        m_autoButton->setText(QStringLiteral("开始周期"));
    }
    if (wasRunning) {
        setStatus(QStringLiteral("周期发送已停止"));
    }
}

void SendPanel::updateControls()
{
    const bool ready = !m_channelId.isEmpty() && m_protocol != nullptr;
    if (m_editor) {
        m_editor->setEnabled(ready);
    }
    if (m_sendButton) {
        m_sendButton->setEnabled(ready);
    }
    if (m_autoButton) {
        m_autoButton->setEnabled(ready);
    }
    if (m_intervalSpin) {
        m_intervalSpin->setEnabled(ready);
    }
}

void SendPanel::setStatus(const QString& text, bool error)
{
    if (!m_status) {
        return;
    }
    m_status->setText(text);
    m_status->setStyleSheet(error ? QStringLiteral("color: #DC2626;")
                                  : QStringLiteral("color: #6B7280;"));
}

void SendPanel::onTimer()
{
    QString error;
    if (!sendPayload(&error)) {
        stopAutoSend();
        setStatus(QStringLiteral("发送失败：%1").arg(error), true);
        emit errorOccurred(error);
        return;
    }
    setStatus(QStringLiteral("每 %1 ms 自动发送 · 最近一次 %2")
                  .arg(m_intervalSpin->value())
                  .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
}
