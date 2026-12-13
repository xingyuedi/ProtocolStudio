#pragma once

#include <QColor>
#include <QIcon>

class QApplication;

/**
 * @brief Shared visual language for ProtocolStudio.
 *
 * The theme uses a modern light workspace: soft gray canvas, white cards, a single
 * blue accent, generous spacing and compact rounded controls. It is implemented with
 * a Fusion base style, an explicit palette and a Qt Style Sheet so it works without
 * third-party UI dependencies.
 *
 * @note GUI-thread only; apply() must run after QApplication construction and before
 *       the first window is shown.
 */
namespace AppTheme {

enum class Icon {
    Add,
    Edit,
    Open,
    Close,
    Send,
    Delete,
};

/// Apply the Fusion base style, palette, application font and style sheet.
void apply(QApplication& application);

/// Draw a small line icon used by channel actions.
QIcon actionIcon(Icon icon, const QColor& color = QColor(75, 85, 99));

/// Application / window icon (protocol nodes on an accent tile).
QIcon applicationIcon();

} // namespace AppTheme
