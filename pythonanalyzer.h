#ifndef PYTHONANALYZER_H
#define PYTHONANALYZER_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QVector>

struct Diagnostic
{
    enum class Category {
        Lexical,
        Syntax,
        Semantic
    };

    enum class Severity {
        Error,
        Warning
    };

    int line = 1;
    int column = 1;
    int length = 1;
    Category category = Category::Syntax;
    Severity severity = Severity::Error;
    QString message;

    QString categoryLabel() const {
        switch (category) {
        case Category::Lexical:  return "Léxico";
        case Category::Syntax:   return "Sintaxis";
        case Category::Semantic: return "Semántico";
        }
        return "Desconocido";
    }
};

struct SyntaxToken
{
    enum class Type {
        KeywordControl,
        KeywordDecl,
        Builtin,
        String,
        Comment,
        Number,
        FunctionDef,
        FunctionCall,
        ClassDef,
        Decorator,
        Self,
        Variable,
        Operator
    };

    int line = 1;
    int column = 1;
    int length = 1;
    Type type = Type::KeywordDecl;
};

class PythonAnalyzer : public QObject
{
    Q_OBJECT

public:
    explicit PythonAnalyzer(QObject *parent = nullptr);
    ~PythonAnalyzer();

    void setInterpreterPath(const QString &path);
    QString interpreterPath() const { return m_pythonPath; }

    void analyze(const QString &code);

    static QString detectPythonInterpreter();
    static QString pythonVersion(const QString &pythonPath);
    static QString formatRuntimeError(const QString &rawStderr);

signals:
    void analysisFinished(const QVector<Diagnostic> &diagnostics, const QVector<SyntaxToken> &tokens);

private slots:
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    QProcess *m_process;
    QString m_pythonPath;
    QString m_pendingCode;
    bool m_hasPending = false;

    void startAnalysis(const QString &code);
};

#endif // PYTHONANALYZER_H
