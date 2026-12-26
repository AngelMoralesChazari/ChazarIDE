#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QFont>

class QFontComboBox;
class QSpinBox;
class QCheckBox;
class QLineEdit;

struct EditorSettings
{
    QString fontFamily = "Monospace";
    int fontSize = 11;
    int tabSpaces = 4;
    bool autoClosePairs = true;
    QString customPythonPath;

    static EditorSettings load();
    void save() const;
    QFont toFont() const;
};

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(const EditorSettings &current, QWidget *parent = nullptr);
    EditorSettings selectedSettings() const;

private:
    QFontComboBox *m_fontCombo;
    QSpinBox *m_fontSizeSpin;
    QSpinBox *m_tabSpacesSpin;
    QCheckBox *m_autoCloseCheck;
    QLineEdit *m_pythonPathEdit;
};

#endif // SETTINGSDIALOG_H
