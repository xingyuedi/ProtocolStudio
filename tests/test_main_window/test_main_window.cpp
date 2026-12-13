#include "core/ChannelService.h"
#include "core/ConfigManager.h"
#include "core/LogStore.h"
#include "core/MessageBus.h"
#include "core/PluginManager.h"
#include "core/ReplayService.h"
#include "ui/AppTheme.h"
#include "ui/MainWindow.h"
#include "ui/SendPanel.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QTranslator>
#include <QtTest>

class TestMainWindow : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void startupSessionBuildsChannels();
    void sendingFromUiPipelineShowsMessages();
    void standardDialogButtonsAreChinese();
    void captureMainWindowForDocs();
};

void TestMainWindow::initTestCase()
{
    // The GUI test needs the deployed Qt platform plugin, which is copied next to the
    // executable by windeployqt.
    QVERIFY(QCoreApplication::applicationDirPath().size() > 0);
}

void TestMainWindow::startupSessionBuildsChannels()
{
    PluginManager plugins;
    QStringList pluginErrors;
    QVERIFY2(plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &pluginErrors),
             qPrintable(pluginErrors.join(QLatin1Char('\n'))));

    MessageBus bus;
    ChannelService channels(&plugins, &bus);
    LogStore logStore;
    QObject::connect(&bus, &MessageBus::messagePublished, &logStore, &LogStore::append,
                     Qt::QueuedConnection);
    ReplayService replay(&bus);

    ConfigManager config;
    QString err;
    QVERIFY2(config.load(QCoreApplication::applicationDirPath()
                             + QStringLiteral("/config/app.json"), &err),
             qPrintable(err));

    MainWindow window(&plugins, &bus, &channels, &logStore, &replay, &config);
    QTRY_COMPARE_WITH_TIMEOUT(channels.channelCount(), 2, 3000);
    QVERIFY(channels.channelConfig(QStringLiteral("echo_demo"), nullptr));

    auto* list = window.findChild<QListWidget*>();
    QVERIFY(list);
    QTRY_COMPARE_WITH_TIMEOUT(list->count(), 2, 3000);

    window.show();
    QTest::qWait(100);
    const QList<QToolButton*> buttons = window.findChildren<QToolButton*>();
    int actionButtons = 0;
    for (QToolButton* button : buttons) {
        if (button->text().isEmpty()) {
            continue; // QMenuBar's internal extension button
        }
        ++actionButtons;
        QVERIFY2(button->isVisible(), qPrintable(button->text()));
        QVERIFY2(button->width() > 0 && button->height() > 0, qPrintable(button->text()));
    }
    QVERIFY(actionButtons >= 6);
}

void TestMainWindow::sendingFromUiPipelineShowsMessages()
{
    PluginManager plugins;
    QStringList pluginErrors;
    QVERIFY(plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &pluginErrors));

    MessageBus bus;
    ChannelService channels(&plugins, &bus);
    LogStore logStore;
    QObject::connect(&bus, &MessageBus::messagePublished, &logStore, &LogStore::append,
                     Qt::QueuedConnection);
    ReplayService replay(&bus);

    ConfigManager config;
    QString err;
    QVERIFY(config.load(QCoreApplication::applicationDirPath()
                            + QStringLiteral("/config/app.json"), &err));

    MainWindow window(&plugins, &bus, &channels, &logStore, &replay, &config);
    QTRY_COMPARE_WITH_TIMEOUT(channels.channelCount(), 2, 3000);
    window.resize(1280, 760);
    window.show();
    QTest::qWait(150);

    auto* table = window.findChild<QTableWidget*>();
    QVERIFY(table);
    QCOMPARE(table->columnCount(), 5);
    QVERIFY(table->horizontalHeaderItem(4));
    QCOMPARE(table->horizontalHeaderItem(4)->text(), QStringLiteral("原始数据（hex）"));
    QVERIFY(table->columnWidth(4) >= 50);
    QVERIFY(!table->isColumnHidden(4));
    const int before = table->rowCount();

    QVERIFY2(channels.send(QStringLiteral("echo_demo"),
                           {{QStringLiteral("text"), QStringLiteral("ui-test")}}, &err),
             qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(logStore.count() >= 2, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(table->rowCount() >= before + 2, 3000);

    bool sawInbound = false;
    bool sawOutbound = false;
    for (const ProtocolMessage& message : logStore.messages()) {
        if (!message.raw.contains("ui-test")) {
            continue;
        }
        sawInbound = sawInbound || message.direction == Direction::Inbound;
        sawOutbound = sawOutbound || message.direction == Direction::Outbound;
    }
    QVERIFY(sawInbound);
    QVERIFY(sawOutbound);
}

void TestMainWindow::standardDialogButtonsAreChinese()
{
    QTranslator translator;
    const QString translations = QCoreApplication::applicationDirPath()
        + QStringLiteral("/translations");
    const bool loaded = translator.load(
        QLocale(QLocale::Chinese, QLocale::China), QStringLiteral("qt"),
        QStringLiteral("_"), translations);
    QVERIFY2(loaded, qPrintable(translations));
    qApp->installTranslator(&translator);

    QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QCOMPARE(box.button(QDialogButtonBox::Ok)->text(), QStringLiteral("确定"));
    QCOMPARE(box.button(QDialogButtonBox::Cancel)->text(), QStringLiteral("取消"));

    qApp->removeTranslator(&translator);
}

void TestMainWindow::captureMainWindowForDocs()
{
    if (!qEnvironmentVariableIsSet("PS_CAPTURE_MAIN_WINDOW")) {
        QSKIP("Set PS_CAPTURE_MAIN_WINDOW=1 to regenerate the documentation screenshot");
    }
    AppTheme::apply(*qApp);
    QTranslator translator;
    if (translator.load(QLocale(QLocale::Chinese, QLocale::China), QStringLiteral("qt"),
                        QStringLiteral("_"),
                        QCoreApplication::applicationDirPath()
                            + QStringLiteral("/translations"))) {
        qApp->installTranslator(&translator);
    }

    PluginManager plugins;
    QStringList pluginErrors;
    QVERIFY2(plugins.loadAll(QStringLiteral(PS_PLUGIN_DIR), &pluginErrors),
             qPrintable(pluginErrors.join(QLatin1Char('\n'))));
    MessageBus bus;
    ChannelService channels(&plugins, &bus);
    LogStore logStore;
    QObject::connect(&bus, &MessageBus::messagePublished, &logStore, &LogStore::append,
                     Qt::QueuedConnection);
    ReplayService replay(&bus);
    ConfigManager config;
    QString err;
    QVERIFY2(config.load(QCoreApplication::applicationDirPath()
                             + QStringLiteral("/config/app.json"), &err),
             qPrintable(err));
    MainWindow window(&plugins, &bus, &channels, &logStore, &replay, &config);
    QTRY_COMPARE_WITH_TIMEOUT(channels.channelCount(), 2, 3000);
    window.resize(1440, 900);
    window.show();
    QTest::qWait(200);

    if (auto* sendPanel = window.findChild<SendPanel*>()) {
        sendPanel->setPayload({{QStringLiteral("deviceId"), 1},
                               {QStringLiteral("temperature"), 25.0},
                               {QStringLiteral("status"), 1},
                               {QStringLiteral("enabled"), true},
                               {QStringLiteral("mode"), 3},
                               {QStringLiteral("alarm"), true}});
    }
    QVERIFY2(channels.send(QStringLiteral("sensor_demo"),
                           {{QStringLiteral("deviceId"), 1},
                            {QStringLiteral("temperature"), 25.0},
                            {QStringLiteral("status"), 1},
                            {QStringLiteral("enabled"), true},
                            {QStringLiteral("mode"), 3},
                            {QStringLiteral("alarm"), true}},
                           &err),
             qPrintable(err));
    QTest::qWait(250);
    if (auto* table = window.findChild<QTableWidget*>()) {
        if (table->rowCount() > 0) {
            table->selectRow(0);
        }
    }
    QTest::qWait(150);
    QVERIFY(window.grab().save(QStringLiteral(PS_SOURCE_DIR "/docs/images/界面截图.png")));
}

QTEST_MAIN(TestMainWindow)
#include "test_main_window.moc"
