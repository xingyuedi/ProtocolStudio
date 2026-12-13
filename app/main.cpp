#include "core/ChannelService.h"
#include "core/ConfigManager.h"
#include "core/LogStore.h"
#include "core/MessageBus.h"
#include "core/PluginManager.h"
#include "core/ReplayService.h"
#include "ui/AppTheme.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

#include <cstdio>

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ProtocolStudio"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PROTOCOLSTUDIO_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("ProtocolStudio"));
    AppTheme::apply(application);

    const QString appDir = QCoreApplication::applicationDirPath();

    // Load Qt's Chinese translations so standard dialog buttons and file dialogs are
    // localized as well as the application's own strings.
    QTranslator qtTranslator;
    const QLocale chineseLocale(QLocale::Chinese, QLocale::China);
    const QStringList translationPaths{
        QLibraryInfo::path(QLibraryInfo::TranslationsPath),
        appDir + QStringLiteral("/translations"),
    };
    for (const QString& translationPath : translationPaths) {
        bool loaded = false;
        for (const QString& catalog : {QStringLiteral("qtbase"), QStringLiteral("qt")}) {
            if (qtTranslator.load(chineseLocale, catalog, QStringLiteral("_"), translationPath)) {
                loaded = true;
                break;
            }
        }
        if (loaded) {
            application.installTranslator(&qtTranslator);
            break;
        }
    }

    const QString configPath = appDir + QStringLiteral("/config/app.json");

    ConfigManager config;
    QString configError;
    if (!config.load(configPath, &configError)) {
        std::fprintf(stderr, "ProtocolStudio: %s\n", qPrintable(configError));
    }
    if (!QFileInfo::exists(configPath)) {
        config.save(nullptr);
    }

    QString pluginDir = qEnvironmentVariable("PROTOCOLSTUDIO_PLUGIN_DIR");
    if (pluginDir.isEmpty()) {
        pluginDir = config.pluginDirectoryOverride();
    }
    if (pluginDir.isEmpty()) {
        const QString localPlugins = appDir + QStringLiteral("/plugins");
        if (QFileInfo::exists(localPlugins)) {
            pluginDir = localPlugins;
        } else {
            pluginDir = QStringLiteral(PROTOCOLSTUDIO_PLUGIN_DIR);
        }
    }
    if (pluginDir.isEmpty()) {
        pluginDir = appDir + QStringLiteral("/plugins");
    }

    PluginManager plugins;
    QStringList pluginErrors;
    if (!plugins.loadAll(pluginDir, &pluginErrors)) {
        pluginErrors.append(QStringLiteral("未能从 %1 加载任何插件").arg(pluginDir));
    } else if (plugins.transports().isEmpty() && plugins.protocols().isEmpty()) {
        pluginErrors.append(QStringLiteral("在 %1 中未找到有效插件").arg(pluginDir));
    }

    MessageBus bus;
    ChannelService channels(&plugins, &bus);
    LogStore logStore;
    QObject::connect(&bus, &MessageBus::messagePublished, &logStore, &LogStore::append,
                     Qt::QueuedConnection);
    ReplayService replay(&bus);

    MainWindow window(&plugins, &bus, &channels, &logStore, &replay, &config);
    window.showPluginErrors(pluginErrors);
    window.show();
    return application.exec();
}
