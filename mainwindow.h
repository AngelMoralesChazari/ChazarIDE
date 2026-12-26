#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QFileSystemModel>
#include <QFileIconProvider>
#include <QProcess>
#include <QTimer>
#include <QPointer>
#include <QStackedWidget>
#include "codeeditor.h"
#include "pythonanalyzer.h"
#include "terminalwidget.h"
#include "settingsdialog.h"

class QLabel;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class ChazarFileIconProvider : public QFileIconProvider
{
public:
    QIcon icon(const QFileInfo &info) const override;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void on_action_Nuevo_archivo_triggered();
    void on_action_Abrir_archivo_triggered();
    void on_action_Guardar_triggered();
    void on_action_Guardar_como_2_triggered();
    void on_action_Salir_2_triggered();

    void on_action_Compilar_triggered();
    void on_action_Ejecutar_programa_triggered();
    void on_action_Compilar_y_Ejecutar_triggered();

    void openFolderDialog();
    void closeFolder();
    void saveAllFiles();
    void openSettingsDialog();
    void findInCurrentEditor();
    void adjustFontSize(int delta, bool reset = false);
    void refreshExplorer();
    void createNewFileInDir(const QString &dirPath);
    void createNewFolderInDir(const QString &dirPath);
    void deleteSelectedPath(const QModelIndex &index);
    void renameSelectedPath(const QModelIndex &index);

    void on_treeView_doubleClicked(const QModelIndex &index);
    void onTreeViewContextMenu(const QPoint &pos);
    void closeTab(int index);
    void onCurrentTabChanged(int index);

    void scheduleAnalysis();
    void runLiveAnalysis();
    void onAnalysisFinished(const QVector<Diagnostic> &diagnostics, const QVector<SyntaxToken> &tokens);

private:
    CodeEditor* currentEditor() const;
    CodeEditor* createNewEditor(const QString &title = "Sin título.py", const QString &filePath = "");
    void applySettingsToAllEditors();
    void refreshInterpreterInfo();
    void setupMenus();
    void openFileInTab(const QString &filePath);
    bool saveEditorFile(CodeEditor *editor, const QString &filePath);
    void updateTabAppearance(CodeEditor *editor);
    bool isPythonFile(const QString &filePath) const;
    QString selectedDirectoryPath() const;

    Ui::MainWindow *ui;
    TerminalWidget *terminal;
    QWidget *explorerPanel;
    QStackedWidget *explorerStack;
    QStackedWidget *editorStack;
    QLabel *interpStatusLabel;
    EditorSettings m_settings;
    QFileSystemModel *fileModel;
    ChazarFileIconProvider *iconProvider;
    QProcess *runProcess;
    PythonAnalyzer *analyzer;
    QTimer *analysisTimer;
    QPointer<CodeEditor> analyzingEditor;
    QString currentWorkspacePath;
    QString currentRunningLanguage;
    QString m_pythonInterpreter;
    QString m_pythonVersion;
};

#endif // MAINWINDOW_H
