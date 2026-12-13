#include "SendEditor.h"

#include "ConfigPanel.h"
#include "IProtocolPlugin.h"
#include "JsonConfigEngine.h"
#include "JsonProtocolAdapter.h"
#include "MessageUtils.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QScrollArea>
#include <QVBoxLayout>

#include <limits>
#include <utility>

namespace {

QString fieldDisplayLabel(const JsonConfigEngine::FieldRule& field)
{
    QString label = field.label.isEmpty() ? field.name : field.label;
    if (!field.unit.isEmpty()) {
        label += QStringLiteral("（%1）").arg(field.unit);
    }
    return label;
}

QString fieldHint(const JsonConfigEngine::FieldRule& field)
{
    return QStringLiteral("字段名：%1\n偏移：%2\n长度：%3 字节\n类型：%4")
        .arg(field.name)
        .arg(field.offset)
        .arg(field.size)
        .arg(field.type);
}

QString bitDisplayLabel(const JsonConfigEngine::FieldRule& field,
                        const JsonConfigEngine::BitFieldRule& bit)
{
    QString label = bit.label.isEmpty() ? bit.name : bit.label;
    if (bit.bitSize == 1) {
        label += QStringLiteral("（第 %1 位）").arg(bit.bitOffset);
    } else {
        label += QStringLiteral("（第 %1–%2 位）")
                     .arg(bit.bitOffset)
                     .arg(bit.bitOffset + bit.bitSize - 1);
    }
    if (!field.unit.isEmpty()) {
        label += QStringLiteral("（%1）").arg(field.unit);
    }
    return label;
}

QString bitHint(const JsonConfigEngine::FieldRule& field,
                const JsonConfigEngine::BitFieldRule& bit)
{
    return QStringLiteral("位域名：%1\n所属字段：%2\n位偏移：%3\n位宽：%4")
        .arg(bit.name, field.name)
        .arg(bit.bitOffset)
        .arg(bit.bitSize);
}

QString defaultValueText(const JsonConfigEngine::FieldRule& field)
{
    if (field.type == QStringLiteral("string") || field.type == QStringLiteral("bytes")
        || field.type == QStringLiteral("bcd")) {
        return {};
    }
    return QStringLiteral("0");
}

} // namespace

SendEditor::SendEditor(QWidget* parent)
    : QWidget(parent)
{
    m_bodyLayout = new QVBoxLayout(this);
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(8);
    rebuild();
}

void SendEditor::setProtocol(IProtocolPlugin* protocol)
{
    m_protocol = protocol;
    rebuild();
}

void SendEditor::clearBody()
{
    m_editors.clear();
    m_fieldNames.clear();
    m_echoText = nullptr;
    m_keyValue = nullptr;
    while (QLayoutItem* item = m_bodyLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }
}

void SendEditor::rebuild()
{
    clearBody();
    m_mode = Mode::Empty;

    if (!m_protocol) {
        auto* hint = new QLabel(QStringLiteral("选择通道后，这里会显示该协议的发送字段。"), this);
        hint->setObjectName(QStringLiteral("Hint"));
        hint->setWordWrap(true);
        m_bodyLayout->addWidget(hint);
        m_bodyLayout->addStretch(1);
        return;
    }

    auto* adapter = dynamic_cast<JsonProtocolAdapter*>(m_protocol);
    if (adapter && adapter->engine().isValid() && !adapter->engine().fields().isEmpty()) {
        m_mode = Mode::JsonFields;
        buildJsonFields();
    } else if (m_protocol->pluginId() == QStringLiteral("protocol_echo")) {
        m_mode = Mode::EchoText;
        buildEchoField();
    } else if (adapter) {
        m_mode = Mode::Empty;
        auto* label = new QLabel(
            QStringLiteral("该 JSON 协议没有可编辑字段，将发送空的协议帧。"), this);
        label->setWordWrap(true);
        m_bodyLayout->addWidget(label);
        m_bodyLayout->addStretch(1);
    } else {
        m_mode = Mode::KeyValue;
        buildKeyValueEditor();
    }
}

void SendEditor::buildJsonFields()
{
    auto* formWidget = new QWidget(this);
    auto* form = new QFormLayout(formWidget);
    form->setContentsMargins(0, 0, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* adapter = dynamic_cast<JsonProtocolAdapter*>(m_protocol);
    if (!adapter) {
        return;
    }

    for (const JsonConfigEngine::FieldRule& field : adapter->engine().fields()) {
        if (!field.bits.isEmpty()) {
            auto* section = new QLabel(fieldDisplayLabel(field), formWidget);
            section->setObjectName(QStringLiteral("FieldSection"));
            section->setToolTip(fieldHint(field));
            form->addRow(section);
            for (const JsonConfigEngine::BitFieldRule& bit : field.bits) {
                FieldEditor item;
                item.name = bit.name;
                item.type = bit.bitSize == 1 ? QStringLiteral("bool")
                                             : QStringLiteral("uint");
                item.bitSize = bit.bitSize;
                m_fieldNames.append(bit.name);

                QWidget* editor = nullptr;
                if (bit.bitSize == 1) {
                    auto* check = new QCheckBox(QStringLiteral("是"), formWidget);
                    check->setObjectName(QStringLiteral("protocolField_%1").arg(bit.name));
                    editor = check;
                } else {
                    auto* edit = new QLineEdit(formWidget);
                    edit->setObjectName(QStringLiteral("protocolField_%1").arg(bit.name));
                    edit->setText(QStringLiteral("0"));
                    const QString maximum = bit.bitSize == 64
                        ? QStringLiteral("18446744073709551615")
                        : QString::number((1ULL << bit.bitSize) - 1ULL);
                    edit->setPlaceholderText(QStringLiteral("0 – %1").arg(maximum));
                    editor = edit;
                }
                editor->setToolTip(bitHint(field, bit));
                item.editor = editor;
                m_editors.append(item);

                auto* bitLabel = new QLabel(bitDisplayLabel(field, bit), formWidget);
                bitLabel->setToolTip(bitHint(field, bit));
                form->addRow(bitLabel, editor);
            }
            continue;
        }

        FieldEditor item;
        item.name = field.name;
        item.type = field.type;
        m_fieldNames.append(field.name);

        QWidget* editor = nullptr;
        if (field.type == QStringLiteral("bool")) {
            auto* check = new QCheckBox(QStringLiteral("是"), formWidget);
            check->setObjectName(QStringLiteral("protocolField_%1").arg(field.name));
            editor = check;
        } else {
            auto* edit = new QLineEdit(formWidget);
            edit->setObjectName(QStringLiteral("protocolField_%1").arg(field.name));
            edit->setText(defaultValueText(field));
            if (field.type == QStringLiteral("bytes")) {
                edit->setPlaceholderText(QStringLiteral("十六进制，例如 AA 55"));
            } else if (field.type == QStringLiteral("bcd")) {
                edit->setPlaceholderText(QStringLiteral("十进制数字，例如 1234"));
            } else if (field.type == QStringLiteral("string")) {
                edit->setPlaceholderText(QStringLiteral("文本"));
            }
            editor = edit;
        }
        editor->setToolTip(fieldHint(field));
        item.editor = editor;
        m_editors.append(item);

        auto* label = new QLabel(fieldDisplayLabel(field), formWidget);
        label->setToolTip(fieldHint(field));
        form->addRow(label, editor);
    }

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(formWidget);
    m_bodyLayout->addWidget(scroll, 1);
}

void SendEditor::buildEchoField()
{
    m_fieldNames = {QStringLiteral("text")};
    auto* label = new QLabel(QStringLiteral("文本"), this);
    m_echoText = new QLineEdit(this);
    m_echoText->setObjectName(QStringLiteral("echoText"));
    m_echoText->setPlaceholderText(QStringLiteral("输入要发送的文本，编码时会自动追加换行"));
    m_echoText->setText(QStringLiteral("hello"));
    m_bodyLayout->addWidget(label);
    m_bodyLayout->addWidget(m_echoText);
    m_bodyLayout->addStretch(1);
}

void SendEditor::buildKeyValueEditor()
{
    auto* label = new QLabel(
        QStringLiteral("该协议未提供字段描述，使用键值方式编辑发送内容。"), this);
    label->setWordWrap(true);
    m_bodyLayout->addWidget(label);
    m_keyValue = new VariantMapEditor(this);
    m_keyValue->setObjectName(QStringLiteral("keyValuePayload"));
    m_bodyLayout->addWidget(m_keyValue, 1);
}

void SendEditor::setPayload(const QVariantMap& payload)
{
    if (m_mode == Mode::EchoText) {
        if (m_echoText && payload.contains(QStringLiteral("text"))) {
            m_echoText->setText(payload.value(QStringLiteral("text")).toString());
        }
        return;
    }
    if (m_mode == Mode::KeyValue) {
        if (m_keyValue) {
            m_keyValue->setValues(payload);
        }
        return;
    }
    for (const FieldEditor& field : std::as_const(m_editors)) {
        if (!payload.contains(field.name)) {
            continue;
        }
        const QVariant value = payload.value(field.name);
        if (field.type == QStringLiteral("bool")) {
            if (auto* check = qobject_cast<QCheckBox*>(field.editor)) {
                check->setChecked(value.toBool());
            }
            continue;
        }
        auto* edit = qobject_cast<QLineEdit*>(field.editor);
        if (!edit) {
            continue;
        }
        if (value.typeId() == QMetaType::QByteArray) {
            edit->setText(MessageUtils::bytesToHex(value.toByteArray(), true));
        } else {
            edit->setText(value.toString());
        }
    }
}

QVariant SendEditor::valueForEditor(const FieldEditor& field, bool* ok) const
{
    if (ok) {
        *ok = true;
    }
    if (field.type == QStringLiteral("bool")) {
        auto* check = qobject_cast<QCheckBox*>(field.editor);
        return check ? check->isChecked() : false;
    }
    auto* edit = qobject_cast<QLineEdit*>(field.editor);
    const QString text = edit ? edit->text().trimmed() : QString();
    if (field.type == QStringLiteral("bytes")) {
        bool hexOk = true;
        const QByteArray bytes = JsonConfigEngine::parseHex(text, &hexOk);
        if (!hexOk) {
            if (ok) {
                *ok = false;
            }
            return {};
        }
        return bytes;
    }
    if (field.type == QStringLiteral("string")) {
        return edit ? edit->text() : QString();
    }
    if (field.type == QStringLiteral("bcd")) {
        return text;
    }
    if (field.type == QStringLiteral("float32") || field.type == QStringLiteral("float64")) {
        bool numberOk = false;
        const double number = text.toDouble(&numberOk);
        if (!numberOk) {
            if (ok) {
                *ok = false;
            }
            return {};
        }
        return number;
    }
    if (field.type.startsWith(QStringLiteral("int"))) {
        bool numberOk = false;
        const qlonglong number = text.toLongLong(&numberOk);
        if (!numberOk) {
            if (ok) {
                *ok = false;
            }
            return {};
        }
        return number;
    }
    bool numberOk = false;
    const qulonglong number = text.toULongLong(&numberOk);
    if (!numberOk) {
        if (ok) {
            *ok = false;
        }
        return {};
    }
    return number;
}

QVariantMap SendEditor::payload() const
{
    QVariantMap result;
    if (m_mode == Mode::EchoText) {
        result.insert(QStringLiteral("text"), m_echoText ? m_echoText->text() : QString());
        return result;
    }
    if (m_mode == Mode::KeyValue) {
        return m_keyValue ? m_keyValue->values() : QVariantMap{};
    }
    if (m_mode == Mode::Empty) {
        return result;
    }
    for (const FieldEditor& field : m_editors) {
        bool ok = true;
        const QVariant value = valueForEditor(field, &ok);
        if (ok) {
            result.insert(field.name, value);
        }
    }
    return result;
}

bool SendEditor::validate(QString* err) const
{
    if (err) {
        err->clear();
    }
    if (m_mode == Mode::JsonFields) {
        for (const FieldEditor& field : m_editors) {
            bool ok = true;
            valueForEditor(field, &ok);
            if (!ok) {
                if (err) {
                    if (field.type == QStringLiteral("bytes")) {
                        *err = QStringLiteral("字段“%1”的十六进制格式无效。").arg(field.name);
                    } else if (field.type == QStringLiteral("bcd")) {
                        *err = QStringLiteral("字段“%1”需要十进制数字。").arg(field.name);
                    } else {
                        *err = QStringLiteral("字段“%1”需要有效数值。").arg(field.name);
                    }
                }
                return false;
            }
            if (field.type == QStringLiteral("bcd")) {
                auto* edit = qobject_cast<QLineEdit*>(field.editor);
                const QString text = edit ? edit->text() : QString();
                if (!text.isEmpty()
                    && !QRegularExpression(QStringLiteral("^[0-9]+$")).match(text).hasMatch()) {
                    if (err) {
                        *err = QStringLiteral("字段“%1”需要十进制数字。").arg(field.name);
                    }
                    return false;
                }
            }
            if (field.bitSize > 1) {
                const QVariant value = valueForEditor(field, nullptr);
                const quint64 maximum = field.bitSize == 64
                    ? std::numeric_limits<quint64>::max()
                    : ((1ULL << field.bitSize) - 1ULL);
                if (value.toULongLong() > maximum) {
                    if (err) {
                        *err = QStringLiteral("字段“%1”超出 %2 位范围（0–%3）。")
                                   .arg(field.name)
                                   .arg(field.bitSize)
                                   .arg(maximum);
                    }
                    return false;
                }
            }
        }
    }
    return true;
}
