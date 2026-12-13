#pragma once

#include <QDialog>
#include <QStringList>
#include <QVariantMap>

class IProtocolPlugin;
class SendEditor;

/**
 * @brief Modal wrapper around SendEditor.
 *
 * The main window uses the persistent SendPanel; this dialog remains for focused
 * one-shot editing and for the existing UI tests.
 */
class SendDialog : public QDialog {
public:
    explicit SendDialog(IProtocolPlugin* protocol, const QString& channelName,
                        QWidget* parent = nullptr);

    QStringList fieldNames() const;
    void setPayload(const QVariantMap& payload);
    QVariantMap payload() const;
    bool validate(QString* err) const;

private:
    SendEditor* m_editor = nullptr;
};
