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
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>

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

    m_settings = EditorSettings::load();

    // Detectar intérprete de Python del sistema (o usar ruta configurada)
    interpStatusLabel = new QLabel(this);
    interpStatusLabel->setStyleSheet("padding: 0 8px; color: #333333; font-weight: 500;");
    ui->statusbar->addPermanentWidget(interpStatusLabel);
    refreshInterpreterInfo();

    // Configurar analizador en tiempo real (debounce de 150 ms)
    analysisTimer->setSingleShot(true);
    analysisTimer->setInterval(150);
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

    // Preparar modelo de archivos pero iniciar con el explorador en blanco hasta abrir carpeta
    currentWorkspacePath = QDir::homePath();
    fileModel = new QFileSystemModel(this);
    iconProvider = new ChazarFileIconProvider();
    fileModel->setIconProvider(iconProvider);
    fileModel->setRootPath(QDir::homePath());
    fileModel->setFilter(QDir::NoDotAndDotDot | QDir::AllDirs | QDir::Files);

    ui->treeView->setModel(nullptr);
    ui->treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    ui->treeView->setStyleSheet(
        "QTreeView {"
        "   background-color: #f3f3f3;"
        "   color: #333333;"
        "   border: none;"
        "}"
        "QTreeView::item:selected {"
        "   background-color: #d6ebff;"
        "   color: #000000;"
        "}"
        "QHeaderView::section {"
        "   background-color: #f3f3f3;"
        "   color: #555555;"
        "   border: none;"
        "   padding: 4px;"
        "}"
    );

    connect(ui->treeView, &QTreeView::doubleClicked, this, &MainWindow::on_treeView_doubleClicked);
    connect(ui->treeView, &QTreeView::customContextMenuRequested, this, &MainWindow::onTreeViewContextMenu);

    // Construir panel lateral del Explorador estilo VS Code en tema claro
    explorerPanel = new QWidget(this);
    explorerPanel->setMinimumWidth(140);
    explorerPanel->setStyleSheet("background-color: #f3f3f3; color: #333333;");
    QVBoxLayout *explorerLayout = new QVBoxLayout(explorerPanel);
    explorerLayout->setContentsMargins(0, 0, 0, 0);
    explorerLayout->setSpacing(0);

    QWidget *explorerHeader = new QWidget(explorerPanel);
    explorerHeader->setFixedHeight(30);
    explorerHeader->setStyleSheet("background-color: #f3f3f3; border-bottom: 1px solid #dddddd;");
    QHBoxLayout *headerLayout = new QHBoxLayout(explorerHeader);
    headerLayout->setContentsMargins(10, 0, 4, 0);
    headerLayout->setSpacing(2);

    QLabel *explorerTitle = new QLabel("EXPLORADOR", explorerHeader);
    explorerTitle->setStyleSheet("font-size: 11px; font-weight: bold; color: #555555; letter-spacing: 0.5px;");

    auto makeHeaderBtn = [explorerHeader](const QString &iconPath, const QString &tip) {
        QToolButton *btn = new QToolButton(explorerHeader);
        btn->setIcon(QIcon(iconPath));
        btn->setIconSize(QSize(16, 16));
        btn->setAutoRaise(true);
        btn->setToolTip(tip);
        btn->setStyleSheet("QToolButton { border: none; padding: 3px; } QToolButton:hover { background-color: #e0e0e0; border-radius: 3px; }");
        return btn;
    };

    QToolButton *btnNewFile = makeHeaderBtn(":/new_file.svg", "Nuevo archivo...");
    QToolButton *btnNewFolder = makeHeaderBtn(":/new_folder.svg", "Nueva carpeta...");
    QToolButton *btnRefresh = makeHeaderBtn(":/refresh.svg", "Recargar explorador");

    connect(btnNewFile, &QToolButton::clicked, this, &MainWindow::on_action_Nuevo_archivo_triggered);
    connect(btnNewFolder, &QToolButton::clicked, this, [this]() {
        if (!ui->treeView->model()) {
            QMessageBox::information(this, "Sin carpeta abierta", "Primero abre una carpeta de proyecto para crear una subcarpeta.");
            openFolderDialog();
            return;
        }
        createNewFolderInDir(selectedDirectoryPath());
    });
    connect(btnRefresh, &QToolButton::clicked, this, &MainWindow::refreshExplorer);

    headerLayout->addWidget(explorerTitle);
    headerLayout->addStretch();
    headerLayout->addWidget(btnNewFile);
    headerLayout->addWidget(btnNewFolder);
    headerLayout->addWidget(btnRefresh);

    explorerStack = new QStackedWidget(explorerPanel);
    QWidget *emptyExplorerPage = new QWidget(explorerStack);
    QVBoxLayout *emptyExpLayout = new QVBoxLayout(emptyExplorerPage);
    emptyExpLayout->setContentsMargins(14, 18, 14, 14);
    emptyExpLayout->setSpacing(10);

    QLabel *noFolderLbl = new QLabel("Aún no has abierto ninguna carpeta.", emptyExplorerPage);
    noFolderLbl->setWordWrap(true);
    noFolderLbl->setStyleSheet("color: #666666; font-size: 12px;");

    QPushButton *openFolderBtn = new QPushButton("Abrir carpeta", emptyExplorerPage);
    openFolderBtn->setCursor(Qt::PointingHandCursor);
    openFolderBtn->setStyleSheet(
        "QPushButton { background-color: #0e639c; color: #ffffff; border: none; padding: 6px 12px; border-radius: 3px; font-weight: bold; }"
        "QPushButton:hover { background-color: #1177bb; }"
    );
    connect(openFolderBtn, &QPushButton::clicked, this, &MainWindow::openFolderDialog);

    emptyExpLayout->addWidget(noFolderLbl);
    emptyExpLayout->addWidget(openFolderBtn);
    emptyExpLayout->addStretch();

    explorerStack->addWidget(emptyExplorerPage); // índice 0: sin carpeta abierta
    ui->splitter_2->insertWidget(0, explorerPanel);
    explorerStack->addWidget(ui->treeView);      // índice 1: árbol de archivos

    explorerLayout->addWidget(explorerHeader);
    explorerLayout->addWidget(explorerStack);
    ui->splitter_2->setStretchFactor(0, 0);
    ui->splitter_2->setStretchFactor(1, 1);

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

    // Envolver tabWidget en QStackedWidget para mostrar pantalla de bienvenida cuando no hay archivos abiertos
    editorStack = new QStackedWidget(this);
    QWidget *welcomePage = new QWidget(editorStack);
    welcomePage->setStyleSheet("background-color: #ffffff; color: #222222;");
    QVBoxLayout *welcomeLayout = new QVBoxLayout(welcomePage);
    welcomeLayout->setAlignment(Qt::AlignCenter);
    welcomeLayout->setSpacing(12);

    QLabel *welcomeTitle = new QLabel("ChazarIDE", welcomePage);
    welcomeTitle->setAlignment(Qt::AlignCenter);
    welcomeTitle->setStyleSheet("font-size: 28px; font-weight: bold; color: #222222;");

    QLabel *welcomeSub = new QLabel("Crea un archivo o abre una carpeta para comenzar", welcomePage);
    welcomeSub->setAlignment(Qt::AlignCenter);
    welcomeSub->setStyleSheet("font-size: 13px; color: #666666;");

    QHBoxLayout *quickBtnsLayout = new QHBoxLayout();
    quickBtnsLayout->setSpacing(10);
    auto makeQuickBtn = [welcomePage](const QString &text) {
        QPushButton *b = new QPushButton(text, welcomePage);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(
            "QPushButton { background-color: #f3f3f3; color: #222222; border: 1px solid #cccccc; padding: 7px 14px; border-radius: 4px; }"
            "QPushButton:hover { background-color: #e5e5e5; color: #000000; }"
        );
        return b;
    };
    QPushButton *wNewFile = makeQuickBtn("Nuevo archivo (Ctrl+N)");
    QPushButton *wOpenFile = makeQuickBtn("Abrir archivo (Ctrl+O)");
    QPushButton *wOpenFolder = makeQuickBtn("Abrir carpeta (Ctrl+Shift+O)");
    connect(wNewFile, &QPushButton::clicked, this, &MainWindow::on_action_Nuevo_archivo_triggered);
    connect(wOpenFile, &QPushButton::clicked, this, &MainWindow::on_action_Abrir_archivo_triggered);
    connect(wOpenFolder, &QPushButton::clicked, this, &MainWindow::openFolderDialog);

    quickBtnsLayout->addWidget(wNewFile);
    quickBtnsLayout->addWidget(wOpenFile);
    quickBtnsLayout->addWidget(wOpenFolder);

    welcomeLayout->addWidget(welcomeTitle);
    welcomeLayout->addWidget(welcomeSub);
    welcomeLayout->addLayout(quickBtnsLayout);

    editorStack->addWidget(welcomePage);   // índice 0: sin pestañas
    ui->splitter->insertWidget(0, editorStack);
    editorStack->addWidget(ui->tabWidget); // índice 1: con archivos abiertos
    ui->splitter->setStretchFactor(0, 1);
    ui->splitter->setStretchFactor(1, 0);

    // Hacer divisores visibles y fáciles de arrastrar, y permitir redimensionar la ventana libremente
    setMinimumSize(640, 420);
    ui->statusbar->setSizeGripEnabled(true);
    const QString splitterStyle =
        "QSplitter::handle { background-color: #dcdcdc; }"
        "QSplitter::handle:hover { background-color: #0e639c; }";
    ui->splitter->setHandleWidth(5);
    ui->splitter_2->setHandleWidth(5);
    ui->splitter->setStyleSheet(splitterStyle);
    ui->splitter_2->setStyleSheet(splitterStyle);

    // Proporciones iniciales (o restaurar tamaño guardado)
    ui->splitter_2->setSizes({240, 760});
    ui->splitter->setSizes({440, 160});
    QSettings winSettings("AB Software Group", "ChazarIDE");
    if (winSettings.contains("window/geometry")) {
        restoreGeometry(winSettings.value("window/geometry").toByteArray());
    }
    if (winSettings.contains("window/splitterH")) {
        ui->splitter_2->restoreState(winSettings.value("window/splitterH").toByteArray());
    }
    if (winSettings.contains("window/splitterV")) {
        ui->splitter->restoreState(winSettings.value("window/splitterV").toByteArray());
    }

    // Configurar menús completos (Archivo, Editar, Ver, Ejecutar, Ayuda)
    setupMenus();

    // Iniciar sin ninguna pestaña de archivo abierta (como VS Code)
    editorStack->setCurrentIndex(0);

    if (m_pythonInterpreter.isEmpty()) {
        ui->statusbar->showMessage("Advertencia: No se detectó un intérprete real de Python en el sistema.");
    } else {
        ui->statusbar->showMessage(QString("%1 detectado correctamente").arg(m_pythonVersion), 4000);
    }
}

MainWindow::~MainWindow()
{
    QSettings winSettings("AB Software Group", "ChazarIDE");
    winSettings.setValue("window/geometry", saveGeometry());
    winSettings.setValue("window/splitterH", ui->splitter_2->saveState());
    winSettings.setValue("window/splitterV", ui->splitter->saveState());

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
    editor->applySettings(m_settings.toFont(), m_settings.tabSpaces, m_settings.autoClosePairs);

    if (isPythonFile(filePath.isEmpty() ? title : filePath)) {
        editor->setHighlighter(new PythonSyntaxHighlighter(editor->document()));
    }

    connect(editor, &QPlainTextEdit::textChanged, this, &MainWindow::scheduleAnalysis);

    int index = ui->tabWidget->addTab(editor, title);
    ui->tabWidget->setCurrentIndex(index);
    editorStack->setCurrentIndex(1);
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
        editorStack->setCurrentIndex(0);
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

void MainWindow::onAnalysisFinished(const QVector<Diagnostic> &diagnostics, const QVector<SyntaxToken> &tokens)
{
    if (!analyzingEditor) return;
    analyzingEditor->setDiagnostics(diagnostics);
    if (analyzingEditor->highlighter()) {
        analyzingEditor->highlighter()->setTokens(tokens);
    }

    int errors = 0;
    int warnings = 0;
    for (const Diagnostic &d : diagnostics) {
        if (d.severity == Diagnostic::Severity::Error) ++errors;
        else ++warnings;
    }

    QString interpLabel = m_pythonVersion.isEmpty() ? "Python" : m_pythonVersion;

    if (errors == 0 && warnings == 0) {
        ui->statusbar->showMessage(interpLabel + ": Sin errores léxicos, sintácticos ni semánticos ✓");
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
            QString("%1: %2 error(es), %3 advertencia(s)%4").arg(interpLabel).arg(errors).arg(warnings).arg(firstMsg)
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
        if (!ui->treeView->model()) {
            ui->treeView->setModel(fileModel);
            ui->treeView->hideColumn(1);
            ui->treeView->hideColumn(2);
            ui->treeView->hideColumn(3);
        }
        ui->treeView->setRootIndex(fileModel->index(dir));
        explorerStack->setCurrentIndex(1);
        ui->statusbar->showMessage("Carpeta abierta: " + dir, 3000);
    }
}

void MainWindow::closeFolder()
{
    ui->treeView->setModel(nullptr);
    currentWorkspacePath = QDir::homePath();
    explorerStack->setCurrentIndex(0);
    ui->statusbar->showMessage("Carpeta cerrada.", 2000);
}

void MainWindow::saveAllFiles()
{
    int savedCount = 0;
    for (int i = 0; i < ui->tabWidget->count(); ++i) {
        CodeEditor *ed = qobject_cast<CodeEditor*>(ui->tabWidget->widget(i));
        if (ed && !ed->currentFilePath().isEmpty()) {
            if (saveEditorFile(ed, ed->currentFilePath())) {
                ++savedCount;
            }
        }
    }
    ui->statusbar->showMessage(QString("%1 archivo(s) guardado(s).").arg(savedCount), 2000);
}

void MainWindow::applySettingsToAllEditors()
{
    for (int i = 0; i < ui->tabWidget->count(); ++i) {
        CodeEditor *ed = qobject_cast<CodeEditor*>(ui->tabWidget->widget(i));
        if (ed) {
            ed->applySettings(m_settings.toFont(), m_settings.tabSpaces, m_settings.autoClosePairs);
        }
    }
}

void MainWindow::refreshInterpreterInfo()
{
    if (!m_settings.customPythonPath.isEmpty()) {
        m_pythonInterpreter = m_settings.customPythonPath;
    } else {
        m_pythonInterpreter = PythonAnalyzer::detectPythonInterpreter();
    }

    analyzer->setInterpreterPath(m_pythonInterpreter);
    m_pythonVersion = m_pythonInterpreter.isEmpty() ? QString() : PythonAnalyzer::pythonVersion(m_pythonInterpreter);

    if (m_pythonInterpreter.isEmpty()) {
        interpStatusLabel->setText("Python: No detectado");
    } else {
        QString ver = m_pythonVersion.isEmpty() ? "Python" : m_pythonVersion;
        interpStatusLabel->setText(QString("%1 (%2)").arg(ver, m_pythonInterpreter));
    }
}

void MainWindow::openSettingsDialog()
{
    SettingsDialog dlg(m_settings, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_settings = dlg.selectedSettings();
        m_settings.save();
        applySettingsToAllEditors();
        refreshInterpreterInfo();
        scheduleAnalysis();
        ui->statusbar->showMessage("Configuración aplicada y guardada.", 2500);
    }
}

void MainWindow::adjustFontSize(int delta, bool reset)
{
    m_settings.fontSize = reset ? 11 : qBound(8, m_settings.fontSize + delta, 32);
    m_settings.save();
    applySettingsToAllEditors();
    ui->statusbar->showMessage(QString("Tamaño de letra: %1 pt").arg(m_settings.fontSize), 1500);
}

void MainWindow::findInCurrentEditor()
{
    CodeEditor *editor = currentEditor();
    if (!editor) return;

    bool ok = false;
    QString query = QInputDialog::getText(this, "Buscar en archivo", "Texto a buscar:", QLineEdit::Normal, "", &ok);
    if (!ok || query.isEmpty()) return;

    if (!editor->find(query)) {
        // Si llegó al final, buscar desde el principio
        QTextCursor c = editor->textCursor();
        c.movePosition(QTextCursor::Start);
        editor->setTextCursor(c);
        if (!editor->find(query)) {
            ui->statusbar->showMessage(QString("No se encontró '%1'.").arg(query), 2500);
        }
    }
}

void MainWindow::setupMenus()
{
    // Completar menú Archivo
    QAction *closeFolderAct = new QAction("Cerrar carpeta", this);
    connect(closeFolderAct, &QAction::triggered, this, &MainWindow::closeFolder);
    ui->menu_Archivo->insertAction(ui->action_Guardar, closeFolderAct);
    ui->menu_Archivo->insertSeparator(ui->action_Guardar);

    QAction *saveAllAct = new QAction("Guardar todo", this);
    saveAllAct->setShortcut(QKeySequence("Ctrl+Alt+S"));
    connect(saveAllAct, &QAction::triggered, this, &MainWindow::saveAllFiles);
    ui->menu_Archivo->insertAction(ui->action_Salir_2, saveAllAct);

    ui->menu_Archivo->insertSeparator(ui->action_Salir_2);
    QAction *settingsAct = new QAction("Configuración...", this);
    settingsAct->setShortcut(QKeySequence("Ctrl+,"));
    connect(settingsAct, &QAction::triggered, this, &MainWindow::openSettingsDialog);
    ui->menu_Archivo->insertAction(ui->action_Salir_2, settingsAct);
    ui->menu_Archivo->insertSeparator(ui->action_Salir_2);

    // Menú Editar
    QMenu *menuEditar = new QMenu("&Editar", this);
    QAction *undoAct = menuEditar->addAction("Deshacer", QKeySequence::Undo, [this]() { if (auto *e = currentEditor()) e->undo(); });
    QAction *redoAct = menuEditar->addAction("Rehacer", QKeySequence::Redo, [this]() { if (auto *e = currentEditor()) e->redo(); });
    Q_UNUSED(undoAct);
    Q_UNUSED(redoAct);
    menuEditar->addSeparator();
    menuEditar->addAction("Cortar", QKeySequence::Cut, [this]() { if (auto *e = currentEditor()) e->cut(); });
    menuEditar->addAction("Copiar", QKeySequence::Copy, [this]() { if (auto *e = currentEditor()) e->copy(); });
    menuEditar->addAction("Pegar", QKeySequence::Paste, [this]() { if (auto *e = currentEditor()) e->paste(); });
    menuEditar->addAction("Seleccionar todo", QKeySequence::SelectAll, [this]() { if (auto *e = currentEditor()) e->selectAll(); });
    menuEditar->addSeparator();
    menuEditar->addAction("Buscar en archivo...", QKeySequence::Find, this, &MainWindow::findInCurrentEditor);
    menuEditar->addAction("Comentar / Descomentar línea", QKeySequence("Ctrl+/"), [this]() {
        if (auto *e = currentEditor()) e->toggleComment();
    });

    // Menú Ver
    QMenu *menuVer = new QMenu("&Ver", this);
    QAction *toggleExplorerAct = menuVer->addAction("Mostrar / Ocultar Explorador", QKeySequence("Ctrl+B"), [this]() {
        explorerPanel->setVisible(!explorerPanel->isVisible());
    });
    toggleExplorerAct->setCheckable(true);
    toggleExplorerAct->setChecked(true);

    QAction *toggleTermAct = menuVer->addAction("Mostrar / Ocultar Terminal", QKeySequence("Ctrl+J"), [this]() {
        terminal->setVisible(!terminal->isVisible());
    });
    toggleTermAct->setCheckable(true);
    toggleTermAct->setChecked(true);

    menuVer->addSeparator();
    menuVer->addAction("Aumentar tamaño de letra", QKeySequence("Ctrl++"), [this]() { adjustFontSize(1); });
    menuVer->addAction("Reducir tamaño de letra", QKeySequence("Ctrl+-"), [this]() { adjustFontSize(-1); });
    menuVer->addAction("Restablecer tamaño de letra", QKeySequence("Ctrl+0"), [this]() { adjustFontSize(0, true); });

    // Agregar Editar y Ver antes de Ejecutar
    ui->menubar->insertMenu(ui->menu_Ejecutar->menuAction(), menuEditar);
    ui->menubar->insertMenu(ui->menu_Ejecutar->menuAction(), menuVer);

    // Completar menú Ejecutar
    ui->menu_Ejecutar->addSeparator();
    ui->menu_Ejecutar->addAction("Limpiar terminal", QKeySequence("Ctrl+L"), [this]() {
        terminal->clearTerminal();
    });

    // Menú Ayuda
    QMenu *menuAyuda = new QMenu("A&yuda", this);
    menuAyuda->addAction("Acerca de ChazarIDE", [this]() {
        QString pyInfo = m_pythonInterpreter.isEmpty()
            ? "No detectado"
            : QString("%1 (%2)").arg(m_pythonVersion, m_pythonInterpreter);
        QMessageBox::about(
            this,
            "Acerca de ChazarIDE",
            QString("<h3>ChazarIDE v0.1.0-beta</h3>"
                    "<p>Desarrollado por <b>AB Software Group</b></p>"
                    "<p>IDE ligero en C++/Qt6 con análisis léxico, sintáctico y semántico para Python.</p>"
                    "<p><b>Intérprete Python:</b> %1</p>").arg(pyInfo)
        );
    });
    ui->menubar->addMenu(menuAyuda);
}

void MainWindow::refreshExplorer()
{
    if (!ui->treeView->model()) return;
    QString currentRoot = currentWorkspacePath;
    fileModel->setRootPath("");
    fileModel->setRootPath(currentRoot);
    ui->treeView->setRootIndex(fileModel->index(currentRoot));
    ui->statusbar->showMessage("Explorador actualizado.", 1500);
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
    if (!ui->treeView->model()) {
        // Sin carpeta abierta: crear pestaña nueva en blanco en memoria (como VS Code)
        createNewEditor("Sin título.py");
    } else {
        createNewFileInDir(selectedDirectoryPath());
    }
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
    QProcessEnvironment procEnv = QProcessEnvironment::systemEnvironment();
    procEnv.insert("PYTHONIOENCODING", "utf-8");
    procEnv.insert("PYTHONUTF8", "1");
    runProcess->setProcessEnvironment(procEnv);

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

    // Soporte multi-lenguaje: Python primero (usando el intérprete detectado) y otros lenguajes por extensión
    if (ext == "py" || ext.isEmpty()) {
        currentRunningLanguage = "py";
        if (m_pythonInterpreter.isEmpty()) {
            terminal->setProcessRunning(false);
            terminal->appendOutput(
                "❌ No se encontró un intérprete real de Python en este equipo.\n"
                "   • Ve a Archivo → Configuración... para seleccionar tu python.exe manualmente.\n"
                "   • O instala Python desde python.org marcando 'Add Python to PATH'.\n"
            );
            delete stderrBuffer;
            runProcess->deleteLater();
            runProcess = nullptr;
            return;
        }
        runProcess->start(m_pythonInterpreter, QStringList() << "-u" << filePath);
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
