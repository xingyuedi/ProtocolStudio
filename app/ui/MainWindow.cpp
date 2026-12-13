#include "MainWindow.h"

#include "ChannelService.h"
#include "ConfigManager.h"
#include "ITransportPlugin.h"
#include "LogStore.h"
#include "MessageBus.h"
#include "MessageUtils.h"
#include "ParsedDetailView.h"
#include "PluginManager.h"
#include "ReplayService.h"
#include "SessionManager.h"
#include "ui/AppTheme.h"
#include "ui/ConfigPanel.h"
#include "ui/SendPanel.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
constexpr int kMaxVisibleRows = 5000;
constexpr int kMaxHexBytes = 64;

class ChannelItemDelegate : public QStyledItemDelegate {
public:
    explicit ChannelItemDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option)
        Q_UNUSED(index)
        return QSize(220, 58);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const bool selected = option.state & QStyle::State_Selected;
        const bool hovered = option.state & QStyle::State_MouseOver;
        const QRectF card = QRectF(option.rect).adjusted(2, 2, -2, -2);
        if (selected || hovered) {
            painter->setPen(selected ? QColor(QStringLiteral("#BFDBFE")) : Qt::NoPen);
            painter->setBrush(selected ? QColor(QStringLiteral("#EFF6FF"))
                                       : QColor(QStringLiteral("#F9FAFB")));
            painter->drawRoundedRect(card, 8, 8);
        }

        const bool open = index.data(Qt::UserRole + 2).toBool();
        painter->setPen(Qt::NoPen);
        painter->setBrush(open ? QColor(QStringLiteral("#10B981"))
                               : QColor(QStringLiteral("#9CA3AF")));
        painter->drawEllipse(QPointF(card.left() + 14, card.center().y()), 4, 4);

        QFont nameFont = option.font;
        nameFont.setBold(true);
        nameFont.setPointSize(10);
        painter->setFont(nameFont);
        painter->setPen(QColor(QStringLiteral("#111827")));
        const QString name = index.data(Qt::DisplayRole).toString();
        const QRectF nameRect(card.left() + 28, card.top() + 7, card.width() - 36, 22);
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(nameFont).elidedText(name, Qt::ElideRight,
                                                            static_cast<int>(nameRect.width())));

        QFont subFont = option.font;
        subFont.setPointSize(8);
        painter->setFont(subFont);
        painter->setPen(QColor(QStringLiteral("#6B7280")));
        const QString transport = index.data(Qt::UserRole + 1).toString();
        const QString status = open ? QStringLiteral("已打开") : QStringLiteral("已关闭");
        const QString subtitle = QStringLiteral("%1  ·  %2").arg(transport, status);
        const QRectF subRect(card.left() + 28, card.top() + 29, card.width() - 36, 18);
        painter->drawText(subRect, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(subFont).elidedText(subtitle, Qt::ElideRight,
                                                           static_cast<int>(subRect.width())));
        painter->restore();
    }
};

} // namespace

MainWindow::MainWindow(PluginManager* plugins, MessageBus* bus, ChannelService* channels,
                       LogStore* logStore, ReplayService* replay, ConfigManager* config,
                       QWidget* parent)
    : QMainWindow(parent)
    , m_plugins(plugins)
    , m_bus(bus)
    , m_channels(channels)
    , m_logStore(logStore)
    , m_replay(replay)
    , m_config(config)
{
    setWindowTitle(QStringLiteral("ProtocolStudio 协议调试台"));
    resize(1280, 820);
    m_sessions = new SessionManager(m_channels, this);
    buildUi();
    buildActions();
    buildMenus();
    connectServices();
    refreshChannelList();
    updateStatus();
    loadStartupSession();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("AppRoot"));
    auto* rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(0);

    auto* mainSplitter = new QSplitter(Qt::Horizontal, central);
    mainSplitter->setChildrenCollapsible(false);
    mainSplitter->setHandleWidth(10);

    // ---- Left sidebar: brand, channel list and channel actions ----------------
    auto* sidebar = new QFrame(mainSplitter);
    sidebar->setObjectName(QStringLiteral("Sidebar"));
    sidebar->setMinimumWidth(280);
    sidebar->setMaximumWidth(380);

    auto* sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(16, 16, 16, 16);
    sideLayout->setSpacing(12);

    auto* brandRow = new QHBoxLayout;
    brandRow->setSpacing(10);
    auto* logo = new QLabel(sidebar);
    logo->setPixmap(AppTheme::applicationIcon().pixmap(36, 36));
    logo->setFixedSize(36, 36);
    brandRow->addWidget(logo);
    auto* brandText = new QVBoxLayout;
    brandText->setSpacing(0);
    auto* brandTitle = new QLabel(QStringLiteral("ProtocolStudio"), sidebar);
    brandTitle->setObjectName(QStringLiteral("BrandTitle"));
    auto* brandSubtitle = new QLabel(QStringLiteral("协议收发与调试"), sidebar);
    brandSubtitle->setObjectName(QStringLiteral("BrandSubtitle"));
    brandText->addWidget(brandTitle);
    brandText->addWidget(brandSubtitle);
    brandRow->addLayout(brandText);
    brandRow->addStretch(1);
    sideLayout->addLayout(brandRow);

    auto* sectionRow = new QHBoxLayout;
    sectionRow->setSpacing(8);
    auto* channelsTitle = new QLabel(QStringLiteral("通道"), sidebar);
    channelsTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_channelCountLabel = new QLabel(QStringLiteral("0"), sidebar);
    m_channelCountLabel->setObjectName(QStringLiteral("CountPill"));
    sectionRow->addWidget(channelsTitle);
    sectionRow->addWidget(m_channelCountLabel);
    sectionRow->addStretch(1);
    sideLayout->addLayout(sectionRow);

    m_channelList = new QListWidget(sidebar);
    m_channelList->setObjectName(QStringLiteral("ChannelList"));
    m_channelList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_channelList->setItemDelegate(new ChannelItemDelegate(m_channelList));
    m_channelList->setMouseTracking(true);
    m_channelList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_channelList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideLayout->addWidget(m_channelList, 1);

    m_addAction = new QAction(QStringLiteral("新增"), this);
    m_editAction = new QAction(QStringLiteral("编辑"), this);
    m_openAction = new QAction(QStringLiteral("打开"), this);
    m_closeAction = new QAction(QStringLiteral("关闭"), this);
    m_sendAction = new QAction(QStringLiteral("发送"), this);
    m_removeAction = new QAction(QStringLiteral("删除"), this);

    auto* buttonGrid = new QGridLayout;
    buttonGrid->setHorizontalSpacing(8);
    buttonGrid->setVerticalSpacing(8);
    auto makeSidebarButton = [sidebar](QAction* action) {
        auto* button = new QToolButton(sidebar);
        button->setDefaultAction(action);
        button->setObjectName(QStringLiteral("SidebarButton"));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIconSize(QSize(17, 17));
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setMinimumHeight(35);
        return button;
    };
    buttonGrid->addWidget(makeSidebarButton(m_addAction), 0, 0);
    buttonGrid->addWidget(makeSidebarButton(m_editAction), 0, 1);
    buttonGrid->addWidget(makeSidebarButton(m_openAction), 1, 0);
    buttonGrid->addWidget(makeSidebarButton(m_closeAction), 1, 1);
    buttonGrid->addWidget(makeSidebarButton(m_sendAction), 2, 0);
    buttonGrid->addWidget(makeSidebarButton(m_removeAction), 2, 1);
    sideLayout->addLayout(buttonGrid);

    // ---- Right workspace: log card above, parsed-detail card below ------------
    auto* rightSplitter = new QSplitter(Qt::Vertical, mainSplitter);
    rightSplitter->setChildrenCollapsible(false);
    rightSplitter->setHandleWidth(10);

    auto* logCard = new QFrame(rightSplitter);
    logCard->setObjectName(QStringLiteral("Card"));
    auto* logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(16, 14, 16, 14);
    logLayout->setSpacing(10);

    auto* logHeader = new QHBoxLayout;
    auto* logTitleBox = new QVBoxLayout;
    logTitleBox->setSpacing(1);
    auto* logTitle = new QLabel(QStringLiteral("消息日志"), logCard);
    logTitle->setObjectName(QStringLiteral("SectionTitle"));
    auto* logSubtitle = new QLabel(QStringLiteral("实时收发记录与原始字节"), logCard);
    logSubtitle->setObjectName(QStringLiteral("Hint"));
    logTitleBox->addWidget(logTitle);
    logTitleBox->addWidget(logSubtitle);
    logHeader->addLayout(logTitleBox);
    logHeader->addStretch(1);

    auto* primarySend = new QToolButton(logCard);
    primarySend->setDefaultAction(m_sendAction);
    primarySend->setObjectName(QStringLiteral("PrimaryButton"));
    primarySend->setToolButtonStyle(Qt::ToolButtonTextOnly);
    primarySend->setMinimumHeight(36);
    logHeader->addWidget(primarySend);
    logLayout->addLayout(logHeader);

    m_logTable = new QTableWidget(logCard);
    m_logTable->setObjectName(QStringLiteral("LogTable"));
    m_logTable->setColumnCount(5);
    m_logTable->setHorizontalHeaderLabels({QStringLiteral("时间"), QStringLiteral("方向"),
                                           QStringLiteral("通道"), QStringLiteral("摘要"),
                                           QStringLiteral("原始数据（hex）")});
    m_logTable->verticalHeader()->setVisible(false);
    m_logTable->verticalHeader()->setDefaultSectionSize(30);
    m_logTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_logTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_logTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_logTable->setAlternatingRowColors(true);
    m_logTable->setShowGrid(false);
    m_logTable->setFrameShape(QFrame::NoFrame);
    m_logTable->horizontalHeader()->setHighlightSections(false);
    m_logTable->horizontalHeader()->setFixedHeight(38);
    m_logTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_logTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_logTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_logTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    m_logTable->horizontalHeader()->resizeSection(3, 260);
    m_logTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Fixed);
    m_logTable->horizontalHeader()->resizeSection(4, 150);
    logLayout->addWidget(m_logTable, 1);

    auto* detailCard = new QFrame(rightSplitter);
    detailCard->setObjectName(QStringLiteral("Card"));
    auto* detailLayout = new QVBoxLayout(detailCard);
    detailLayout->setContentsMargins(16, 14, 16, 14);
    detailLayout->setSpacing(8);
    auto* detailTitle = new QLabel(QStringLiteral("解析详情"), detailCard);
    detailTitle->setObjectName(QStringLiteral("SectionTitle"));
    detailLayout->addWidget(detailTitle);
    m_detail = new ParsedDetailView(detailCard);
    detailLayout->addWidget(m_detail, 1);

    rightSplitter->addWidget(logCard);
    rightSplitter->addWidget(detailCard);
    rightSplitter->setStretchFactor(0, 3);
    rightSplitter->setStretchFactor(1, 2);

    mainSplitter->addWidget(sidebar);
    mainSplitter->addWidget(rightSplitter);
    m_sendPanel = new SendPanel(m_plugins, m_channels, mainSplitter);
    mainSplitter->addWidget(m_sendPanel);
    mainSplitter->setStretchFactor(0, 0);
    mainSplitter->setStretchFactor(1, 1);
    mainSplitter->setStretchFactor(2, 0);

    rootLayout->addWidget(mainSplitter);
    setCentralWidget(central);

    m_pluginStatus = new QLabel(this);
    m_pluginStatus->setObjectName(QStringLiteral("StatusPill"));
    m_logStatus = new QLabel(this);
    m_logStatus->setObjectName(QStringLiteral("StatusPill"));
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addPermanentWidget(m_pluginStatus);
    statusBar()->addPermanentWidget(m_logStatus);

    connect(m_channelList, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem*, QListWidgetItem*) {
                updateActionStates();
                updateSendPanel();
                onSelectionChanged();
            });
    connect(m_logTable, &QTableWidget::itemSelectionChanged, this,
            &MainWindow::onSelectionChanged);
    connect(m_sendPanel, &SendPanel::errorOccurred, this, [this](const QString& detail) {
        statusBar()->showMessage(detail, 5000);
    });
}

void MainWindow::buildActions()
{
    m_addAction->setShortcut(QKeySequence::New);
    m_editAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    m_sendAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    m_openAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
    m_closeAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));

    const QColor accent(QStringLiteral("#2563EB"));
    const QColor normal(QStringLiteral("#4B5563"));
    const QColor danger(QStringLiteral("#DC2626"));
    m_addAction->setIcon(AppTheme::actionIcon(AppTheme::Icon::Add, accent));
    m_editAction->setIcon(AppTheme::actionIcon(AppTheme::Icon::Edit, normal));
    m_openAction->setIcon(AppTheme::actionIcon(AppTheme::Icon::Open, QColor(QStringLiteral("#059669"))));
    m_closeAction->setIcon(AppTheme::actionIcon(AppTheme::Icon::Close, normal));
    m_sendAction->setIcon(AppTheme::actionIcon(AppTheme::Icon::Send, accent));
    m_removeAction->setIcon(AppTheme::actionIcon(AppTheme::Icon::Delete, danger));

    connect(m_addAction, &QAction::triggered, this, &MainWindow::addChannel);
    connect(m_editAction, &QAction::triggered, this, &MainWindow::editChannel);
    connect(m_sendAction, &QAction::triggered, this, &MainWindow::sendMessage);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openChannel);
    connect(m_closeAction, &QAction::triggered, this, &MainWindow::closeChannel);
    connect(m_removeAction, &QAction::triggered, this, &MainWindow::removeChannel);
}

void MainWindow::buildMenus()
{
    auto* fileMenu = menuBar()->addMenu(QStringLiteral("文件(&F)"));
    auto* loadAction = fileMenu->addAction(QStringLiteral("加载会话..."));
    auto* saveAction = fileMenu->addAction(QStringLiteral("保存会话..."));
    fileMenu->addSeparator();
    auto* exportCsvAction = fileMenu->addAction(QStringLiteral("导出日志为 CSV..."));
    auto* exportHexAction = fileMenu->addAction(QStringLiteral("导出日志为 Hex..."));
    fileMenu->addSeparator();
    auto* quitAction = fileMenu->addAction(QStringLiteral("退出"));
    quitAction->setShortcut(QKeySequence::Quit);

    auto* channelMenu = menuBar()->addMenu(QStringLiteral("通道(&C)"));
    channelMenu->addAction(m_addAction);
    channelMenu->addAction(m_editAction);
    channelMenu->addAction(m_sendAction);
    channelMenu->addSeparator();
    channelMenu->addAction(m_openAction);
    channelMenu->addAction(m_closeAction);
    channelMenu->addSeparator();
    channelMenu->addAction(m_removeAction);

    auto* toolsMenu = menuBar()->addMenu(QStringLiteral("工具(&T)"));
    auto* replayAction = toolsMenu->addAction(QStringLiteral("回放日志文件..."));
    toolsMenu->addSeparator();
    auto* pluginErrorsAction = toolsMenu->addAction(QStringLiteral("插件错误..."));

    auto* helpMenu = menuBar()->addMenu(QStringLiteral("帮助(&H)"));
    auto* aboutAction = helpMenu->addAction(QStringLiteral("关于 ProtocolStudio"));

    connect(loadAction, &QAction::triggered, this, &MainWindow::loadSession);
    connect(saveAction, &QAction::triggered, this, &MainWindow::saveSession);
    connect(exportCsvAction, &QAction::triggered, this, &MainWindow::exportCsv);
    connect(exportHexAction, &QAction::triggered, this, &MainWindow::exportHex);
    connect(replayAction, &QAction::triggered, this, &MainWindow::replayFile);
    connect(pluginErrorsAction, &QAction::triggered, this,
            &MainWindow::showPluginErrorsDialog);
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);
}

void MainWindow::connectServices()
{
    if (m_bus) {
        connect(m_bus, &MessageBus::messagePublished, this, &MainWindow::onMessage,
                Qt::QueuedConnection);
    }
    if (m_channels) {
        connect(m_channels, &ChannelService::channelAdded, this, &MainWindow::onChannelAdded,
                Qt::QueuedConnection);
        connect(m_channels, &ChannelService::channelRemoved, this,
                &MainWindow::onChannelRemoved, Qt::QueuedConnection);
        connect(m_channels, &ChannelService::channelStateChanged, this,
                &MainWindow::onChannelStateChanged, Qt::QueuedConnection);
        connect(m_channels, &ChannelService::errorOccurred, this,
                [this](const QString& channelId, const QString& detail) {
                    statusBar()->showMessage(
                        QStringLiteral("%1：%2").arg(channelId, detail), 5000);
                }, Qt::QueuedConnection);
    }
    if (m_replay) {
        connect(m_replay, &ReplayService::started, this, [this](int total) {
            statusBar()->showMessage(QStringLiteral("正在回放 %1 条消息...").arg(total));
        });
        connect(m_replay, &ReplayService::finished, this, [this] {
            statusBar()->showMessage(QStringLiteral("回放完成"), 4000);
        });
    }
}

void MainWindow::loadStartupSession()
{
    const QString path = defaultSessionPath();
    if (!QFileInfo::exists(path)) {
        return;
    }
    Session session;
    QString err;
    if (!SessionManager::loadFile(path, &session, &err)) {
        statusBar()->showMessage(QStringLiteral("会话加载失败：%1").arg(err), 8000);
        return;
    }
    QStringList errors;
    m_sessions->apply(session.channels, &errors);
    refreshChannelList();
    if (!errors.isEmpty()) {
        statusBar()->showMessage(
            QStringLiteral("会话已恢复，但存在 %1 个问题").arg(errors.size()), 8000);
    }
}

void MainWindow::showPluginErrors(const QStringList& errors)
{
    m_pluginErrors = errors;
    updateStatus();
    if (!errors.isEmpty()) {
        statusBar()->showMessage(
            QStringLiteral("%1 个插件加载失败；请查看“工具 > 插件错误”")
                .arg(errors.size()),
            10000);
    }
}

void MainWindow::refreshChannelList()
{
    if (!m_channels) {
        return;
    }
    const QString selected = selectedChannelId();
    const QSignalBlocker blocker(m_channelList);
    m_channelList->clear();
    for (const ChannelConfig& config : m_channels->channels()) {
        QString transportName = config.transportPluginId;
        if (m_plugins) {
            if (ITransportPlugin* transport = m_plugins->transport(config.transportPluginId)) {
                transportName = transport->displayName();
            }
        }
        auto* item = new QListWidgetItem(config.displayName(), m_channelList);
        item->setData(Qt::UserRole, config.channelId);
        item->setData(Qt::UserRole + 1, transportName);
        item->setData(Qt::UserRole + 2, m_channels->isChannelOpen(config.channelId));
        item->setToolTip(QStringLiteral("传输：%1\n协议：%2")
                             .arg(config.transportPluginId, config.protocolPluginId));
    }
    if (m_channelCountLabel) {
        m_channelCountLabel->setText(QString::number(m_channels->channelCount()));
    }
    if (!selected.isEmpty()) {
        if (QListWidgetItem* item = findChannelItem(selected)) {
            m_channelList->setCurrentItem(item);
        }
    } else if (m_channelList->count() > 0) {
        m_channelList->setCurrentRow(0);
    }
    updateActionStates();
    updateSendPanel();
}

void MainWindow::updateSendPanel()
{
    if (!m_sendPanel) {
        return;
    }
    const QString id = selectedChannelId();
    if (id.isEmpty()) {
        m_sendPanel->clearChannel();
        return;
    }
    ChannelConfig config;
    if (m_channels && m_channels->channelConfig(id, &config)) {
        m_sendPanel->selectChannel(config);
    } else {
        m_sendPanel->clearChannel();
    }
}

void MainWindow::updateActionStates()
{
    const QString id = selectedChannelId();
    const bool hasChannel = !id.isEmpty();
    const bool open = hasChannel && m_channels && m_channels->isChannelOpen(id);
    if (m_editAction) m_editAction->setEnabled(hasChannel);
    if (m_sendAction) m_sendAction->setEnabled(hasChannel);
    if (m_removeAction) m_removeAction->setEnabled(hasChannel);
    if (m_openAction) m_openAction->setEnabled(hasChannel && !open);
    if (m_closeAction) m_closeAction->setEnabled(hasChannel && open);
}

void MainWindow::updateStatus()
{
    if (m_pluginStatus && m_plugins) {
        QString text = QStringLiteral("插件：%1 个传输 / %2 个协议")
                           .arg(m_plugins->transports().size())
                           .arg(m_plugins->protocols().size());
        if (!m_pluginErrors.isEmpty()) {
            text += QStringLiteral("  （%1 个错误）").arg(m_pluginErrors.size());
            m_pluginStatus->setStyleSheet(QStringLiteral("color: #b71c1c;"));
            m_pluginStatus->setToolTip(m_pluginErrors.join(QLatin1Char('\n')));
        } else {
            m_pluginStatus->setStyleSheet(QString());
            m_pluginStatus->setToolTip(QString());
        }
        m_pluginStatus->setText(text);
    }
    if (m_logStatus) {
        m_logStatus->setText(QStringLiteral("日志：%1 条消息")
                                 .arg(m_logStore ? m_logStore->count() : 0));
    }
}

void MainWindow::onMessage(const ProtocolMessage& message)
{
    appendLogRow(message);
    ++m_messageCount;
    updateStatus();
}

void MainWindow::appendLogRow(const ProtocolMessage& message)
{
    const bool atBottom = m_logTable->verticalScrollBar()->value()
        >= m_logTable->verticalScrollBar()->maximum() - 2;

    const int row = m_logTable->rowCount();
    m_logTable->insertRow(row);

    auto* timeItem = new QTableWidgetItem(MessageUtils::formatTimestamp(message.timestamp));
    timeItem->setData(Qt::UserRole, QVariant::fromValue(message));
    timeItem->setForeground(QColor(QStringLiteral("#6B7280")));
    m_logTable->setItem(row, 0, timeItem);

    auto* directionItem = new QTableWidgetItem(
        MessageUtils::directionDisplayName(message.direction));
    directionItem->setForeground(message.direction == Direction::Outbound
                                     ? QColor(QStringLiteral("#2563EB"))
                                     : QColor(QStringLiteral("#059669")));
    QFont directionFont = directionItem->font();
    directionFont.setBold(true);
    directionItem->setFont(directionFont);
    m_logTable->setItem(row, 1, directionItem);
    m_logTable->setItem(row, 2, new QTableWidgetItem(message.channelId));
    m_logTable->setItem(row, 3, new QTableWidgetItem(MessageUtils::summary(message)));

    auto* rawItem = new QTableWidgetItem(
        MessageUtils::bytesToHex(message.raw, true, kMaxHexBytes));
    QFont monoFont(QStringLiteral("Cascadia Mono"));
    monoFont.setStyleHint(QFont::Monospace);
    monoFont.setPointSize(9);
    rawItem->setFont(monoFont);
    rawItem->setForeground(QColor(QStringLiteral("#4B5563")));
    m_logTable->setItem(row, 4, rawItem);

    if (!message.valid) {
        for (int column = 0; column < 5; ++column) {
            if (QTableWidgetItem* item = m_logTable->item(row, column)) {
                item->setForeground(QColor(QStringLiteral("#DC2626")));
            }
        }
    }
    if (message.replay) {
        timeItem->setToolTip(QStringLiteral("回放消息"));
    }

    if (m_logTable->rowCount() > kMaxVisibleRows) {
        m_logTable->removeRow(0);
    }
    if (atBottom) {
        m_logTable->scrollToBottom();
    }
    updateStatus();
}

void MainWindow::onChannelAdded(const QString& channelId)
{
    refreshChannelList();
    if (QListWidgetItem* item = findChannelItem(channelId)) {
        m_channelList->setCurrentItem(item);
    }
    updateActionStates();
    updateStatus();
}

void MainWindow::onChannelRemoved(const QString& channelId)
{
    if (m_sendPanel && m_sendPanel->channelId() == channelId) {
        m_sendPanel->clearChannel();
    }
    if (selectedChannelId().isEmpty()) {
        m_detail->clear();
    }
    refreshChannelList();
    updateActionStates();
    updateStatus();
}

void MainWindow::onChannelStateChanged(const QString& channelId, bool open,
                                       const QString& detail)
{
    if (!open && m_sendPanel && m_sendPanel->channelId() == channelId) {
        m_sendPanel->stopAutoSend();
    }
    if (QListWidgetItem* item = findChannelItem(channelId)) {
        item->setData(Qt::UserRole + 2, open);
        m_channelList->viewport()->update();
    }
    updateActionStates();
    if (!detail.isEmpty() && detail != QStringLiteral("已打开")
        && detail != QStringLiteral("已关闭") && detail != QStringLiteral("连接中")
        && detail != QStringLiteral("打开中") && detail != QStringLiteral("已连接")) {
        statusBar()->showMessage(QStringLiteral("%1：%2").arg(channelId, detail), 5000);
    }
}

void MainWindow::onSelectionChanged()
{
    const int row = m_logTable->currentRow();
    if (row < 0 || row >= m_logTable->rowCount()) {
        m_detail->clear();
        return;
    }
    const QTableWidgetItem* item = m_logTable->item(row, 0);
    if (!item) {
        m_detail->clear();
        return;
    }
    m_detail->setMessage(item->data(Qt::UserRole).value<ProtocolMessage>());
}

void MainWindow::addChannel()
{
    int serial = 1;
    QString id;
    do {
        id = QStringLiteral("channel_%1").arg(serial++);
    } while (m_channels && m_channels->channelConfig(id, nullptr));

    ChannelConfig initial;
    initial.channelId = id;
    initial.name = QStringLiteral("通道 %1").arg(serial - 1);
    initial.enabled = true;
    initial.autoOpen = true;

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("新增通道"));
    dialog.resize(680, 560);
    auto* layout = new QVBoxLayout(&dialog);
    auto* panel = new ConfigPanel(m_plugins, &dialog);
    panel->refreshPlugins();
    panel->setConfig(initial);
    layout->addWidget(panel, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        QString err;
        if (!panel->validate(&err)) {
            QMessageBox::warning(&dialog, QStringLiteral("通道无效"), err);
            return;
        }
        const ChannelConfig candidate = panel->config();
        if (m_channels && m_channels->channelConfig(candidate.channelId, nullptr)) {
            QMessageBox::warning(&dialog, QStringLiteral("通道重复"),
                                 QStringLiteral("通道 ID“%1”已存在。")
                                     .arg(candidate.channelId));
            return;
        }
        dialog.accept();
    });

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const ChannelConfig config = panel->config();
    QString err;
    if (!m_channels->addChannel(config, &err)) {
        reportError(QStringLiteral("新增通道失败"), err);
        return;
    }
    if (config.autoOpen && !m_channels->openChannel(config.channelId, &err)) {
        reportError(QStringLiteral("打开通道失败"), err);
    }
    if (QListWidgetItem* item = findChannelItem(config.channelId)) {
        m_channelList->setCurrentItem(item);
    }
}

void MainWindow::editChannel()
{
    const QString id = selectedChannelId();
    if (id.isEmpty()) {
        return;
    }
    ChannelConfig current;
    if (!m_channels->channelConfig(id, &current)) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("编辑通道"));
    dialog.resize(680, 560);
    auto* layout = new QVBoxLayout(&dialog);
    auto* panel = new ConfigPanel(m_plugins, &dialog);
    panel->refreshPlugins();
    panel->setConfig(current);
    panel->setChannelIdEditable(false);
    layout->addWidget(panel, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        QString err;
        if (!panel->validate(&err)) {
            QMessageBox::warning(&dialog, QStringLiteral("通道无效"), err);
            return;
        }
        dialog.accept();
    });

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const ChannelConfig updated = panel->config();
    const bool wasOpen = m_channels->isChannelOpen(id);
    QString err;
    if (!m_channels->removeChannel(id, &err)) {
        reportError(QStringLiteral("编辑通道失败"), err);
        return;
    }
    if (!m_channels->addChannel(updated, &err)) {
        QString restoreError;
        m_channels->addChannel(current, &restoreError);
        reportError(QStringLiteral("编辑通道失败"), err);
        return;
    }
    if (wasOpen && !m_channels->openChannel(id, &err)) {
        reportError(QStringLiteral("重新打开通道失败"), err);
    }
}

void MainWindow::removeChannel()
{
    const QString id = selectedChannelId();
    if (id.isEmpty()) {
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除通道"),
        QStringLiteral("确定删除通道“%1”吗？").arg(id),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    QString err;
    if (!m_channels->removeChannel(id, &err)) {
        reportError(QStringLiteral("删除通道失败"), err);
    }
}

void MainWindow::openChannel()
{
    const QString id = selectedChannelId();
    if (id.isEmpty()) {
        return;
    }
    QString err;
    if (!m_channels->openChannel(id, &err)) {
        reportError(QStringLiteral("打开通道失败"), err);
    }
}

void MainWindow::closeChannel()
{
    const QString id = selectedChannelId();
    if (id.isEmpty()) {
        return;
    }
    QString err;
    if (!m_channels->closeChannel(id, &err)) {
        reportError(QStringLiteral("关闭通道失败"), err);
    }
}

void MainWindow::sendMessage()
{
    if (m_sendPanel) {
        m_sendPanel->sendOnce();
    }
}

QString MainWindow::selectedChannelId() const
{
    if (!m_channelList) {
        return {};
    }
    const QListWidgetItem* item = m_channelList->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

QListWidgetItem* MainWindow::findChannelItem(const QString& channelId) const
{
    for (int i = 0; i < m_channelList->count(); ++i) {
        QListWidgetItem* item = m_channelList->item(i);
        if (item && item->data(Qt::UserRole).toString() == channelId) {
            return item;
        }
    }
    return nullptr;
}

QString MainWindow::defaultSessionPath() const
{
    const QString configured = m_config ? m_config->sessionPath() : QString();
    if (!configured.isEmpty()) {
        return resolvePath(configured);
    }
    return QCoreApplication::applicationDirPath()
        + QStringLiteral("/config/sessions/default.json");
}

QString MainWindow::resolvePath(const QString& path) const
{
    if (path.isEmpty()) {
        return path;
    }
    if (QFileInfo(path).isAbsolute()) {
        return path;
    }
    return QCoreApplication::applicationDirPath() + QLatin1Char('/') + path;
}

void MainWindow::saveSession()
{
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存会话"), defaultSessionPath(),
        QStringLiteral("会话 JSON (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!m_sessions->saveCurrent(path, QStringLiteral("default"), &err)) {
        reportError(QStringLiteral("保存会话失败"), err);
        return;
    }
    if (m_config) {
        const QString appDir = QCoreApplication::applicationDirPath();
        QString stored = path;
        if (QDir(appDir).exists()) {
            const QString relative = QDir(appDir).relativeFilePath(path);
            if (!relative.startsWith(QStringLiteral(".."))) {
                stored = relative;
            }
        }
        m_config->setSessionPath(stored);
        m_config->save(nullptr);
    }
    statusBar()->showMessage(QStringLiteral("会话已保存到 %1").arg(path), 5000);
}

void MainWindow::loadSession()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("加载会话"), defaultSessionPath(),
        QStringLiteral("会话 JSON (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    Session session;
    QString err;
    if (!SessionManager::loadFile(path, &session, &err)) {
        reportError(QStringLiteral("加载会话失败"), err);
        return;
    }
    QStringList errors;
    m_sessions->apply(session.channels, &errors);
    refreshChannelList();
    if (!errors.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("会话恢复时出现错误"),
                             errors.join(QLatin1Char('\n')));
    }
    statusBar()->showMessage(
        QStringLiteral("已加载 %1 个通道").arg(session.channels.size()), 5000);
}

void MainWindow::exportCsv()
{
    if (!m_logStore) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出 CSV"), QStringLiteral("protocolstudio-log.csv"),
        QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!m_logStore->exportCsv(path, LogFilter{}, &err)) {
        reportError(QStringLiteral("导出失败"), err);
        return;
    }
    statusBar()->showMessage(QStringLiteral("已导出 %1 条消息到 %2")
                                .arg(m_logStore->count())
                                .arg(path), 5000);
}

void MainWindow::exportHex()
{
    if (!m_logStore) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出 Hex"), QStringLiteral("protocolstudio-log.txt"),
        QStringLiteral("文本文件 (*.txt)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!m_logStore->exportHex(path, LogFilter{}, &err)) {
        reportError(QStringLiteral("导出失败"), err);
        return;
    }
    statusBar()->showMessage(QStringLiteral("已导出 %1 条消息到 %2")
                                .arg(m_logStore->count())
                                .arg(path), 5000);
}

void MainWindow::replayFile()
{
    if (!m_replay) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("回放日志"), QString(),
        QStringLiteral("回放 JSON (*.json);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    bool ok = false;
    const int interval = QInputDialog::getInt(
        this, QStringLiteral("回放间隔"),
        QStringLiteral("消息间隔（毫秒，0 表示立即）："), 30, 0, 10000, 10, &ok);
    if (!ok) {
        return;
    }
    QString err;
    if (!m_replay->startFromFile(path, interval, &err)) {
        reportError(QStringLiteral("回放失败"), err);
    }
}

void MainWindow::showPluginErrorsDialog()
{
    if (m_pluginErrors.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("插件错误"),
                                 QStringLiteral("没有插件加载错误。"));
        return;
    }
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("插件错误"));
    box.setIcon(QMessageBox::Warning);
    box.setText(QStringLiteral("%1 个插件加载失败：").arg(m_pluginErrors.size()));
    box.setDetailedText(m_pluginErrors.join(QLatin1Char('\n')));
    box.exec();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("关于 ProtocolStudio"),
        QStringLiteral("<h3>ProtocolStudio</h3>"
                       "<p>Qt 6 插件化协议收发与可视化工具。</p>"
                       "<p>版本 %1</p>").arg(QStringLiteral(PROTOCOLSTUDIO_VERSION)));
}

void MainWindow::reportError(const QString& title, const QString& detail)
{
    QMessageBox::warning(this, title, detail.isEmpty() ? QStringLiteral("未知错误") : detail);
}
