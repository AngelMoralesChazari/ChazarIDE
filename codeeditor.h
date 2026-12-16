#ifndef CODEEDITOR_H
#define CODEEDITOR_H

#include <QPlainTextEdit>
#include <QVector>
#include "pythonanalyzer.h"

class PythonSyntaxHighlighter;

class QPaintEvent;
class QResizeEvent;
class QSize;
class QWidget;
class QKeyEvent;

class LineNumberArea;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit CodeEditor(QWidget *parent = nullptr);

    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int lineNumberAreaWidth();

    QString currentFilePath() const { return m_filePath; }
    void setCurrentFilePath(const QString &path) { m_filePath = path; }

    void setDiagnostics(const QVector<Diagnostic> &diagnostics);
    const QVector<Diagnostic>& diagnostics() const { return m_diagnostics; }

    void setHighlighter(PythonSyntaxHighlighter *highlighter) { m_highlighter = highlighter; }
    PythonSyntaxHighlighter* highlighter() const { return m_highlighter; }

    void applySettings(const QFont &font, int tabSpaces, bool autoClosePairs);
    void toggleComment();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateExtraSelections();
    void updateLineNumberArea(const QRect &rect, int dy);

private:
    QWidget *lineNumberArea;
    QString m_filePath;
    QVector<Diagnostic> m_diagnostics;
    PythonSyntaxHighlighter *m_highlighter = nullptr;
    int m_tabSpaces = 4;
    bool m_autoClosePairs = true;
};

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor) : QWidget(editor), codeEditor(editor)
    {}

    QSize sizeHint() const override
    {
        return QSize(codeEditor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        codeEditor->lineNumberAreaPaintEvent(event);
    }

private:
    CodeEditor *codeEditor;
};

#endif // CODEEDITOR_H
