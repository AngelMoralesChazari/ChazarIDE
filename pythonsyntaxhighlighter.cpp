#include "pythonsyntaxhighlighter.h"

PythonSyntaxHighlighter::PythonSyntaxHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    HighlightingRule rule;

    // Palabras clave de Python
    keywordFormat.setForeground(QColor(86, 156, 214)); // Azul suave (VSCode style)
    keywordFormat.setFontWeight(QFont::Bold);
    const QString keywordPatterns[] = {
        QStringLiteral("\\band\\b"), QStringLiteral("\\bas\\b"), QStringLiteral("\\bassert\\b"),
        QStringLiteral("\\bbreak\\b"), QStringLiteral("\\bclass\\b"), QStringLiteral("\\bcontinue\\b"),
        QStringLiteral("\\bdef\\b"), QStringLiteral("\\bdel\\b"), QStringLiteral("\\belif\\b"),
        QStringLiteral("\\belse\\b"), QStringLiteral("\\bexcept\\b"), QStringLiteral("\\bfinally\\b"),
        QStringLiteral("\\bfor\\b"), QStringLiteral("\\bfrom\\b"), QStringLiteral("\\bglobal\\b"),
        QStringLiteral("\\bif\\b"), QStringLiteral("\\bimport\\b"), QStringLiteral("\\bin\\b"),
        QStringLiteral("\\bis\\b"), QStringLiteral("\\blambda\\b"), QStringLiteral("\\bnonlocal\\b"),
        QStringLiteral("\\bnot\\b"), QStringLiteral("\\bor\\b"), QStringLiteral("\\bpass\\b"),
        QStringLiteral("\\braise\\b"), QStringLiteral("\\breturn\\b"), QStringLiteral("\\btry\\b"),
        QStringLiteral("\\bwhile\\b"), QStringLiteral("\\bwith\\b"), QStringLiteral("\\byield\\b"),
        QStringLiteral("\\bmatch\\b"), QStringLiteral("\\bcase\\b"), QStringLiteral("\\basync\\b"),
        QStringLiteral("\\bawait\\b")
    };
    for (const QString &pattern : keywordPatterns) {
        rule.pattern = QRegularExpression(pattern);
        rule.format = keywordFormat;
        highlightingRules.append(rule);
    }

    // Builtins y booleanos/None
    builtinFormat.setForeground(QColor(78, 201, 176)); // Turquesa
    const QString builtinPatterns[] = {
        QStringLiteral("\\bTrue\\b"), QStringLiteral("\\bFalse\\b"), QStringLiteral("\\bNone\\b"),
        QStringLiteral("\\bprint\\b"), QStringLiteral("\\blen\\b"), QStringLiteral("\\brange\\b"),
        QStringLiteral("\\bint\\b"), QStringLiteral("\\bstr\\b"), QStringLiteral("\\bfloat\\b"),
        QStringLiteral("\\blist\\b"), QStringLiteral("\\bdict\\b"), QStringLiteral("\\bset\\b"),
        QStringLiteral("\\btuple\\b"), QStringLiteral("\\bbool\\b"), QStringLiteral("\\btype\\b"),
        QStringLiteral("\\binput\\b"), QStringLiteral("\\bopen\\b"), QStringLiteral("\\bsuper\\b"),
        QStringLiteral("\\benumerate\\b"), QStringLiteral("\\bzip\\b"), QStringLiteral("\\bmap\\b"),
        QStringLiteral("\\bfilter\\b"), QStringLiteral("\\bsorted\\b"), QStringLiteral("\\bisinstance\\b")
    };
    for (const QString &pattern : builtinPatterns) {
        rule.pattern = QRegularExpression(pattern);
        rule.format = builtinFormat;
        highlightingRules.append(rule);
    }

    // self / cls
    selfFormat.setForeground(QColor(156, 220, 254)); // Celeste claro
    selfFormat.setFontItalic(true);
    rule.pattern = QRegularExpression(QStringLiteral("\\b(self|cls)\\b"));
    rule.format = selfFormat;
    highlightingRules.append(rule);

    // Decoradores (@decorator)
    decoratorFormat.setForeground(QColor(220, 220, 170)); // Amarillo suave
    rule.pattern = QRegularExpression(QStringLiteral("@[A-Za-z0-9_]+"));
    rule.format = decoratorFormat;
    highlightingRules.append(rule);

    // Funciones: def nombre_funcion(...)
    functionFormat.setForeground(QColor(220, 220, 170)); // Amarillo suave
    rule.pattern = QRegularExpression(QStringLiteral("\\bdef\\s+([A-Za-z_][A-Za-z0-9_]*)"));
    rule.format = functionFormat;
    highlightingRules.append(rule);

    // Clases: class NombreClase(...)
    classFormat.setForeground(QColor(78, 201, 176));
    classFormat.setFontWeight(QFont::Bold);
    rule.pattern = QRegularExpression(QStringLiteral("\\bclass\\s+([A-Za-z_][A-Za-z0-9_]*)"));
    rule.format = classFormat;
    highlightingRules.append(rule);

    // Números
    numberFormat.setForeground(QColor(181, 206, 168)); // Verde menta
    rule.pattern = QRegularExpression(QStringLiteral("\\b[0-9]+(\\.[0-9]+)?\\b"));
    rule.format = numberFormat;
    highlightingRules.append(rule);

    // Cadenas simples de comillas dobles y simples
    quotationFormat.setForeground(QColor(214, 157, 133)); // Naranja/rojo claro
    rule.pattern = QRegularExpression(QStringLiteral("\".*?\""));
    rule.format = quotationFormat;
    highlightingRules.append(rule);

    rule.pattern = QRegularExpression(QStringLiteral("'.*?'"));
    rule.format = quotationFormat;
    highlightingRules.append(rule);

    // Comentarios de una sola línea (#)
    singleLineCommentFormat.setForeground(QColor(106, 153, 85)); // Verde comentario
    singleLineCommentFormat.setFontItalic(true);
    rule.pattern = QRegularExpression(QStringLiteral("#[^\n]*"));
    rule.format = singleLineCommentFormat;
    highlightingRules.append(rule);

    // Comentarios o docstrings multilínea (""" o ''')
    multiLineCommentFormat.setForeground(QColor(214, 157, 133));
    multiLineCommentFormat.setFontItalic(true);
    commentStartExpression = QRegularExpression(QStringLiteral("(\"\"\"|''')"));
    commentEndExpression = QRegularExpression(QStringLiteral("(\"\"\"|''')"));
}

void PythonSyntaxHighlighter::highlightBlock(const QString &text)
{
    for (const HighlightingRule &rule : highlightingRules) {
        QRegularExpressionMatchIterator matchIterator = rule.pattern.globalMatch(text);
        while (matchIterator.hasNext()) {
            QRegularExpressionMatch match = matchIterator.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }

    setCurrentBlockState(0);

    int startIndex = 0;
    if (previousBlockState() != 1) {
        startIndex = text.indexOf(commentStartExpression);
    }

    while (startIndex >= 0) {
        QRegularExpressionMatch endMatch;
        int endIndex = text.indexOf(commentEndExpression, startIndex + 3, &endMatch);
        int commentLength;
        if (endIndex == -1) {
            setCurrentBlockState(1);
            commentLength = text.length() - startIndex;
        } else {
            commentLength = endIndex - startIndex + endMatch.capturedLength();
        }
        setFormat(startIndex, commentLength, multiLineCommentFormat);
        startIndex = text.indexOf(commentStartExpression, startIndex + commentLength);
    }
}
