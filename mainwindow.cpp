#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "pythonsyntaxhighlighter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QMenu>
#include <QAction>
#include <QIcon>
#include <QToolButton>
#include <QHBoxLayout>

QIcon ChazarFileIconProvider::icon(const QFileInfo &info) const
{
    if (info.isFile() && info.suffix().compare("py", Qt::CaseInsensitive) == 0) {
        return QIcon(":/python.svg");
    }
    return QFileIconProvider::icon(info);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , runProcess(nullptr)
    , analyzer(new PythonAnalyzer(this))
    , analysisTimer(new QTimer(this))
{
    ui->setupUi(this);
    setWindowTitle("ChazarIDE");
    setWindowIcon(QIcon(":/ChazarIDEV1.svg"));

    // Configurar analizador en tiempo real (debounce de 400 ms)
    analysisTimer->setSingleShot(true);
    analysisTimer->setInterval(400);
    connect(analysisTimer, &QTimer::timeout, this, &MainWindow::runLiveAnalysis);
    connect(analyzer, &PythonAnalyzer::analysisFinished, this, &MainWindow::onAnalysisFinished);

    // Configurar pestañas cerrables y dinámicas
    ui->tabWidget->setTabsClosable(true);
    connect(ui->tabWidget, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(ui->tabWidget, &QTabWidget::currentChanged, this, &MainWindow::onCurrentTabChanged);

    while (ui->tabWidget->count() > 0) {
        QWidget *widget = ui->tabWidget->widget(0);
        ui->tabWidget->removeTab(0);
        delete widget;
    }

    // Configurar explorador de archivos con icono personalizado de Python
    currentWorkspacePath = QDir::currentPath();
    fileModel = new QFileSystemModel(this);
    iconProvider = new ChazarFileIconProvider();
    fileModel->setIconProvider(iconProvider);
    fileModel->setRootPath(QDir::homePath());
    fileModel->setFilter(QDir::NoDotAndDotDot | QDir::AllDirs | QDir::Files);

    ui->treeView->setModel(fileModel);
    ui->treeView->setRootIndex(fileModel->index(currentWorkspacePath));
    ui->treeView->hideColumn(1);
    ui->treeView->hideColumn(2);
    ui->treeView->hideColumn(3);
    ui->treeView->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(ui->treeView, &QTreeView::doubleClicked, this, &MainWindow::on_treeView_doubleClicked);
    connect(ui->treeView, &QTreeView::customContextMenuRequested, this, &MainWindow::onTreeViewContextMenu);

    // Agregar acciones de Carpeta y Nueva carpeta solo al menú Archivo
    QAction *actionOpenFolder = new QAction(QIcon::fromTheme("folder-open"), "Abrir &carpeta...", this);
    actionOpenFolder->setShortcut(QKeySequence("Ctrl+Shift+O"));
    actionOpenFolder->setToolTip("Abrir carpeta de proyecto (Ctrl+Shift+O)");
    connect(actionOpenFolder, &QAction::triggered, this, &MainWindow::openFolderDialog);
    ui->menu_Archivo->insertAction(ui->action_Guardar, actionOpenFolder);
    ui->menu_Archivo->insertSeparator(ui->action_Guardar);

    QAction *actionNewFolder = new QAction(QIcon::fromTheme("folder-new"), "Nueva &carpeta...", this);
    connect(actionNewFolder, &QAction::triggered, [this]() {
        createNewFolderInDir(selectedDirectoryPath());
    });
    ui->menu_Archivo->insertAction(ui->action_Abrir_archivo, actionNewFolder);
    ui->menu_Archivo->insertSeparator(ui->action_Abrir_archivo);

    // Ocultar la barra de herramientas inferior y colocar Analizar/Ejecutar en la esquina derecha del menú
    ui->action_Compilar->setIcon(QIcon(":/analyze.svg"));
    ui->action_Ejecutar_programa->setIcon(QIcon(":/play.svg"));

    removeToolBar(ui->toolBar);
    ui->toolBar->hide();

    QWidget *cornerWidget = new QWidget(this);
    QHBoxLayout *cornerLayout = new QHBoxLayout(cornerWidget);
    cornerLayout->setContentsMargins(0, 0, 6, 0);
    cornerLayout->setSpacing(4);

    QToolButton *analyzeBtn = new QToolButton(cornerWidget);
    analyzeBtn->setDefaultAction(ui->action_Compilar);
    analyzeBtn->setAutoRaise(true);
    analyzeBtn->setIconSize(QSize(18, 18));

    QToolButton *runBtn = new QToolButton(cornerWidget);
    runBtn->setDefaultAction(ui->action_Ejecutar_programa);
    runBtn->setAutoRaise(true);
    runBtn->setIconSize(QSize(18, 18));

    cornerLayout->addWidget(analyzeBtn);
    cornerLayout->addWidget(runBtn);
    ui->menubar->setCornerWidget(cornerWidget, Qt::TopRightCorner);

    // Reemplazar plainTextEdit por TerminalWidget interactivo (acepta entrada de teclado)
    terminal = new TerminalWidget(this);
    terminal->setMinimumSize(0, 60);
    ui->splitter->replaceWidget(1, terminal);
    ui->plainTextEdit->deleteLater();

    connect(terminal, &TerminalWidget::inputSubmitted, this, [this](const QString &text) {
        if (runProcess && runProcess->state() == QProcess::Running) {
            runProcess->write(text.toUtf8());
        }
    });

    // Proporciones de los paneles
    ui->splitter_2->setSizes({240, 760});
    ui->splitter->setSizes({440, 160});

    // Pestaña inicial con plantilla en Python
    CodeEditor *defaultEditor = createNewEditor("script.py");
    defaultEditor->setPlainText(
        "# Bienvenido a ChazarIDE\n"
        "# Escribe tu codigo Python aqui\n\n"
        "print(\"Hola Mundo\")\n"
    );
}

MainWindow::~MainWindow()
{
    if (runProcess && runProcess->state() == QProcess::Running) {
        runProcess->kill();
        runProcess->waitForFinished(1000);
    }
    delete iconProvider;
    delete ui;
}

bool MainWindow::isPythonFile(const QString &filePath) const
{
    if (filePath.isEmpty()) return true; // Sin título por defecto es Python
    return QFileInfo(filePath).suffix().compare("py", Qt::CaseInsensitive) == 0;
}

CodeEditor* MainWindow::currentEditor() const
{
    return qobject_cast<CodeEditor*>(ui->tabWidget->currentWidget());
}

void MainWindow::updateTabAppearance(CodeEditor *editor)
{
    if (!editor) return;
    int idx = ui->tabWidget->indexOf(editor);
    if (idx == -1) return;

    QString path = editor->currentFilePath();
    if (path.isEmpty()) {
        ui->tabWidget->setTabIcon(idx, QIcon(":/python.svg"));
    } else {
        ui->tabWidget->setTabText(idx, QFileInfo(path).fileName());
        if (isPythonFile(path)) {
            ui->tabWidget->setTabIcon(idx, QIcon(":/python.svg"));
        } else {
            ui->tabWidget->setTabIcon(idx, QFileIconProvider().icon(QFileInfo(path)));
        }
    }
}

CodeEditor* MainWindow::createNewEditor(const QString &title, const QString &filePath)
{
    CodeEditor *editor = new CodeEditor(this);
    editor->setCurrentFilePath(filePath);

    if (isPythonFile(filePath.isEmpty() ? title : filePath)) {
        new PythonSyntaxHighlighter(editor->document());
    }

    connect(editor, &QPlainTextEdit::textChanged, this, &MainWindow::scheduleAnalysis);

    int index = ui->tabWidget->addTab(editor, title);
    ui->tabWidget->setCurrentIndex(index);
    updateTabAppearance(editor);
    editor->setFocus();
    scheduleAnalysis();
    return editor;
}

void MainWindow::openFileInTab(const QString &filePath)
{
    // Si ya está abierto en alguna pestaña, cambiar a ella
    for (int i = 0; i < ui->tabWidget->count(); ++i) {
        CodeEditor *ed = qobject_cast<CodeEditor*>(ui->tabWidget->widget(i));
        if (ed && ed->currentFilePath() == filePath) {
            ui->tabWidget->setCurrentIndex(i);
            return;
        }
    }

    QFile file(filePath);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        CodeEditor *editor = createNewEditor(QFileInfo(filePath).fileName(), filePath);
        editor->setPlainText(in.readAll());
        file.close();
    } else {
        QMessageBox::warning(this, "Error", "No se pudo abrir el archivo:\n" + filePath);
    }
}

void MainWindow::closeTab(int index)
{
    QWidget *widget = ui->tabWidget->widget(index);
    ui->tabWidget->removeTab(index);
    delete widget;

    if (ui->tabWidget->count() == 0) {
        createNewEditor();
    }
}

void MainWindow::onCurrentTabChanged(int /*index*/)
{
    scheduleAnalysis();
}

void MainWindow::scheduleAnalysis()
{
    analysisTimer->start();
}

void MainWindow::runLiveAnalysis()
{
    CodeEditor *editor = currentEditor();
    if (!editor) return;

    QString targetName = editor->currentFilePath();
    if (targetName.isEmpty()) {
        int idx = ui->tabWidget->indexOf(editor);
        targetName = (idx != -1) ? ui->tabWidget->tabText(idx) : "script.py";
    }

    if (!isPythonFile(targetName)) {
        editor->setDiagnostics({});
        ui->statusbar->showMessage("Listo", 2000);
        return;
    }

    analyzingEditor = editor;
    analyzer->analyze(editor->toPlainText());
}

void MainWindow::onAnalysisFinished(const QVector<Diagnostic> &diagnostics)
{
    if (!analyzingEditor) return;
    analyzingEditor->setDiagnostics(diagnostics);

    int errors = 0;
    int warnings = 0;
    for (const Diagnostic &d : diagnostics) {
        if (d.severity == Diagnostic::Severity::Error) ++errors;
        else ++warnings;
    }

    if (errors == 0 && warnings == 0) {
        ui->statusbar->showMessage("Python: Sin errores léxicos, sintácticos ni semánticos ✓");
    } else {
        QString firstMsg;
        if (!diagnostics.isEmpty()) {
            const Diagnostic &first = diagnostics.first();
            firstMsg = QString(" | Línea %1 [%2]: %3")
                           .arg(first.line)
                           .arg(first.categoryLabel())
                           .arg(first.message);
        }
        ui->statusbar->showMessage(
            QString("Python: %1 error(es), %2 advertencia(s)%3").arg(errors).arg(warnings).arg(firstMsg)
        );
    }
}

QString MainWindow::selectedDirectoryPath() const
{
    QModelIndex idx = ui->treeView->currentIndex();
    if (!idx.isValid()) return currentWorkspacePath;
    if (fileModel->isDir(idx)) return fileModel->filePath(idx);
    return QFileInfo(fileModel->filePath(idx)).absolutePath();
}

void MainWindow::openFolderDialog()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Abrir Carpeta de Proyecto", currentWorkspacePath);
    if (!dir.isEmpty()) {
        currentWorkspacePath = dir;
        ui->treeView->setRootIndex(fileModel->index(dir));
        ui->statusbar->showMessage("Carpeta abierta: " + dir, 3000);
    }
}

void MainWindow::createNewFileInDir(const QString &dirPath)
{
    bool ok = false;
    QString fileName = QInputDialog::getText(
        this, "Nuevo archivo",
        "Nombre del archivo (ej. main.py, app.cpp):",
        QLineEdit::Normal, "nuevo.py", &ok
    );
    if (!ok || fileName.trimmed().isEmpty()) return;

    QString fullPath = QDir(dirPath).filePath(fileName.trimmed());
    if (QFile::exists(fullPath)) {
        QMessageBox::warning(this, "Archivo existente", "Ya existe un archivo con ese nombre.");
        return;
    }

    QFile file(fullPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.close();
        openFileInTab(fullPath);
    } else {
        QMessageBox::warning(this, "Error", "No se pudo crear el archivo:\n" + fullPath);
    }
}

void MainWindow::createNewFolderInDir(const QString &dirPath)
{
    bool ok = false;
    QString folderName = QInputDialog::getText(
        this, "Nueva carpeta",
        "Nombre de la carpeta:",
        QLineEdit::Normal, "nueva_carpeta", &ok
    );
    if (!ok || folderName.trimmed().isEmpty()) return;

    QDir dir(dirPath);
    if (!dir.mkdir(folderName.trimmed())) {
        QMessageBox::warning(this, "Error", "No se pudo crear la carpeta (puede que ya exista).");
    }
}

void MainWindow::deleteSelectedPath(const QModelIndex &index)
{
    if (!index.isValid()) return;
    QString path = fileModel->filePath(index);
    QString name = QFileInfo(path).fileName();

    auto reply = QMessageBox::question(
        this, "Eliminar",
        QString("¿Seguro que deseas eliminar '%1' de forma permanente?").arg(name),
        QMessageBox::Yes | QMessageBox::No
    );
    if (reply != QMessageBox::Yes) return;

    // Cerrar pestaña si el archivo estaba abierto
    for (int i = ui->tabWidget->count() - 1; i >= 0; --i) {
        CodeEditor *ed = qobject_cast<CodeEditor*>(ui->tabWidget->widget(i));
        if (ed && ed->currentFilePath() == path) {
            closeTab(i);
        }
    }

    bool ok = false;
    if (fileModel->isDir(index)) {
        ok = QDir(path).removeRecursively();
    } else {
        ok = QFile::remove(path);
    }

    if (!ok) {
        QMessageBox::warning(this, "Error", "No se pudo eliminar: " + path);
    }
}

void MainWindow::renameSelectedPath(const QModelIndex &index)
{
    if (!index.isValid()) return;
    QString oldPath = fileModel->filePath(index);
    QFileInfo info(oldPath);

    bool ok = false;
    QString newName = QInputDialog::getText(
        this, "Renombrar", "Nuevo nombre:", QLineEdit::Normal, info.fileName(), &ok
    );
    if (!ok || newName.trimmed().isEmpty() || newName.trimmed() == info.fileName()) return;

    QString newPath = QDir(info.absolutePath()).filePath(newName.trimmed());
    if (QFile::rename(oldPath, newPath)) {
        for (int i = 0; i < ui->tabWidget->count(); ++i) {
            CodeEditor *ed = qobject_cast<CodeEditor*>(ui->tabWidget->widget(i));
            if (ed && ed->currentFilePath() == oldPath) {
                ed->setCurrentFilePath(newPath);
                updateTabAppearance(ed);
            }
        }
    } else {
        QMessageBox::warning(this, "Error", "No se pudo renombrar el elemento.");
    }
}

void MainWindow::onTreeViewContextMenu(const QPoint &pos)
{
    QModelIndex index = ui->treeView->indexAt(pos);
    QString targetDir = index.isValid()
        ? (fileModel->isDir(index) ? fileModel->filePath(index) : QFileInfo(fileModel->filePath(index)).absolutePath())
        : currentWorkspacePath;

    QMenu menu(this);
    QAction *newFileAct = menu.addAction(QIcon::fromTheme("document-new"), "Nuevo archivo...");
    QAction *newFolderAct = menu.addAction(QIcon::fromTheme("folder-new"), "Nueva carpeta...");
    menu.addSeparator();
    QAction *openFolderAct = menu.addAction(QIcon::fromTheme("folder-open"), "Abrir carpeta...");

    QAction *renameAct = nullptr;
    QAction *deleteAct = nullptr;
    if (index.isValid()) {
        menu.addSeparator();
        renameAct = menu.addAction("Renombrar...");
        deleteAct = menu.addAction(QIcon::fromTheme("edit-delete"), "Eliminar");
    }

    QAction *chosen = menu.exec(ui->treeView->viewport()->mapToGlobal(pos));
    if (!chosen) return;

    if (chosen == newFileAct) createNewFileInDir(targetDir);
    else if (chosen == newFolderAct) createNewFolderInDir(targetDir);
    else if (chosen == openFolderAct) openFolderDialog();
    else if (chosen == renameAct) renameSelectedPath(index);
    else if (chosen == deleteAct) deleteSelectedPath(index);
}

void MainWindow::on_treeView_doubleClicked(const QModelIndex &index)
{
    if (!fileModel->isDir(index)) {
        openFileInTab(fileModel->filePath(index));
    }
}

void MainWindow::on_action_Nuevo_archivo_triggered()
{
    createNewFileInDir(selectedDirectoryPath());
}

void MainWindow::on_action_Abrir_archivo_triggered()
{
    QString filePath = QFileDialog::getOpenFileName(
        this, "Abrir Archivo", currentWorkspacePath,
        "Python Files (*.py);;C/C++ (*.cpp *.c *.h);;JavaScript (*.js);;Todos los archivos (*)"
    );
    if (!filePath.isEmpty()) {
        openFileInTab(filePath);
    }
}

bool MainWindow::saveEditorFile(CodeEditor *editor, const QString &filePath)
{
    if (!editor || filePath.isEmpty()) return false;

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Error", "No se pudo guardar el archivo en:\n" + filePath);
        return false;
    }

    QTextStream out(&file);
    out << editor->toPlainText();
    file.close();

    editor->setCurrentFilePath(filePath);
    updateTabAppearance(editor);
    return true;
}

void MainWindow::on_action_Guardar_triggered()
{
    CodeEditor *editor = currentEditor();
    if (!editor) return;

    if (editor->currentFilePath().isEmpty()) {
        on_action_Guardar_como_2_triggered();
    } else {
        saveEditorFile(editor, editor->currentFilePath());
        ui->statusbar->showMessage("Archivo guardado exitosamente.", 2000);
    }
}

void MainWindow::on_action_Guardar_como_2_triggered()
{
    CodeEditor *editor = currentEditor();
    if (!editor) return;

    QString filePath = QFileDialog::getSaveFileName(
        this, "Guardar como", currentWorkspacePath,
        "Python Files (*.py);;C/C++ (*.cpp *.c *.h);;JavaScript (*.js);;Todos los archivos (*)"
    );
    if (!filePath.isEmpty()) {
        saveEditorFile(editor, filePath);
        ui->statusbar->showMessage("Archivo guardado exitosamente.", 2000);
    }
}

void MainWindow::on_action_Salir_2_triggered()
{
    close();
}

void MainWindow::on_action_Compilar_triggered()
{
    CodeEditor *editor = currentEditor();
    if (!editor) return;

    // Mostrar análisis completo Léxico / Sintáctico / Semántico en la consola
    terminal->clearTerminal();
    terminal->appendOutput("=== Análisis Léxico, Sintáctico y Semántico (Python) ===\n");

    const QVector<Diagnostic> &diags = editor->diagnostics();
    if (diags.isEmpty()) {
        terminal->appendOutput("[✓] No se encontraron errores léxicos, sintácticos ni semánticos.\n");
    } else {
        for (const Diagnostic &d : diags) {
            QString sev = (d.severity == Diagnostic::Severity::Error) ? "ERROR" : "ADVERTENCIA";
            terminal->appendOutput(
                QString("[%1 - %2] Línea %3, Columna %4:\n   %5\n")
                    .arg(sev, d.categoryLabel())
                    .arg(d.line)
                    .arg(d.column)
                    .arg(d.message)
            );
        }
    }
}

void MainWindow::on_action_Ejecutar_programa_triggered()
{
    CodeEditor *editor = currentEditor();
    if (!editor) return;

    QString filePath = editor->currentFilePath();
    if (filePath.isEmpty()) {
        filePath = QDir::tempPath() + "/chazar_temp.py";
        QFile file(filePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << editor->toPlainText();
            file.close();
        }
    } else {
        saveEditorFile(editor, filePath);
    }

    QFileInfo info(filePath);
    QString ext = info.suffix().toLower();
    currentRunningLanguage = ext;

    terminal->clearTerminal();
    terminal->appendOutput(QString("=== Ejecutando: %1 ===\n\n").arg(info.fileName()));

    if (runProcess && runProcess->state() == QProcess::Running) {
        runProcess->kill();
        runProcess->waitForFinished(500);
    }

    runProcess = new QProcess(this);
    runProcess->setWorkingDirectory(info.absolutePath());

    QString *stderrBuffer = new QString();

    connect(runProcess, &QProcess::readyReadStandardOutput, [this]() {
        terminal->appendOutput(QString::fromUtf8(runProcess->readAllStandardOutput()));
    });

    connect(runProcess, &QProcess::readyReadStandardError, [this, stderrBuffer]() {
        QString err = QString::fromUtf8(runProcess->readAllStandardError());
        stderrBuffer->append(err);
        if (currentRunningLanguage != "py") {
            terminal->appendOutput(err);
        }
    });

    connect(runProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            [this, stderrBuffer](int exitCode, QProcess::ExitStatus /*status*/) {
        terminal->setProcessRunning(false);
        if (currentRunningLanguage == "py" && !stderrBuffer->trimmed().isEmpty()) {
            terminal->appendOutput(PythonAnalyzer::formatRuntimeError(*stderrBuffer));
        }
        delete stderrBuffer;
        terminal->appendOutput(QString("\n=== Proceso terminado (código %1) ===\n").arg(exitCode));
    });

    terminal->setProcessRunning(true);

    // Soporte multi-lenguaje: Python primero y otros lenguajes por extensión
    if (ext == "py" || ext.isEmpty()) {
        currentRunningLanguage = "py";
        runProcess->start("python3", QStringList() << "-u" << filePath);
    } else if (ext == "js") {
        runProcess->start("node", QStringList() << filePath);
    } else if (ext == "sh") {
        runProcess->start("bash", QStringList() << filePath);
    } else if (ext == "cpp" || ext == "cc" || ext == "cxx") {
        QString outBin = QDir::tempPath() + "/chazar_cpp_bin";
        QString cmd = QString("g++ \"%1\" -o \"%2\" && \"%2\"").arg(filePath, outBin);
        runProcess->start("bash", QStringList() << "-c" << cmd);
    } else if (ext == "c") {
        QString outBin = QDir::tempPath() + "/chazar_c_bin";
        QString cmd = QString("gcc \"%1\" -o \"%2\" && \"%2\"").arg(filePath, outBin);
        runProcess->start("bash", QStringList() << "-c" << cmd);
    } else if (ext == "go") {
        runProcess->start("go", QStringList() << "run" << filePath);
    } else if (ext == "rs") {
        QString outBin = QDir::tempPath() + "/chazar_rs_bin";
        QString cmd = QString("rustc \"%1\" -o \"%2\" && \"%2\"").arg(filePath, outBin);
        runProcess->start("bash", QStringList() << "-c" << cmd);
    } else {
        terminal->appendOutput("Extensión no reconocida automáticamente. Intentando ejecutar con bash...\n");
        runProcess->start("bash", QStringList() << filePath);
    }
}

void MainWindow::on_action_Compilar_y_Ejecutar_triggered()
{
    on_action_Ejecutar_programa_triggered();
}
