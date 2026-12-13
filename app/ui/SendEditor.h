#pragma once

#include <QList>
#include <QStringList>
#include <QVariantMap>
#include <QWidget>

class IProtocolPlugin;
class QCheckBox;
class QLineEdit;
class QVBoxLayout;
class VariantMapEditor;

/**
 * @brief Reusable automatic editor for one protocol payload.
 *
 * The editor is embedded in the persistent send panel and in SendDialog. It builds
 * one input per JsonConfigEngine FieldRule (or per bit field), a text input for the
 * Echo protocol, or a key/value editor as a last-resort fallback.
 *
 * @note GUI-thread widget; it only reads protocol metadata.
 */
class SendEditor : public QWidget {
public:
    explicit SendEditor(QWidget* parent = nullptr);

    /// Rebuild the editor for @p protocol. nullptr shows a placeholder.
    void setProtocol(IProtocolPlugin* protocol);
    IProtocolPlugin* protocol() const { return m_protocol; }
    bool hasProtocol() const { return m_protocol != nullptr; }

    /// Field names currently exposed by the editor.
    QStringList fieldNames() const { return m_fieldNames; }

    /// Pre-fill from a field map (per-channel state, tests, future templates).
    void setPayload(const QVariantMap& payload);

    /// Build the current field map.
    QVariantMap payload() const;

    /// Validate all editors; fills @p err on failure.
    bool validate(QString* err) const;

private:
    enum class Mode { Empty, JsonFields, EchoText, KeyValue };

    struct FieldEditor {
        QString name;
        QString type;
        int bitSize = 0;
        QWidget* editor = nullptr;
    };

    void rebuild();
    void clearBody();
    void buildJsonFields();
    void buildEchoField();
    void buildKeyValueEditor();
    QVariant valueForEditor(const FieldEditor& field, bool* ok) const;

    IProtocolPlugin* m_protocol = nullptr;
    Mode m_mode = Mode::Empty;
    QList<FieldEditor> m_editors;
    QStringList m_fieldNames;
    QLineEdit* m_echoText = nullptr;
    VariantMapEditor* m_keyValue = nullptr;
    QVBoxLayout* m_bodyLayout = nullptr;
};
