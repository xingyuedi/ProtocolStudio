#pragma once

#include "ProtocolMessage.h"

#include <QFrame>
#include <QHash>

class IProtocolPlugin;
class PluginManager;
class ChannelService;
class SendEditor;
class QLabel;
class QPushButton;
class QSpinBox;
class QTimer;

/**
 * @brief Persistent send workspace for the currently selected channel.
 *
 * The panel keeps the auto-generated field values in memory per channel, so switching
 * channels does not lose the data. A configured interval drives an optional repeating
 * send without reopening any editor dialog.
 *
 * @note GUI-thread widget. It delegates all encoding/transport work to ChannelService.
 */
class SendPanel : public QFrame {
    Q_OBJECT

public:
    SendPanel(PluginManager* plugins, ChannelService* channels, QWidget* parent = nullptr);
    ~SendPanel() override;

    /// Show the editor for a channel. Per-channel values are cached.
    void selectChannel(const ChannelConfig& config);

    /// Leave the panel empty and stop automatic sending.
    void clearChannel();

    QString channelId() const { return m_channelId; }

    void setPayload(const QVariantMap& payload);
    QVariantMap payload() const;

    /// Interval in milliseconds (clamped to the spin box range).
    void setInterval(int milliseconds);
    int interval() const;

    bool isAutoSending() const { return m_autoSending; }

public slots:
    /// Validate and send the current editor values once.
    void sendOnce();

    /// Send immediately, then continue every interval until stopped or an error.
    void startAutoSend();

    /// Stop periodic sending.
    void stopAutoSend();

signals:
    void errorOccurred(const QString& detail);
    void sent(const QString& channelId);

private:
    bool sendPayload(QString* err);
    void saveCurrentState();
    void updateControls();
    void setStatus(const QString& text, bool error = false);
    void onTimer();

    PluginManager* m_plugins = nullptr;
    ChannelService* m_channels = nullptr;

    QLabel* m_protocolLabel = nullptr;
    SendEditor* m_editor = nullptr;
    QSpinBox* m_intervalSpin = nullptr;
    QPushButton* m_sendButton = nullptr;
    QPushButton* m_autoButton = nullptr;
    QLabel* m_status = nullptr;
    QTimer* m_timer = nullptr;

    QString m_channelId;
    QString m_protocolId;
    IProtocolPlugin* m_protocol = nullptr;
    bool m_autoSending = false;

    QHash<QString, QVariantMap> m_payloadCache;
    QHash<QString, int> m_intervalCache;
};
