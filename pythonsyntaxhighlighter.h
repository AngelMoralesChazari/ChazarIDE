#ifndef PYTHONSYNTAXHIGHLIGHTER_H
#define PYTHONSYNTAXHIGHLIGHTER_H

#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QHash>
#include <QVector>
#include "pythonanalyzer.h"

class PythonSyntaxHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit PythonSyntaxHighlighter(QTextDocument *parent = nullptr);

    void setTokens(const QVector<SyntaxToken> &tokens);

protected:
    void highlightBlock(const QString &text) override;

private:
    QTextCharFormat formatForType(SyntaxToken::Type type) const;

    QHash<int, QVector<SyntaxToken>> m_tokensByLine;

    QTextCharFormat kwControlFormat;
    QTextCharFormat kwDeclFormat;
    QTextCharFormat builtinFormat;
    QTextCharFormat classFormat;
    QTextCharFormat commentFormat;
    QTextCharFormat stringFormat;
    QTextCharFormat functionFormat;
    QTextCharFormat numberFormat;
    QTextCharFormat decoratorFormat;
    QTextCharFormat selfFormat;
    QTextCharFormat variableFormat;
    QTextCharFormat operatorFormat;
};

#endif // PYTHONSYNTAXHIGHLIGHTER_H
