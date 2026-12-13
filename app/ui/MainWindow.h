#pragma once

#include "ProtocolMessage.h"

#include <QMainWindow>
#include <QStringList>

class ChannelService;
class ConfigManager;
class LogStore;
class MessageBus;
class ParsedDetailView;
class PluginManager;
class ReplayService;
class SessionManager;
class SendPanel;
class QAction;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QTableWidget;

/**
 * @brief Main application window: channel list, live log table and parsed detail view.
 *
 * The window only talks to framework services. It never depends on a concrete plugin
 * type, and all MessageBus/ChannelService notifications arrive through explicitly queued
 * connections.
 *
 * @note GUI-thread object.
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(PluginManager* plugins, MessageBus* bus, ChannelService* channels,
               LogStore* logStore, ReplayService* replay, ConfigManager* config,
               QWidget* parent = nullptr);
    ~MainWindow() override;

    /// Record startup plugin errors and show their count in the status bar.
    void showPluginErrors(const QStringList& errors);

private slots:
    void onMessage(const ProtocolMessage& message);
    void onChannelAdded(const QString& channelId);
    void onChannelRemoved(const QString& channelId);
    void onChannelStateChanged(const QString& channelId, bool open, const QString& detail);
    void onSelectionChanged();
    void addChannel();
    void editChannel();
    void removeChannel();
    void openChannel();
    void closeChannel();
    void sendMessage();
    void saveSession();
    void loadSession();
    void exportCsv();
    void exportHex();
    void replayFile();
    void showPluginErrorsDialog();
    void showAbout();

private:
    void buildUi();
    void buildActions();
    void buildMenus();
    void connectServices();
    void loadStartupSession();
    void refreshChannelList();
    void updateSendPanel();
    void updateActionStates();
    void updateStatus();
    void appendLogRow(const ProtocolMessage& message);
    QString selectedChannelId() const;
    QListWidgetItem* findChannelItem(const QString& channelId) const;
    QString defaultSessionPath() const;
    QString resolvePath(const QString& path) const;
    void reportError(const QString& title, const QString& detail);

    PluginManager* m_plugins = nullptr;
    MessageBus* m_bus = nullptr;
    ChannelService* m_channels = nullptr;
    LogStore* m_logStore = nullptr;
    ReplayService* m_replay = nullptr;
    ConfigManager* m_config = nullptr;
    SessionManager* m_sessions = nullptr;

    QListWidget* m_channelList = nullptr;
    QTableWidget* m_logTable = nullptr;
    ParsedDetailView* m_detail = nullptr;
    SendPanel* m_sendPanel = nullptr;
    QLabel* m_channelCountLabel = nullptr;
    QLabel* m_pluginStatus = nullptr;
    QLabel* m_logStatus = nullptr;

    QAction* m_addAction = nullptr;
    QAction* m_editAction = nullptr;
    QAction* m_sendAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_closeAction = nullptr;
    QAction* m_removeAction = nullptr;

    QStringList m_pluginErrors;
    qint64 m_messageCount = 0;
};
