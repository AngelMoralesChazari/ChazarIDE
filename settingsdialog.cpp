#include "settingsdialog.h"
#include <QSettings>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QFileDialog>

EditorSettings EditorSettings::load()
{
    QSettings s("AB Software Group", "ChazarIDE");
    EditorSettings cfg;
    cfg.fontFamily = s.value("editor/fontFamily", "Monospace").toString();
    cfg.fontSize = s.value("editor/fontSize", 11).toInt();
    cfg.tabSpaces = s.value("editor/tabSpaces", 4).toInt();
    cfg.autoClosePairs = s.value("editor/autoClosePairs", true).toBool();
    cfg.customPythonPath = s.value("python/interpreterPath", "").toString();
    return cfg;
}

void EditorSettings::save() const
{
    QSettings s("AB Software Group", "ChazarIDE");
    s.setValue("editor/fontFamily", fontFamily);
    s.setValue("editor/fontSize", fontSize);
    s.setValue("editor/tabSpaces", tabSpaces);
    s.setValue("editor/autoClosePairs", autoClosePairs);
    s.setValue("python/interpreterPath", customPythonPath);
}

QFont EditorSettings::toFont() const
{
    QFont f(fontFamily, fontSize);
    f.setStyleHint(QFont::Monospace);
    return f;
}

SettingsDialog::SettingsDialog(const EditorSettings &current, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Configuración de ChazarIDE");
    setMinimumWidth(380);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout();

    m_fontCombo = new QFontComboBox(this);
    m_fontCombo->setFontFilters(QFontComboBox::MonospacedFonts);
    m_fontCombo->setCurrentFont(QFont(current.fontFamily));

    m_fontSizeSpin = new QSpinBox(this);
    m_fontSizeSpin->setRange(8, 32);
    m_fontSizeSpin->setValue(current.fontSize);
    m_fontSizeSpin->setSuffix(" pt");

    m_tabSpacesSpin = new QSpinBox(this);
    m_tabSpacesSpin->setRange(2, 8);
    m_tabSpacesSpin->setValue(current.tabSpaces);
    m_tabSpacesSpin->setSuffix(" espacios");

    m_autoCloseCheck = new QCheckBox("Autocerrar paréntesis, corchetes y comillas", this);
    m_autoCloseCheck->setChecked(current.autoClosePairs);

    m_pythonPathEdit = new QLineEdit(current.customPythonPath, this);
    m_pythonPathEdit->setPlaceholderText("Detección automática del sistema");
    QPushButton *browseBtn = new QPushButton("Examinar...", this);
    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        QString path = QFileDialog::getOpenFileName(this, "Seleccionar intérprete de Python");
        if (!path.isEmpty()) {
            m_pythonPathEdit->setText(path);
        }
    });
    QHBoxLayout *pyRow = new QHBoxLayout();
    pyRow->setContentsMargins(0, 0, 0, 0);
    pyRow->addWidget(m_pythonPathEdit);
    pyRow->addWidget(browseBtn);

    form->addRow("Tipografía:", m_fontCombo);
    form->addRow("Tamaño de letra:", m_fontSizeSpin);
    form->addRow("Tabulación:", m_tabSpacesSpin);
    form->addRow("", m_autoCloseCheck);
    form->addRow("Intérprete Python:", pyRow);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    mainLayout->addLayout(form);
    mainLayout->addWidget(buttons);
}

EditorSettings SettingsDialog::selectedSettings() const
{
    EditorSettings cfg;
    cfg.fontFamily = m_fontCombo->currentFont().family();
    cfg.fontSize = m_fontSizeSpin->value();
    cfg.tabSpaces = m_tabSpacesSpin->value();
    cfg.autoClosePairs = m_autoCloseCheck->isChecked();
    cfg.customPythonPath = m_pythonPathEdit->text().trimmed();
    return cfg;
}
