#include "terminalwidget.h"
#include <QKeyEvent>
#include <QTextCursor>

TerminalWidget::TerminalWidget(QWidget *parent)
    : QPlainTextEdit(parent)
{
    QFont consoleFont("Monospace", 10);
    consoleFont.setStyleHint(QFont::Monospace);
    setFont(consoleFont);

    setStyleSheet(
        "QPlainTextEdit {"
        "   background-color: #ffffff;"
        "   color: #1e1e1e;"
        "   border: 1px solid #d4d4d4;"
        "}"
    );

    setReadOnly(true);
}

void TerminalWidget::setProcessRunning(bool running)
{
    m_processRunning = running;
    setReadOnly(!running);
    if (running) {
        QTextCursor c = textCursor();
        c.movePosition(QTextCursor::End);
        setTextCursor(c);
        m_inputStartPos = c.position();
        setFocus();
    }
}

void TerminalWidget::clearTerminal()
{
    clear();
    m_inputStartPos = 0;
}

void TerminalWidget::appendOutput(const QString &text)
{
    QTextCursor c = textCursor();
    c.movePosition(QTextCursor::End);
    c.insertText(text);
    setTextCursor(c);
    m_inputStartPos = c.position();
    ensureCursorVisible();
}

void TerminalWidget::keyPressEvent(QKeyEvent *event)
{
    if (!m_processRunning) {
        // Permitir copiar texto con Ctrl+C aunque no haya proceso activo
        if (event->matches(QKeySequence::Copy)) {
            QPlainTextEdit::keyPressEvent(event);
        }
        return;
    }

    // Permitir copiar con Ctrl+C
    if (event->matches(QKeySequence::Copy)) {
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    QTextCursor cursor = textCursor();

    // Evitar que Backspace o Left borren o salgan antes de la zona de entrada
    if (event->key() == Qt::Key_Backspace) {
        if (cursor.hasSelection()) {
            if (cursor.selectionStart() < m_inputStartPos) {
                return;
            }
        } else if (cursor.position() <= m_inputStartPos) {
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    if (event->key() == Qt::Key_Left) {
        if (cursor.position() <= m_inputStartPos) {
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    if (event->key() == Qt::Key_Home) {
        cursor.setPosition(m_inputStartPos);
        setTextCursor(cursor);
        return;
    }

    // Enviar la línea escrita al proceso cuando se presiona Enter
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        cursor.movePosition(QTextCursor::End);
        cursor.setPosition(m_inputStartPos, QTextCursor::KeepAnchor);
        QString inputLine = cursor.selectedText();
        // QTextDocument usa U+2029 para saltos de párrafo si los hubiera
        inputLine.replace(QChar(0x2029), '\n');

        cursor.movePosition(QTextCursor::End);
        cursor.insertText("\n");
        setTextCursor(cursor);
        m_inputStartPos = cursor.position();

        emit inputSubmitted(inputLine + "\n");
        return;
    }

    // Si el cursor está antes de la zona de entrada, moverlo al final antes de escribir
    if (cursor.position() < m_inputStartPos && !event->text().isEmpty()) {
        cursor.movePosition(QTextCursor::End);
        setTextCursor(cursor);
    }

    QPlainTextEdit::keyPressEvent(event);
}
