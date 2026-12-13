#include "ParsedDetailView.h"

#include "MessageUtils.h"

#include <QDateTime>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QVariant>

namespace {

QString valueTypeName(const QVariant& value)
{
    if (value.typeId() == QMetaType::QByteArray) {
        return QStringLiteral("字节");
    }
    if (value.typeId() == QMetaType::Bool) {
        return QStringLiteral("布尔");
    }
    if (value.typeId() == QMetaType::QVariantMap) {
        return QStringLiteral("对象");
    }
    if (value.typeId() == QMetaType::QVariantList) {
        return QStringLiteral("数组");
    }
    if (value.typeId() == QMetaType::QString) {
        return QStringLiteral("字符串");
    }
    if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Float) {
        return QStringLiteral("浮点数");
    }
    if (value.typeId() == QMetaType::Int || value.typeId() == QMetaType::LongLong
        || value.typeId() == QMetaType::Short || value.typeId() == QMetaType::Char) {
        return QStringLiteral("整数");
    }
    if (value.typeId() == QMetaType::UInt || value.typeId() == QMetaType::ULongLong
        || value.typeId() == QMetaType::UShort || value.typeId() == QMetaType::UChar) {
        return QStringLiteral("无符号整数");
    }
    return QStringLiteral("值");
}

QString valueText(const QVariant& value)
{
    if (value.typeId() == QMetaType::QByteArray) {
        return QStringLiteral("0x") + MessageUtils::bytesToHex(value.toByteArray(), true);
    }
    if (value.typeId() == QMetaType::Bool) {
        return value.toBool() ? QStringLiteral("真") : QStringLiteral("假");
    }
    if (value.typeId() == QMetaType::Double) {
        return QString::number(value.toDouble(), 'g', 12);
    }
    if (value.typeId() == QMetaType::QVariantMap
        || value.typeId() == QMetaType::QVariantList) {
        return QString();
    }
    return value.toString();
}

QString hexDump(const QByteArray& data)
{
    QString text;
    for (int offset = 0; offset < data.size(); offset += 16) {
        const int count = qMin(16, data.size() - offset);
        QString hex;
        QString ascii;
        for (int i = 0; i < 16; ++i) {
            if (i < count) {
                const quint8 byte = static_cast<quint8>(data.at(offset + i));
                hex.append(QStringLiteral("%1 ").arg(byte, 2, 16, QLatin1Char('0')).toUpper());
                ascii.append(byte >= 0x20 && byte < 0x7F ? QChar(byte) : QLatin1Char('.'));
            } else {
                hex.append(QStringLiteral("   "));
            }
            if (i == 7) {
                hex.append(QLatin1Char(' '));
            }
        }
        text.append(QStringLiteral("%1  %2  %3\n")
                        .arg(offset, 4, 16, QLatin1Char('0'))
                        .arg(hex, ascii));
    }
    return text;
}

} // namespace

ParsedDetailView::ParsedDetailView(QWidget* parent)
    : QWidget(parent)
{
    m_header = new QLabel(QStringLiteral("选择一条日志以查看字段。"), this);
    m_header->setObjectName(QStringLiteral("Hint"));
    m_header->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_header->setWordWrap(true);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("DetailTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({QStringLiteral("字段"), QStringLiteral("值"),
                             QStringLiteral("类型")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->setAlternatingRowColors(true);

    m_hex = new QPlainTextEdit(this);
    m_hex->setObjectName(QStringLiteral("HexView"));
    m_hex->setReadOnly(true);
    m_hex->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_hex->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_hex->setPlaceholderText(QStringLiteral("选择日志后显示原始字节"));
    QPalette hexPalette = m_hex->palette();
    hexPalette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#94A3B8")));
    m_hex->setPalette(hexPalette);

    auto* splitter = new QSplitter(Qt::Vertical, this);
    splitter->addWidget(m_tree);
    splitter->addWidget(m_hex);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->addWidget(m_header);
    layout->addWidget(splitter, 1);
}

void ParsedDetailView::setMessage(const ProtocolMessage& message)
{
    m_header->setText(QStringLiteral("%1  %2  %3  [%4]%5")
                          .arg(MessageUtils::formatTimestamp(message.timestamp),
                               MessageUtils::directionDisplayName(message.direction),
                               message.channelId.isEmpty() ? QStringLiteral("-")
                                                           : message.channelId,
                               message.valid ? QStringLiteral("有效")
                                             : QStringLiteral("无效"),
                               message.error.isEmpty()
                                   ? QString()
                                   : QStringLiteral("  ") + message.error));

    m_tree->clear();
    if (message.parsed.isEmpty()) {
        auto* item = new QTreeWidgetItem(m_tree);
        item->setText(0, QStringLiteral("（无解析字段）"));
        item->setText(1, QString());
        item->setText(2, QString());
    } else {
        populateTree(message.parsed, nullptr, QStringLiteral("解析结果"),
                     QStringLiteral("对象"));
        m_tree->expandToDepth(1);
    }
    m_hex->setPlainText(hexDump(message.raw));
}

void ParsedDetailView::clear()
{
    m_header->setText(QStringLiteral("选择一条日志以查看字段。"));
    m_tree->clear();
    m_hex->clear();
}

void ParsedDetailView::populateTree(const QVariant& value, QTreeWidgetItem* parent,
                                    const QString& name, const QString& type)
{
    auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
    item->setText(0, name);
    item->setText(2, type.isEmpty() ? valueTypeName(value) : type);

    if (value.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = value.toMap();
        QStringList keys = map.keys();
        keys.sort();
        for (const QString& key : keys) {
            populateTree(map.value(key), item, key);
        }
        item->setText(1, QStringLiteral("{%1}").arg(map.size()));
    } else if (value.typeId() == QMetaType::QVariantList) {
        const QVariantList list = value.toList();
        for (int i = 0; i < list.size(); ++i) {
            populateTree(list.at(i), item, QStringLiteral("[%1]").arg(i));
        }
        item->setText(1, QStringLiteral("[%1]").arg(list.size()));
    } else {
        item->setText(1, valueText(value));
    }
}
