#ifndef TERMINALWIDGET_H
#define TERMINALWIDGET_H

#include <QPlainTextEdit>

class QKeyEvent;

class TerminalWidget : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit TerminalWidget(QWidget *parent = nullptr);

    void setProcessRunning(bool running);
    void appendOutput(const QString &text);
    void clearTerminal();

signals:
    void inputSubmitted(const QString &text);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    bool m_processRunning = false;
    int m_inputStartPos = 0;
};

#endif // TERMINALWIDGET_H
