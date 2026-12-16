#include "pythonsyntaxhighlighter.h"
#include <QTextBlock>

PythonSyntaxHighlighter::PythonSyntaxHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    // Paleta estilo VS Code Light+ sobre fondo blanco
    kwControlFormat.setForeground(QColor(175, 0, 219));   // Morado: return, if, for, import...
    kwControlFormat.setFontWeight(QFont::Bold);

    kwDeclFormat.setForeground(QColor(0, 0, 255));      // Azul: def, class, True, False, None...
    kwDeclFormat.setFontWeight(QFont::Bold);

    builtinFormat.setForeground(QColor(38, 127, 153));  // Turquesa: print, len, range...

    selfFormat.setForeground(QColor(0, 0, 255));        // Azul cursiva: self, cls
    selfFormat.setFontItalic(true);

    decoratorFormat.setForeground(QColor(121, 94, 38)); // Dorado oscuro: @decorador

    functionFormat.setForeground(QColor(121, 94, 38));  // Dorado oscuro: def suma y suma()

    classFormat.setForeground(QColor(38, 127, 153));    // Turquesa negrita: class Nombre
    classFormat.setFontWeight(QFont::Bold);

    variableFormat.setForeground(QColor(0, 16, 128));   // Azul marino: variables y parámetros

    operatorFormat.setForeground(QColor(92, 99, 112));  // Gris pizarra: =, +, (, ), :

    numberFormat.setForeground(QColor(9, 134, 88));     // Verde esmeralda: números

    stringFormat.setForeground(QColor(163, 21, 21));    // Rojo oscuro: cadenas

    commentFormat.setForeground(QColor(0, 128, 0));     // Verde: comentarios
    commentFormat.setFontItalic(true);
}

void PythonSyntaxHighlighter::setTokens(const QVector<SyntaxToken> &tokens)
{
    m_tokensByLine.clear();
    for (const SyntaxToken &tok : tokens) {
        m_tokensByLine[tok.line].append(tok);
    }
    rehighlight();
}

QTextCharFormat PythonSyntaxHighlighter::formatForType(SyntaxToken::Type type) const
{
    switch (type) {
    case SyntaxToken::Type::KeywordControl: return kwControlFormat;
    case SyntaxToken::Type::KeywordDecl:    return kwDeclFormat;
    case SyntaxToken::Type::Builtin:        return builtinFormat;
    case SyntaxToken::Type::String:         return stringFormat;
    case SyntaxToken::Type::Comment:        return commentFormat;
    case SyntaxToken::Type::Number:         return numberFormat;
    case SyntaxToken::Type::FunctionDef:
    case SyntaxToken::Type::FunctionCall:   return functionFormat;
    case SyntaxToken::Type::ClassDef:       return classFormat;
    case SyntaxToken::Type::Decorator:      return decoratorFormat;
    case SyntaxToken::Type::Self:           return selfFormat;
    case SyntaxToken::Type::Variable:       return variableFormat;
    case SyntaxToken::Type::Operator:       return operatorFormat;
    }
    return QTextCharFormat();
}

void PythonSyntaxHighlighter::highlightBlock(const QString &text)
{
    int lineNumber = currentBlock().blockNumber() + 1;
    const QVector<SyntaxToken> lineTokens = m_tokensByLine.value(lineNumber);
    for (const SyntaxToken &tok : lineTokens) {
        int start = tok.column - 1;
        if (start >= 0 && start < text.length()) {
            int len = qMin(tok.length, text.length() - start);
            setFormat(start, len, formatForType(tok.type));
        }
    }
}
