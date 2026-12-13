#include "AppTheme.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QStyle>
#include <QStyleFactory>

namespace {

QPixmap iconPixmap(AppTheme::Icon icon, const QColor& color, int logicalSize = 20)
{
    constexpr qreal kScale = 2.0;
    QPixmap pixmap(static_cast<int>(logicalSize * kScale),
                   static_cast<int>(logicalSize * kScale));
    pixmap.setDevicePixelRatio(kScale);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (icon) {
    case AppTheme::Icon::Add:
        painter.drawLine(QPointF(10, 4), QPointF(10, 16));
        painter.drawLine(QPointF(4, 10), QPointF(16, 10));
        break;
    case AppTheme::Icon::Edit:
        painter.drawLine(QPointF(5, 15), QPointF(15, 5));
        painter.drawLine(QPointF(14, 4), QPointF(16, 6));
        painter.drawLine(QPointF(4, 16), QPointF(7, 16));
        break;
    case AppTheme::Icon::Open: {
        QPainterPath path;
        path.moveTo(7, 5);
        path.lineTo(16, 10);
        path.lineTo(7, 15);
        path.closeSubpath();
        painter.drawPath(path);
        break;
    }
    case AppTheme::Icon::Close:
        painter.drawRoundedRect(QRectF(5, 5, 10, 10), 1.5, 1.5);
        break;
    case AppTheme::Icon::Send: {
        QPainterPath path;
        path.moveTo(3, 10);
        path.lineTo(17, 4);
        path.lineTo(13, 17);
        path.lineTo(9.5, 12);
        path.lineTo(3, 10);
        painter.drawPath(path);
        painter.drawLine(QPointF(9.5, 12), QPointF(17, 4));
        break;
    }
    case AppTheme::Icon::Delete:
        painter.drawLine(QPointF(4, 6), QPointF(16, 6));
        painter.drawLine(QPointF(8, 4), QPointF(12, 4));
        painter.drawRoundedRect(QRectF(6, 6, 8, 10), 1.5, 1.5);
        painter.drawLine(QPointF(9, 9), QPointF(9, 13));
        painter.drawLine(QPointF(11, 9), QPointF(11, 13));
        break;
    }
    painter.end();
    return pixmap;
}

QPixmap logoPixmap(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF tile(1, 1, size - 2, size - 2);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(QStringLiteral("#2563EB")));
    painter.drawRoundedRect(tile, size * 0.24, size * 0.24);

    const QPointF left(size * 0.29, size * 0.50);
    const QPointF top(size * 0.68, size * 0.29);
    const QPointF bottom(size * 0.68, size * 0.71);
    QPen line(QColor(255, 255, 255, 210), qMax(1.5, size * 0.045),
              Qt::SolidLine, Qt::RoundCap);
    painter.setPen(line);
    painter.drawLine(left, top);
    painter.drawLine(left, bottom);
    painter.drawLine(top, bottom);

    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    const qreal radius = size * 0.085;
    painter.drawEllipse(left, radius, radius);
    painter.drawEllipse(top, radius, radius);
    painter.drawEllipse(bottom, radius, radius);
    painter.end();
    return pixmap;
}

QString styleSheet()
{
    return QStringLiteral(R"(
        * {
            font-family: "Microsoft YaHei UI", "Segoe UI", "Noto Sans CJK SC", sans-serif;
            font-size: 13px;
            color: #111827;
        }
        QMainWindow, QDialog {
            background: #F5F7FA;
        }
        QWidget#AppRoot {
            background: #F5F7FA;
        }
        QMenuBar {
            background: #FFFFFF;
            border-bottom: 1px solid #E5E7EB;
            padding: 2px 6px;
        }
        QMenuBar::item {
            background: transparent;
            padding: 7px 12px;
            border-radius: 6px;
        }
        QMenuBar::item:selected {
            background: #EFF6FF;
            color: #1D4ED8;
        }
        QMenu {
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 8px;
            padding: 6px;
        }
        QMenu::item {
            padding: 7px 28px 7px 12px;
            border-radius: 5px;
        }
        QMenu::item:selected {
            background: #EFF6FF;
            color: #1D4ED8;
        }
        QMenu::separator {
            height: 1px;
            background: #F0F2F5;
            margin: 4px 8px;
        }
        QFrame#Sidebar, QFrame#Card {
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 12px;
        }
        QLabel#BrandTitle {
            font-size: 18px;
            font-weight: 600;
            color: #0F172A;
        }
        QLabel#BrandSubtitle {
            font-size: 11px;
            color: #6B7280;
        }
        QLabel#SectionTitle {
            font-size: 15px;
            font-weight: 600;
            color: #0F172A;
        }
        QLabel#Hint, QLabel#Muted {
            color: #6B7280;
            font-size: 12px;
        }
        QLabel#FieldSection {
            font-weight: 600;
            color: #1D4ED8;
            padding-top: 8px;
        }
        QLabel#CountPill {
            background: #EFF6FF;
            color: #1D4ED8;
            border-radius: 8px;
            padding: 2px 8px;
            font-size: 11px;
            font-weight: 600;
        }
        QLabel#ProtocolPill {
            background: #F3F4F6;
            color: #4B5563;
            border-radius: 6px;
            padding: 5px 8px;
            font-size: 11px;
        }
        QLabel#StatusPill {
            color: #4B5563;
            background: #F3F4F6;
            border-radius: 9px;
            padding: 3px 10px;
            font-size: 11px;
        }
        QStatusBar {
            background: #FFFFFF;
            border-top: 1px solid #E5E7EB;
        }
        QStatusBar QLabel {
            color: #6B7280;
            padding: 2px 4px;
        }
        QListWidget#ChannelList {
            background: transparent;
            border: none;
            outline: 0;
        }
        QListWidget#ChannelList::item {
            background: transparent;
            border: none;
        }
        QListWidget#ChannelList::item:selected {
            background: transparent;
        }
        QTableWidget#LogTable {
            background: #FFFFFF;
            border: none;
            border-radius: 8px;
            gridline-color: transparent;
            alternate-background-color: #FAFBFC;
            selection-background-color: #EFF6FF;
            selection-color: #111827;
            outline: 0;
        }
        QTableWidget#LogTable::item {
            padding: 4px 8px;
            border-bottom: 1px solid #F3F4F6;
        }
        QTableWidget#LogTable::item:selected {
            background: #EFF6FF;
            color: #111827;
        }
        QHeaderView::section {
            background: #F9FAFB;
            color: #6B7280;
            border: none;
            border-bottom: 1px solid #E5E7EB;
            padding: 8px;
            font-weight: 600;
        }
        QTableCornerButton::section {
            background: #F9FAFB;
            border: none;
        }
        QTreeWidget#DetailTree {
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 8px;
            alternate-background-color: #FAFBFC;
            outline: 0;
        }
        QTreeWidget#DetailTree::item {
            padding: 3px 4px;
        }
        QTreeWidget#DetailTree::item:selected {
            background: #EFF6FF;
            color: #111827;
        }
        QPlainTextEdit#HexView {
            background: #0F172A;
            color: #E2E8F0;
            border: 1px solid #1E293B;
            border-radius: 8px;
            font-family: "Cascadia Mono", "Consolas", monospace;
            font-size: 12px;
            padding: 8px;
            selection-background-color: #2563EB;
        }
        QToolButton {
            background: transparent;
            border: 1px solid transparent;
            border-radius: 6px;
            padding: 5px 8px;
        }
        QToolButton:hover {
            background: #F3F4F6;
        }
        QToolButton:pressed {
            background: #E5E7EB;
        }
        QToolButton:disabled {
            color: #9CA3AF;
        }
        QToolButton#SidebarButton {
            text-align: left;
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 7px;
            padding: 7px 10px;
        }
        QToolButton#SidebarButton:hover {
            background: #F9FAFB;
            border-color: #D1D5DB;
        }
        QToolButton#SidebarButton:pressed {
            background: #F3F4F6;
        }
        QToolButton#PrimaryButton {
            background: #2563EB;
            color: #FFFFFF;
            border: 1px solid #2563EB;
            border-radius: 7px;
            padding: 7px 14px;
            font-weight: 600;
        }
        QToolButton#PrimaryButton:hover {
            background: #1D4ED8;
            border-color: #1D4ED8;
        }
        QToolButton#PrimaryButton:pressed {
            background: #1E40AF;
            border-color: #1E40AF;
        }
        QToolButton#PrimaryButton:disabled {
            background: #BFDBFE;
            border-color: #BFDBFE;
            color: #FFFFFF;
        }
        QPushButton {
            background: #FFFFFF;
            border: 1px solid #D1D5DB;
            border-radius: 7px;
            padding: 6px 14px;
        }
        QPushButton:hover {
            background: #F9FAFB;
            border-color: #9CA3AF;
        }
        QPushButton:pressed {
            background: #F3F4F6;
        }
        QPushButton:default {
            background: #2563EB;
            color: #FFFFFF;
            border-color: #2563EB;
        }
        QPushButton:default:hover {
            background: #1D4ED8;
        }
        QPushButton#PrimaryButton {
            background: #2563EB;
            color: #FFFFFF;
            border: 1px solid #2563EB;
            border-radius: 7px;
            padding: 7px 12px;
            font-weight: 600;
        }
        QPushButton#PrimaryButton:hover {
            background: #1D4ED8;
            border-color: #1D4ED8;
        }
        QPushButton#PrimaryButton:pressed {
            background: #1E40AF;
            border-color: #1E40AF;
        }
        QPushButton#PrimaryButton:disabled {
            background: #BFDBFE;
            border-color: #BFDBFE;
        }
        QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QDateEdit {
            background: #FFFFFF;
            border: 1px solid #D1D5DB;
            border-radius: 6px;
            padding: 5px 8px;
            min-height: 20px;
            selection-background-color: #2563EB;
            selection-color: #FFFFFF;
        }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus {
            border: 1px solid #2563EB;
        }
        QLineEdit:disabled, QComboBox:disabled {
            background: #F3F4F6;
            color: #9CA3AF;
        }
        QComboBox::drop-down {
            border: none;
            width: 22px;
        }
        QComboBox QAbstractItemView {
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 6px;
            selection-background-color: #EFF6FF;
            selection-color: #111827;
            padding: 4px;
        }
        QCheckBox {
            spacing: 8px;
        }
        QTabWidget::pane {
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 8px;
            top: -1px;
        }
        QTabBar::tab {
            background: transparent;
            color: #6B7280;
            padding: 8px 18px;
            border: none;
            border-bottom: 2px solid transparent;
        }
        QTabBar::tab:selected {
            color: #1D4ED8;
            border-bottom: 2px solid #2563EB;
            font-weight: 600;
        }
        QTabBar::tab:hover {
            color: #111827;
            background: #F9FAFB;
        }
        QScrollBar:vertical {
            background: transparent;
            width: 10px;
            margin: 2px;
        }
        QScrollBar::handle:vertical {
            background: #D1D5DB;
            min-height: 28px;
            border-radius: 4px;
        }
        QScrollBar::handle:vertical:hover {
            background: #9CA3AF;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0;
        }
        QScrollBar:horizontal {
            background: transparent;
            height: 10px;
            margin: 2px;
        }
        QScrollBar::handle:horizontal {
            background: #D1D5DB;
            min-width: 28px;
            border-radius: 4px;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            width: 0;
        }
        QSplitter::handle {
            background: transparent;
        }
        QSplitter::handle:horizontal {
            width: 8px;
        }
        QSplitter::handle:vertical {
            height: 8px;
        }
        QGroupBox {
            background: #FFFFFF;
            border: 1px solid #E5E7EB;
            border-radius: 8px;
            margin-top: 10px;
            padding-top: 8px;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 10px;
            padding: 0 4px;
            color: #374151;
            font-weight: 600;
        }
        QToolTip {
            background: #111827;
            color: #FFFFFF;
            border: none;
            border-radius: 5px;
            padding: 5px 8px;
        }
        QDialogButtonBox QPushButton {
            min-width: 76px;
        }
        QMessageBox {
            background: #FFFFFF;
        }
        QStatusBar::item {
            border: none;
        }
    )");
}

} // namespace

namespace AppTheme {

void apply(QApplication& application)
{
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        application.setStyle(fusion);
    }

    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#F5F7FA")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#111827")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#F9FAFB")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#111827")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#111827")));
    palette.setColor(QPalette::BrightText, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#2563EB")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#111827")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#9CA3AF")));
    palette.setColor(QPalette::Link, QColor(QStringLiteral("#2563EB")));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#9CA3AF")));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(QStringLiteral("#9CA3AF")));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(QStringLiteral("#9CA3AF")));
    application.setPalette(palette);

    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPointSize(10);
    application.setFont(font);
    application.setWindowIcon(applicationIcon());
    application.setStyleSheet(styleSheet());
}

QIcon actionIcon(Icon icon, const QColor& color)
{
    QIcon result;
    result.addPixmap(iconPixmap(icon, color));
    return result;
}

QIcon applicationIcon()
{
    QIcon result;
    result.addPixmap(logoPixmap(16));
    result.addPixmap(logoPixmap(32));
    result.addPixmap(logoPixmap(64));
    return result;
}

} // namespace AppTheme
