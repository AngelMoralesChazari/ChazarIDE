#include "codeeditor.h"
#include <QPainter>
#include <QTextBlock>
#include <QToolTip>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QHash>

CodeEditor::CodeEditor(QWidget *parent) : QPlainTextEdit(parent)
{
    lineNumberArea = new LineNumberArea(this);

    connect(this, &CodeEditor::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &CodeEditor::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &CodeEditor::cursorPositionChanged, this, &CodeEditor::updateExtraSelections);

    updateLineNumberAreaWidth(0);
    updateExtraSelections();

    // Fuente monoespaciada para código
    QFont font("Monospace", 11);
    font.setStyleHint(QFont::Monospace);
    setFont(font);

    // Tabulaciones de 4 espacios
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);

    // Estilo claro moderno tipo IDE
    setStyleSheet(
        "QPlainTextEdit {"
        "   background-color: #ffffff;"
        "   color: #1e1e1e;"
        "   border: none;"
        "   selection-background-color: #add6ff;"
        "   selection-color: #000000;"
        "}"
    );
}

void CodeEditor::applySettings(const QFont &font, int tabSpaces, bool autoClosePairs)
{
    m_tabSpaces = qBound(2, tabSpaces, 8);
    m_autoClosePairs = autoClosePairs;
    setFont(font);
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * m_tabSpaces);
    updateLineNumberAreaWidth(0);
    lineNumberArea->update();
}

void CodeEditor::toggleComment()
{
    QTextCursor cursor = textCursor();
    int startPos = cursor.selectionStart();
    int endPos = cursor.selectionEnd();

    QTextBlock startBlock = document()->findBlock(startPos);
    QTextBlock endBlock = document()->findBlock(endPos);
    if (endPos > startPos && endBlock.position() == endPos && endBlock != startBlock) {
        endBlock = endBlock.previous();
    }

    cursor.beginEditBlock();
    QTextBlock block = startBlock;
    while (block.isValid()) {
        QString text = block.text();
        QTextCursor lineCursor(block);
        int firstNonSpace = 0;
        while (firstNonSpace < text.length() && text.at(firstNonSpace).isSpace()) {
            ++firstNonSpace;
        }

        if (text.mid(firstNonSpace).startsWith("# ")) {
            lineCursor.setPosition(block.position() + firstNonSpace);
            lineCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            lineCursor.removeSelectedText();
        } else if (text.mid(firstNonSpace).startsWith("#")) {
            lineCursor.setPosition(block.position() + firstNonSpace);
            lineCursor.deleteChar();
        } else if (!text.trimmed().isEmpty()) {
            lineCursor.setPosition(block.position() + firstNonSpace);
            lineCursor.insertText("# ");
        }

        if (block == endBlock) break;
        block = block.next();
    }
    cursor.endEditBlock();
}

void CodeEditor::setDiagnostics(const QVector<Diagnostic> &diagnostics)
{
    m_diagnostics = diagnostics;
    updateExtraSelections();
    lineNumberArea->update();
}

int CodeEditor::lineNumberAreaWidth()
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) {
        max /= 10;
        ++digits;
    }

    int space = 22 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    return space;
}

void CodeEditor::updateLineNumberAreaWidth(int /* newBlockCount */)
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy)
{
    if (dy)
        lineNumberArea->scroll(0, dy);
    else
        lineNumberArea->update(0, rect.y(), lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);

    QRect cr = contentsRect();
    lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
    static const QHash<QChar, QChar> autoPairs = {
        {'(', ')'},
        {'[', ']'},
        {'{', '}'},
        {'"', '"'},
        {'\'', '\''}
    };
    static const QString closingChars = ")]}\"'";

    // Convertir Tab en espacios configurados
    if (event->key() == Qt::Key_Tab && !(event->modifiers() & Qt::ControlModifier)) {
        insertPlainText(QString(m_tabSpaces, ' '));
        return;
    }

    // Borrado inteligente de pares vacíos: () [] {} "" ''
    if (m_autoClosePairs && event->key() == Qt::Key_Backspace && !textCursor().hasSelection()) {
        QTextCursor cursor = textCursor();
        int posInBlock = cursor.positionInBlock();
        QString blockText = cursor.block().text();
        if (posInBlock > 0 && posInBlock < blockText.length()) {
            QChar left = blockText.at(posInBlock - 1);
            QChar right = blockText.at(posInBlock);
            if (autoPairs.contains(left) && autoPairs.value(left) == right) {
                cursor.beginEditBlock();
                cursor.deletePreviousChar();
                cursor.deleteChar();
                cursor.endEditBlock();
                return;
            }
        }
    }

    // Autocierre de paréntesis, corchetes, llaves y comillas
    QString text = event->text();
    if (m_autoClosePairs && text.length() == 1) {
        QChar ch = text.at(0);
        QTextCursor cursor = textCursor();

        // Si hay texto seleccionado y se presiona un carácter de apertura, envolver la selección
        if (cursor.hasSelection() && autoPairs.contains(ch)) {
            QChar closeCh = autoPairs.value(ch);
            QString selected = cursor.selectedText();
            cursor.beginEditBlock();
            cursor.insertText(QString(ch) + selected + QString(closeCh));
            cursor.endEditBlock();
            return;
        }

        // Si el carácter siguiente ya es el de cierre, solo avanzar el cursor
        if (closingChars.contains(ch) && !cursor.hasSelection()) {
            int posInBlock = cursor.positionInBlock();
            QString blockText = cursor.block().text();
            if (posInBlock < blockText.length() && blockText.at(posInBlock) == ch) {
                cursor.movePosition(QTextCursor::Right);
                setTextCursor(cursor);
                return;
            }
        }

        // Insertar par de apertura + cierre y posicionar el cursor en medio
        if (autoPairs.contains(ch)) {
            QChar closeCh = autoPairs.value(ch);
            cursor.beginEditBlock();
            cursor.insertText(QString(ch) + QString(closeCh));
            cursor.movePosition(QTextCursor::Left);
            cursor.endEditBlock();
            setTextCursor(cursor);
            return;
        }
    }

    // Auto-indentación en Enter (añade 4 espacios extra si la línea termina en ':')
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        QTextCursor cursor = textCursor();
        QString currentLine = cursor.block().text();
        QString indent;
        for (QChar ch : currentLine) {
            if (ch == ' ' || ch == '\t') {
                indent.append(ch);
            } else {
                break;
            }
        }
        QString trimmed = currentLine.trimmed();
        if (trimmed.endsWith(':')) {
            indent.append("    ");
        }
        QPlainTextEdit::keyPressEvent(event);
        insertPlainText(indent);
        return;
    }

    QPlainTextEdit::keyPressEvent(event);
}

bool CodeEditor::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        QHelpEvent *helpEvent = static_cast<QHelpEvent*>(event);
        QTextCursor cursor = cursorForPosition(helpEvent->pos());
        int line = cursor.blockNumber() + 1;
        int col = cursor.positionInBlock() + 1;

        QStringList messages;
        for (const Diagnostic &d : m_diagnostics) {
            if (d.line == line) {
                if (col >= d.column && col <= d.column + qMax(2, d.length)) {
                    messages << QString("[%1] %2").arg(d.categoryLabel(), d.message);
                }
            }
        }
        // Si no cayó exacto en la columna, mostrar cualquier diagnóstico de la línea
        if (messages.isEmpty()) {
            for (const Diagnostic &d : m_diagnostics) {
                if (d.line == line) {
                    messages << QString("[%1] %2").arg(d.categoryLabel(), d.message);
                }
            }
        }

        if (!messages.isEmpty()) {
            QToolTip::showText(helpEvent->globalPos(), messages.join("\n"), this);
        } else {
            QToolTip::hideText();
        }
        return true;
    }
    return QPlainTextEdit::event(event);
}

void CodeEditor::updateExtraSelections()
{
    QList<QTextEdit::ExtraSelection> extraSelections;

    // 1. Resaltado de la línea actual
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection selection;
        QColor lineColor = QColor(240, 244, 248);

        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extraSelections.append(selection);
    }

    // 2. Subrayado ondulado para errores léxicos, sintácticos y semánticos
    QTextDocument *doc = document();
    for (const Diagnostic &d : m_diagnostics) {
        QTextBlock block = doc->findBlockByNumber(d.line - 1);
        if (!block.isValid()) continue;

        int blockLen = block.length() - 1; // excluye '\n'
        int startOffset = qBound(0, d.column - 1, qMax(0, blockLen));
        int len = qMax(1, d.length);
        if (startOffset + len > blockLen) {
            len = qMax(1, blockLen - startOffset);
        }

        QTextEdit::ExtraSelection diagSel;
        diagSel.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        diagSel.format.setUnderlineColor(
            d.severity == Diagnostic::Severity::Error ? QColor(244, 71, 71) : QColor(220, 180, 50)
        );
        diagSel.format.setToolTip(QString("[%1] %2").arg(d.categoryLabel(), d.message));

        QTextCursor c(block);
        c.setPosition(block.position() + startOffset);
        if (blockLen > 0) {
            c.setPosition(qMin(block.position() + startOffset + len, block.position() + blockLen), QTextCursor::KeepAnchor);
        } else {
            diagSel.format.setProperty(QTextFormat::FullWidthSelection, true);
        }
        diagSel.cursor = c;
        extraSelections.append(diagSel);
    }

    setExtraSelections(extraSelections);
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent *event)
{
    QPainter painter(lineNumberArea);
    painter.fillRect(event->rect(), QColor(248, 248, 248));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            int lineNum = blockNumber + 1;

            // Dibujar indicador de error o advertencia en el margen izquierdo
            bool hasError = false;
            bool hasWarning = false;
            for (const Diagnostic &d : m_diagnostics) {
                if (d.line == lineNum) {
                    if (d.severity == Diagnostic::Severity::Error) hasError = true;
                    else hasWarning = true;
                }
            }

            if (hasError || hasWarning) {
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(Qt::NoPen);
                painter.setBrush(hasError ? QColor(244, 71, 71) : QColor(220, 180, 50));
                int dotY = top + (fontMetrics().height() - 8) / 2;
                painter.drawEllipse(4, dotY, 8, 8);
            }

            QString number = QString::number(lineNum);
            painter.setPen(hasError ? QColor(205, 49, 49) : QColor(120, 128, 138));
            painter.setFont(font());
            painter.drawText(0, top, lineNumberArea->width() - 5, fontMetrics().height(),
                             Qt::AlignRight, number);
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}
