#include "ConfigPanel.h"

#include "IProtocolPlugin.h"
#include "PluginManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWidget>

namespace {

QString typeName(const QVariant& value)
{
    switch (value.typeId()) {
    case QMetaType::Bool:
        return QStringLiteral("bool");
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::UInt:
    case QMetaType::ULongLong:
        return QStringLiteral("int");
    case QMetaType::Double:
    case QMetaType::Float:
        return QStringLiteral("double");
    default:
        return QStringLiteral("string");
    }
}

QVariant coerce(const QString& text, const QString& type)
{
    if (type == QStringLiteral("bool")) {
        return text.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0
            || text == QStringLiteral("1");
    }
    if (type == QStringLiteral("int")) {
        bool ok = false;
        const qlonglong number = text.toLongLong(&ok);
        return ok ? QVariant(number) : QVariant(text);
    }
    if (type == QStringLiteral("double")) {
        bool ok = false;
        const double number = text.toDouble(&ok);
        return ok ? QVariant(number) : QVariant(text);
    }
    return text;
}

QString displayValue(const QVariant& value)
{
    if (value.typeId() == QMetaType::Bool) {
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    if (value.typeId() == QMetaType::QByteArray) {
        return QString::fromLatin1(value.toByteArray().toHex(' '));
    }
    return value.toString();
}

} // namespace

VariantMapEditor::VariantMapEditor(QWidget* parent)
    : QWidget(parent)
{
    m_table = new QTableWidget(this);
    m_table->setColumnCount(2);
    m_table->setHorizontalHeaderLabels({QStringLiteral("键"), QStringLiteral("值")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked
                             | QAbstractItemView::EditKeyPressed
                             | QAbstractItemView::AnyKeyPressed);

    auto* addButton = new QPushButton(QStringLiteral("新增"), this);
    auto* removeButton = new QPushButton(QStringLiteral("删除"), this);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(addButton);
    buttons->addWidget(removeButton);
    buttons->addStretch(1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_table);
    layout->addLayout(buttons);

    connect(addButton, &QPushButton::clicked, this, [this] {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(QStringLiteral("键名")));
        m_table->setItem(row, 1, new QTableWidgetItem(QString()));
        m_table->editItem(m_table->item(row, 0));
    });
    connect(removeButton, &QPushButton::clicked, this, [this] {
        const QList<int> rows = [this] {
            QList<int> selected;
            for (const QModelIndex& index : m_table->selectionModel()->selectedRows()) {
                selected.append(index.row());
            }
            return selected;
        }();
        for (int i = rows.size() - 1; i >= 0; --i) {
            m_table->removeRow(rows.at(i));
        }
    });
}

void VariantMapEditor::setValues(const QVariantMap& values)
{
    m_table->setRowCount(0);
    QStringList keys = values.keys();
    keys.sort();
    for (const QString& key : keys) {
        const QVariant value = values.value(key);
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(key));
        auto* valueItem = new QTableWidgetItem(displayValue(value));
        valueItem->setData(Qt::UserRole, typeName(value));
        m_table->setItem(row, 1, valueItem);
    }
}

QVariantMap VariantMapEditor::values() const
{
    QVariantMap result;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* keyItem = m_table->item(row, 0);
        const QTableWidgetItem* valueItem = m_table->item(row, 1);
        if (!keyItem) {
            continue;
        }
        const QString key = keyItem->text().trimmed();
        if (key.isEmpty()) {
            continue;
        }
        const QString text = valueItem ? valueItem->text() : QString();
        QString type = valueItem ? valueItem->data(Qt::UserRole).toString() : QString();
        if (type.isEmpty()) {
            if (text.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0
                || text.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0) {
                type = QStringLiteral("bool");
            } else {
                bool intOk = false;
                text.toLongLong(&intOk);
                bool doubleOk = false;
                text.toDouble(&doubleOk);
                type = intOk ? QStringLiteral("int")
                             : (doubleOk ? QStringLiteral("double") : QStringLiteral("string"));
            }
        }
        result.insert(key, coerce(text, type));
    }
    return result;
}

void VariantMapEditor::addRow(const QString& key, const QVariant& value)
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(key));
    auto* valueItem = new QTableWidgetItem(displayValue(value));
    valueItem->setData(Qt::UserRole, typeName(value));
    m_table->setItem(row, 1, valueItem);
}

ConfigPanel::ConfigPanel(PluginManager* plugins, QWidget* parent)
    : QWidget(parent)
    , m_plugins(plugins)
{
    m_channelId = new QLineEdit(this);
    m_channelId->setPlaceholderText(QStringLiteral("例如：channel_1"));
    m_name = new QLineEdit(this);
    m_name->setPlaceholderText(QStringLiteral("示例通道"));

    m_transportCombo = new QComboBox(this);
    m_protocolCombo = new QComboBox(this);

    m_enabled = new QCheckBox(QStringLiteral("启用"), this);
    m_enabled->setChecked(true);
    m_autoOpen = new QCheckBox(QStringLiteral("自动打开"), this);
    m_autoOpen->setChecked(true);

    auto* form = new QFormLayout;
    form->addRow(QStringLiteral("通道 ID"), m_channelId);
    form->addRow(QStringLiteral("名称"), m_name);
    form->addRow(QStringLiteral("传输"), m_transportCombo);
    form->addRow(QStringLiteral("协议"), m_protocolCombo);
    form->addRow(QString(), m_enabled);
    form->addRow(QString(), m_autoOpen);

    m_transportEditor = new VariantMapEditor(this);
    auto* transportPage = new QWidget(this);
    auto* transportLayout = new QVBoxLayout(transportPage);
    transportLayout->setContentsMargins(0, 0, 0, 0);
    transportLayout->addWidget(new QLabel(
        QStringLiteral("传输设置（QVariantMap）"), transportPage));
    transportLayout->addWidget(m_transportEditor, 1);

    m_protocolAuto = new VariantMapEditor(this);
    auto* protocolAutoPage = new QWidget(this);
    auto* protocolAutoLayout = new QVBoxLayout(protocolAutoPage);
    protocolAutoLayout->setContentsMargins(0, 0, 0, 0);
    protocolAutoLayout->addWidget(new QLabel(
        QStringLiteral("协议设置（QVariantMap）"), protocolAutoPage));
    protocolAutoLayout->addWidget(m_protocolAuto, 1);

    m_protocolStack = new QStackedWidget(this);
    m_protocolStack->addWidget(protocolAutoPage);

    auto* protocolPage = new QWidget(this);
    auto* protocolLayout = new QVBoxLayout(protocolPage);
    protocolLayout->setContentsMargins(0, 0, 0, 0);
    protocolLayout->addWidget(m_protocolStack, 1);

    auto* tabs = new QTabWidget(this);
    tabs->addTab(transportPage, QStringLiteral("传输"));
    tabs->addTab(protocolPage, QStringLiteral("协议"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(form);
    layout->addWidget(tabs, 1);

    connect(m_transportCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { onTransportChanged(); });
    connect(m_protocolCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { onProtocolChanged(); });

    refreshPlugins();
}

void ConfigPanel::refreshPlugins()
{
    const QString transportId = m_transportCombo->currentData().toString();
    const QString protocolId = m_protocolCombo->currentData().toString();

    {
        const QSignalBlocker blocker(m_transportCombo);
        m_transportCombo->clear();
        if (m_plugins) {
            for (const PluginMeta& meta : m_plugins->allMeta()) {
                if (meta.isTransport()) {
                    m_transportCombo->addItem(
                        QStringLiteral("%1 (%2)").arg(meta.name, meta.id), meta.id);
                }
            }
        }
        const int index = m_transportCombo->findData(transportId);
        if (index >= 0) {
            m_transportCombo->setCurrentIndex(index);
        }
    }
    {
        const QSignalBlocker blocker(m_protocolCombo);
        m_protocolCombo->clear();
        if (m_plugins) {
            for (const PluginMeta& meta : m_plugins->allMeta()) {
                if (meta.isProtocol()) {
                    m_protocolCombo->addItem(
                        QStringLiteral("%1 (%2)").arg(meta.name, meta.id), meta.id);
                }
            }
        }
        const int index = m_protocolCombo->findData(protocolId);
        if (index >= 0) {
            m_protocolCombo->setCurrentIndex(index);
        }
    }

    m_currentTransportId.clear();
    m_currentProtocolId.clear();
    onTransportChanged();
    onProtocolChanged();
}

void ConfigPanel::setConfig(const ChannelConfig& config)
{
    {
        const QSignalBlocker blocker(m_channelId);
        m_channelId->setText(config.channelId);
    }
    m_name->setText(config.name);
    m_enabled->setChecked(config.enabled);
    m_autoOpen->setChecked(config.autoOpen);

    {
        const QSignalBlocker blocker(m_transportCombo);
        const int index = m_transportCombo->findData(config.transportPluginId);
        if (index >= 0) {
            m_transportCombo->setCurrentIndex(index);
        }
    }
    {
        const QSignalBlocker blocker(m_protocolCombo);
        const int index = m_protocolCombo->findData(config.protocolPluginId);
        if (index >= 0) {
            m_protocolCombo->setCurrentIndex(index);
        }
    }

    m_currentTransportId = m_transportCombo->currentData().toString();
    m_currentProtocolId = m_protocolCombo->currentData().toString();
    QVariantMap transportValues = config.transportConfig;
    QVariantMap protocolValues = config.protocolConfig;
    if (transportValues.isEmpty() && m_plugins) {
        transportValues = m_plugins->meta(m_currentTransportId).defaultConfig;
    }
    if (protocolValues.isEmpty() && m_plugins) {
        protocolValues = m_plugins->meta(m_currentProtocolId).defaultConfig;
    }
    m_transportCache.insert(m_currentTransportId, transportValues);
    m_protocolCache.insert(m_currentProtocolId, protocolValues);
    m_transportEditor->setValues(transportValues);
    updateProtocolPage(m_currentProtocolId, protocolValues);
}

ChannelConfig ConfigPanel::config() const
{
    ChannelConfig result;
    result.channelId = m_channelId->text().trimmed();
    result.name = m_name->text().trimmed();
    result.transportPluginId = m_transportCombo->currentData().toString();
    result.protocolPluginId = m_protocolCombo->currentData().toString();
    result.transportConfig = m_transportEditor->values();
    result.protocolConfig = m_protocolEditor ? m_protocolEditor->values() : QVariantMap{};
    result.enabled = m_enabled->isChecked();
    result.autoOpen = m_autoOpen->isChecked();
    return result;
}

bool ConfigPanel::validate(QString* err) const
{
    if (m_channelId->text().trimmed().isEmpty()) {
        if (err) {
            *err = QStringLiteral("通道 ID 不能为空。");
        }
        return false;
    }
    if (m_transportCombo->currentData().toString().isEmpty()) {
        if (err) {
            *err = QStringLiteral("请选择传输插件。");
        }
        return false;
    }
    if (m_protocolCombo->currentData().toString().isEmpty()) {
        if (err) {
            *err = QStringLiteral("请选择协议插件。");
        }
        return false;
    }
    return true;
}

void ConfigPanel::setChannelIdEditable(bool editable)
{
    m_channelId->setReadOnly(!editable);
}

void ConfigPanel::onTransportChanged()
{
    const QString id = m_transportCombo->currentData().toString();
    if (m_currentTransportId == id) {
        return;
    }
    if (!m_currentTransportId.isEmpty()) {
        m_transportCache.insert(m_currentTransportId, m_transportEditor->values());
    }
    m_currentTransportId = id;

    QVariantMap values = m_transportCache.value(id);
    if (values.isEmpty() && m_plugins) {
        values = m_plugins->meta(id).defaultConfig;
        m_transportCache.insert(id, values);
    }
    m_transportEditor->setValues(values);
}

void ConfigPanel::onProtocolChanged()
{
    const QString id = m_protocolCombo->currentData().toString();
    if (m_currentProtocolId == id) {
        return;
    }
    if (!m_currentProtocolId.isEmpty() && m_protocolEditor) {
        m_protocolCache.insert(m_currentProtocolId, m_protocolEditor->values());
    }
    m_currentProtocolId = id;

    QVariantMap values = m_protocolCache.value(id);
    if (values.isEmpty() && m_plugins) {
        values = m_plugins->meta(id).defaultConfig;
        m_protocolCache.insert(id, values);
    }
    updateProtocolPage(id, values);
}

void ConfigPanel::updateProtocolPage(const QString& protocolId, const QVariantMap& values)
{
    if (m_pluginWidget) {
        m_protocolStack->removeWidget(m_pluginWidget);
        m_pluginWidget->deleteLater();
        m_pluginWidget = nullptr;
    }

    QWidget* pluginWidget = nullptr;
    if (m_plugins) {
        if (IProtocolPlugin* protocol = m_plugins->protocol(protocolId)) {
            pluginWidget = protocol->createConfigWidget(m_protocolStack);
        }
    }

    if (pluginWidget) {
        m_pluginWidget = pluginWidget;
        m_protocolStack->addWidget(pluginWidget);
        m_protocolStack->setCurrentWidget(pluginWidget);
        m_protocolEditor = nullptr;
    } else {
        m_protocolEditor = m_protocolAuto;
        m_protocolEditor->setValues(values);
        m_protocolStack->setCurrentIndex(0);
    }
}
