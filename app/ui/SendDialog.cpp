#include "SendDialog.h"

#include "IProtocolPlugin.h"
#include "SendEditor.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QMessageBox>
#include <QVBoxLayout>

SendDialog::SendDialog(IProtocolPlugin* protocol, const QString& channelName, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("发送到 %1").arg(channelName));
    resize(700, 540);
    setMinimumSize(560, 400);

    auto* layout = new QVBoxLayout(this);
    const QString protocolName = protocol ? protocol->displayName() : QStringLiteral("未知协议");
    const QString protocolId = protocol ? protocol->pluginId() : QString();
    auto* header = new QLabel(
        QStringLiteral("<b>协议：%1</b> <span style=\"color:#666\">（%2）</span>")
            .arg(protocolName, protocolId), this);
    header->setTextFormat(Qt::RichText);
    layout->addWidget(header);

    m_editor = new SendEditor(this);
    m_editor->setProtocol(protocol);
    layout->addWidget(m_editor, 1);

    auto* hint = new QLabel(
        QStringLiteral("按协议字段自动生成；位域会自动组合，校验字段会自动计算。"), this);
    hint->setObjectName(QStringLiteral("Hint"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        QString error;
        if (!validate(&error)) {
            QMessageBox::warning(this, QStringLiteral("输入无效"), error);
            return;
        }
        accept();
    });
}

QStringList SendDialog::fieldNames() const
{
    return m_editor ? m_editor->fieldNames() : QStringList{};
}

void SendDialog::setPayload(const QVariantMap& payload)
{
    if (m_editor) {
        m_editor->setPayload(payload);
    }
}

QVariantMap SendDialog::payload() const
{
    return m_editor ? m_editor->payload() : QVariantMap{};
}

bool SendDialog::validate(QString* err) const
{
    return m_editor ? m_editor->validate(err) : false;
}
