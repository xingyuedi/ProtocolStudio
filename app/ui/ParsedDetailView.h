#pragma once

#include "ProtocolMessage.h"

#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * @brief Shows one ProtocolMessage as a field tree plus a formatted hex dump.
 *
 * @note GUI-thread widget. setMessage() copies the supplied value.
 */
class ParsedDetailView : public QWidget {
    Q_OBJECT

public:
    explicit ParsedDetailView(QWidget* parent = nullptr);

    /// Display a message and expand its top-level fields.
    void setMessage(const ProtocolMessage& message);

    /// Clear all views.
    void clear();

private:
    void populateTree(const QVariant& value, QTreeWidgetItem* parent, const QString& name,
                      const QString& type = QString());

    QLabel* m_header = nullptr;
    QTreeWidget* m_tree = nullptr;
    QPlainTextEdit* m_hex = nullptr;
};
