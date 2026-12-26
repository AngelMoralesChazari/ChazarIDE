#include "pythonanalyzer.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>

static const char *ANALYZER_PYTHON_SCRIPT = R"PY(
import sys
import io
import ast
import json
import tokenize
import keyword
import builtins

code = sys.stdin.read()
diagnostics = []
syntax_tokens = []

BUILTIN_NAMES = set(dir(builtins)) | {"__name__", "__file__", "__doc__", "__package__"}
SOFT_KEYWORDS = set(getattr(keyword, "softkwlist", []))

def add_diag(line, col, length, category, severity, message):
    diagnostics.append({
        "line": max(1, int(line or 1)),
        "column": max(1, int(col or 1)),
        "length": max(1, int(length or 1)),
        "category": category,
        "severity": severity,
        "message": message
    })

def add_token(line, col, length, tok_type):
    if length <= 0:
        return
    syntax_tokens.append({
        "line": int(line),
        "col": int(col) + 1,
        "len": int(length),
        "type": tok_type
    })

def translate_syntax_error(msg, text_line):
    m = (msg or "").lower()
    if "eof in multi-line string" in m or "unterminated string literal" in m:
        return "Cadena de texto sin cerrar: falta una comilla de cierre (' o \").", "lexical"
    if "eof in multi-line statement" in m or "was never closed" in m:
        return "Paréntesis, corchete o llave sin cerrar antes del final del archivo.", "lexical"
    if "invalid character" in m:
        return "Carácter inválido o no reconocido en el código fuente.", "lexical"
    if "invalid decimal literal" in m or "leading zeros" in m:
        return "Número mal formado (los ceros a la izquierda o letras pegadas no son válidos).", "lexical"
    if "expected ':'" in m:
        return "Falta ':' (dos puntos) al final de la cabecera (def, if, for, while, class, etc.).", "syntax"
    if "unexpected indent" in m:
        return "Indentación inesperada: esta línea tiene espacios o tabulaciones de más.", "syntax"
    if "unindent does not match" in m:
        return "La indentación no coincide con ningún nivel de sangría anterior.", "syntax"
    if "expected an indented block" in m:
        return "Se esperaba un bloque indentado después de ':' (agrega sangría en la siguiente línea).", "syntax"
    if "inconsistent use of tabs and spaces" in m:
        return "Uso inconsistente de tabulaciones y espacios en la indentación.", "lexical"
    if "cannot assign to" in m:
        return "Asignación inválida: no puedes asignar un valor a esa expresión o literal.", "syntax"
    if "invalid syntax" in m:
        return "Error de sintaxis: revisa paréntesis, operadores, dos puntos o palabras clave en esta línea.", "syntax"
    return f"Error de sintaxis: {msg}", "syntax"

# 1. Análisis Léxico + Extracción de tokens reales desde el intérprete Python
CONTROL_KEYWORDS = {
    "if", "elif", "else", "for", "while", "return", "import", "from", "as",
    "try", "except", "finally", "raise", "with", "break", "continue", "pass",
    "yield", "match", "case"
}

lexical_failed = False
prev_tok_string = ""
prev_is_at = False
try:
    all_tokens = list(tokenize.generate_tokens(io.StringIO(code).readline))
    n_tokens = len(all_tokens)
    for idx, tok in enumerate(all_tokens):
        ttype = tok.type
        tstr = tok.string
        sline, scol = tok.start
        eline, ecol = tok.end

        if ttype == tokenize.ERRORTOKEN:
            add_diag(
                sline, scol + 1, max(1, len(tstr)),
                "lexical", "error",
                f"Token léxico inválido '{tstr}': carácter no permitido en Python."
            )
            lexical_failed = True
        elif ttype == tokenize.COMMENT:
            add_token(sline, scol, len(tstr), "comment")
        elif ttype == tokenize.STRING:
            if sline == eline:
                add_token(sline, scol, ecol - scol, "string")
            else:
                lines = tstr.splitlines()
                for lidx, part in enumerate(lines):
                    c = scol if lidx == 0 else 0
                    add_token(sline + lidx, c, len(part), "string")
        elif ttype == tokenize.NUMBER:
            add_token(sline, scol, len(tstr), "number")
        elif ttype == tokenize.OP:
            add_token(sline, scol, len(tstr), "operator")
        elif ttype == tokenize.NAME:
            next_is_lparen = (
                idx + 1 < n_tokens
                and all_tokens[idx + 1].type == tokenize.OP
                and all_tokens[idx + 1].string == "("
            )
            if keyword.iskeyword(tstr) or tstr in SOFT_KEYWORDS:
                if tstr in CONTROL_KEYWORDS:
                    add_token(sline, scol, len(tstr), "kw_control")
                else:
                    add_token(sline, scol, len(tstr), "kw_decl")
            elif prev_is_at:
                add_token(sline, scol, len(tstr), "decorator")
            elif prev_tok_string == "def":
                add_token(sline, scol, len(tstr), "func")
            elif prev_tok_string == "class":
                add_token(sline, scol, len(tstr), "class")
            elif tstr in ("self", "cls"):
                add_token(sline, scol, len(tstr), "self")
            elif tstr in BUILTIN_NAMES:
                add_token(sline, scol, len(tstr), "builtin")
            elif next_is_lparen:
                add_token(sline, scol, len(tstr), "func_call")
            else:
                add_token(sline, scol, len(tstr), "variable")

        if ttype not in (tokenize.NL, tokenize.NEWLINE, tokenize.INDENT, tokenize.DEDENT, tokenize.COMMENT):
            prev_is_at = (ttype == tokenize.OP and tstr == "@")
            prev_tok_string = tstr

except tokenize.TokenError as e:
    msg = e.args[0] if e.args else "Error léxico"
    pos = e.args[1] if len(e.args) > 1 and isinstance(e.args[1], tuple) else (1, 0)
    translated, _ = translate_syntax_error(msg, "")
    add_diag(pos[0], pos[1] + 1, 1, "lexical", "error", translated)
    lexical_failed = True
except IndentationError as e:
    translated, cat = translate_syntax_error(e.msg, e.text or "")
    add_diag(e.lineno or 1, e.offset or 1, 1, cat, "error", translated)
    lexical_failed = True

# 2. Análisis Sintáctico con ast.parse
tree = None
if not lexical_failed:
    try:
        tree = ast.parse(code)
    except IndentationError as e:
        translated, cat = translate_syntax_error(e.msg, e.text or "")
        add_diag(e.lineno or 1, e.offset or 1, 1, cat, "error", translated)
    except SyntaxError as e:
        translated, cat = translate_syntax_error(e.msg, e.text or "")
        length = 1
        if e.end_offset and e.offset and e.end_offset > e.offset:
            length = e.end_offset - e.offset
        add_diag(e.lineno or 1, e.offset or 1, length, cat, "error", translated)

# 3. Análisis Semántico con ast.NodeVisitor
if tree is not None:
    class SemanticAnalyzer(ast.NodeVisitor):
        def __init__(self):
            self.scopes = [{}]
            self.functions = {}
            self.loop_depth = 0
            self.func_depth = 0

        def define(self, name, node, kind="var"):
            if name not in self.scopes[-1]:
                self.scopes[-1][name] = {
                    "line": getattr(node, "lineno", 1),
                    "col": getattr(node, "col_offset", 0) + 1,
                    "len": len(name),
                    "used": False,
                    "kind": kind
                }

        def is_defined(self, name):
            if name in BUILTIN_NAMES:
                return True
            for scope in reversed(self.scopes):
                if name in scope:
                    scope[name]["used"] = True
                    return True
            return False

        def check_block_reachability(self, stmts):
            terminated = False
            warned = False
            for stmt in stmts:
                if terminated and not warned:
                    add_diag(
                        stmt.lineno, stmt.col_offset + 1, 1,
                        "semantic", "warning",
                        "Código inalcanzable: estas instrucciones están después de un return, raise, break o continue."
                    )
                    warned = True
                self.visit(stmt)
                if isinstance(stmt, (ast.Return, ast.Raise, ast.Break, ast.Continue)):
                    terminated = True

        def visit_Module(self, node):
            self.check_block_reachability(node.body)

        def visit_Import(self, node):
            for alias in node.names:
                name = alias.asname if alias.asname else alias.name.split(".")[0]
                self.define(name, node, kind="import")

        def visit_ImportFrom(self, node):
            for alias in node.names:
                if alias.name == "*":
                    continue
                name = alias.asname if alias.asname else alias.name
                self.define(name, node, kind="import")

        def visit_FunctionDef(self, node):
            self.define(node.name, node, kind="func")
            pos_args = len(node.args.posonlyargs) + len(node.args.args)
            defaults = len(node.args.defaults)
            min_args = pos_args - defaults
            has_vararg = node.args.vararg is not None
            self.functions[node.name] = (min_args, pos_args, has_vararg)

            for dec in node.decorator_list:
                self.visit(dec)
            for d in node.args.defaults:
                self.visit(d)

            self.scopes.append({})
            self.func_depth += 1
            for arg in node.args.posonlyargs + node.args.args + node.args.kwonlyargs:
                self.define(arg.arg, arg, kind="param")
            if node.args.vararg:
                self.define(node.args.vararg.arg, node.args.vararg, kind="param")
            if node.args.kwarg:
                self.define(node.args.kwarg.arg, node.args.kwarg, kind="param")

            self.check_block_reachability(node.body)

            local_scope = self.scopes.pop()
            self.func_depth -= 1
            for name, info in local_scope.items():
                if not info["used"] and not name.startswith("_") and info["kind"] == "var":
                    add_diag(
                        info["line"], info["col"], info["len"],
                        "semantic", "warning",
                        f"La variable local '{name}' se asignó pero nunca se utiliza."
                    )

        visit_AsyncFunctionDef = visit_FunctionDef

        def visit_ClassDef(self, node):
            self.define(node.name, node, kind="class")
            for base in node.bases:
                self.visit(base)
            for dec in node.decorator_list:
                self.visit(dec)
            self.scopes.append({})
            for stmt in node.body:
                self.visit(stmt)
            self.scopes.pop()

        def visit_Lambda(self, node):
            for d in node.args.defaults:
                self.visit(d)
            self.scopes.append({})
            for arg in node.args.posonlyargs + node.args.args + node.args.kwonlyargs:
                self.define(arg.arg, arg, kind="param")
            self.visit(node.body)
            self.scopes.pop()

        def visit_Name(self, node):
            if isinstance(node.ctx, ast.Store):
                self.define(node.id, node, kind="var")
            elif isinstance(node.ctx, ast.Load):
                if not self.is_defined(node.id):
                    add_diag(
                        node.lineno, node.col_offset + 1, len(node.id),
                        "semantic", "error",
                        f"Error semántico: '{node.id}' no ha sido definido antes de usarse."
                    )

        def visit_Global(self, node):
            for name in node.names:
                self.define(name, node, kind="global")

        def visit_Nonlocal(self, node):
            for name in node.names:
                self.define(name, node, kind="nonlocal")

        def visit_For(self, node):
            self.visit(node.iter)
            self.visit(node.target)
            self.loop_depth += 1
            self.check_block_reachability(node.body)
            self.loop_depth -= 1
            self.check_block_reachability(node.orelse)

        visit_AsyncFor = visit_For

        def visit_While(self, node):
            self.visit(node.test)
            self.loop_depth += 1
            self.check_block_reachability(node.body)
            self.loop_depth -= 1
            self.check_block_reachability(node.orelse)

        def visit_If(self, node):
            self.visit(node.test)
            self.check_block_reachability(node.body)
            self.check_block_reachability(node.orelse)

        def visit_With(self, node):
            for item in node.items:
                self.visit(item.context_expr)
                if item.optional_vars:
                    self.visit(item.optional_vars)
            self.check_block_reachability(node.body)

        def visit_Try(self, node):
            self.check_block_reachability(node.body)
            for handler in node.handlers:
                if handler.type:
                    self.visit(handler.type)
                if handler.name:
                    self.define(handler.name, handler, kind="var")
                self.check_block_reachability(handler.body)
            self.check_block_reachability(node.orelse)
            self.check_block_reachability(node.finalbody)

        def visit_comprehension_target(self, target):
            if isinstance(target, ast.Name):
                self.define(target.id, target, kind="var")
            elif isinstance(target, (ast.Tuple, ast.List)):
                for elt in target.elts:
                    self.visit_comprehension_target(elt)

        def visit_ListComp(self, node):
            self.scopes.append({})
            for gen in node.generators:
                self.visit(gen.iter)
                self.visit_comprehension_target(gen.target)
                for if_clause in gen.ifs:
                    self.visit(if_clause)
            self.visit(node.elt)
            self.scopes.pop()

        visit_SetComp = visit_ListComp
        visit_GeneratorExp = visit_ListComp

        def visit_DictComp(self, node):
            self.scopes.append({})
            for gen in node.generators:
                self.visit(gen.iter)
                self.visit_comprehension_target(gen.target)
                for if_clause in gen.ifs:
                    self.visit(if_clause)
            self.visit(node.key)
            self.visit(node.value)
            self.scopes.pop()

        def visit_BinOp(self, node):
            self.visit(node.left)
            self.visit(node.right)
            if isinstance(node.op, (ast.Div, ast.FloorDiv, ast.Mod)):
                if isinstance(node.right, ast.Constant) and node.right.value in (0, 0.0):
                    add_diag(
                        node.right.lineno, node.right.col_offset + 1, 1,
                        "semantic", "error",
                        "Error semántico: estás intentando dividir entre 0, lo cual causará un ZeroDivisionError al ejecutar."
                    )

        def visit_Call(self, node):
            self.visit(node.func)
            for arg in node.args:
                self.visit(arg)
            for kw in node.keywords:
                self.visit(kw.value)

            if isinstance(node.func, ast.Name) and node.func.id in self.functions:
                if not any(isinstance(a, ast.Starred) for a in node.args) and not node.keywords:
                    min_a, max_a, has_var = self.functions[node.func.id]
                    given = len(node.args)
                    if given < min_a or (not has_var and given > max_a):
                        expected_txt = f"{min_a}" if min_a == max_a else f"entre {min_a} y {max_a}"
                        add_diag(
                            node.lineno, node.col_offset + 1, len(node.func.id),
                            "semantic", "error",
                            f"Error semántico: la función '{node.func.id}' espera {expected_txt} argumento(s), pero recibe {given}."
                        )

    SemanticAnalyzer().visit(tree)

print(json.dumps({"diagnostics": diagnostics, "tokens": syntax_tokens}, ensure_ascii=False))
)PY";

static bool isRealPythonExecutable(const QString &exePath)
{
    if (exePath.isEmpty()) return false;
#ifdef Q_OS_WIN
    // Ignorar el acceso directo falso de Microsoft Store en Windows 10/11
    if (exePath.contains("WindowsApps", Qt::CaseInsensitive)) {
        return false;
    }
#endif
    QProcess p;
    p.start(exePath, QStringList() << "-c" << "import sys; print(sys.version_info[0])");
    if (!p.waitForFinished(1500)) {
        return false;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        return false;
    }
    QString out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    return out == "3" || out == "2";
}

QString PythonAnalyzer::detectPythonInterpreter()
{
    // 1. Buscar en PATH (ignorando el stub de Microsoft Store en Windows)
    const QStringList pathCandidates = {
        QStandardPaths::findExecutable("python3"),
        QStandardPaths::findExecutable("python")
    };
    for (const QString &candidate : pathCandidates) {
        if (isRealPythonExecutable(candidate)) {
            return candidate;
        }
    }

#ifdef Q_OS_WIN
    // 2. Usar el lanzador oficial 'py.exe' de Windows para obtener la ruta real de python.exe
    QString pyLauncher = QStandardPaths::findExecutable("py");
    if (!pyLauncher.isEmpty()) {
        QProcess p;
        p.start(pyLauncher, QStringList() << "-3" << "-c" << "import sys; print(sys.executable)");
        if (p.waitForFinished(1500) && p.exitCode() == 0) {
            QString resolved = QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
            if (isRealPythonExecutable(resolved)) {
                return resolved;
            }
        }
    }

    // 3. Buscar en carpetas típicas de instalación de Python en Windows
    QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    QString programFiles = qEnvironmentVariable("ProgramFiles");
    QString userProfile = QDir::homePath();

    QStringList searchRoots;
    if (!localAppData.isEmpty()) {
        searchRoots << localAppData + "/Programs/Python";
    }
    if (!programFiles.isEmpty()) {
        searchRoots << programFiles;
    }
    searchRoots << "C:/" << userProfile;

    for (const QString &root : searchRoots) {
        QDir dir(root);
        if (!dir.exists()) continue;
        const QStringList subdirs = dir.entryList(QStringList() << "Python*" << "anaconda*" << "miniconda*",
                                                  QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
        for (const QString &sub : subdirs) {
            QString exe = dir.filePath(sub + "/python.exe");
            if (QFileInfo::exists(exe) && isRealPythonExecutable(exe)) {
                return exe;
            }
        }
    }
#endif

    return QString();
}

QString PythonAnalyzer::pythonVersion(const QString &pythonPath)
{
    if (pythonPath.isEmpty()) return QString();
    QProcess p;
    p.start(pythonPath, QStringList() << "--version");
    if (p.waitForFinished(1500)) {
        QString out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        if (out.isEmpty()) {
            out = QString::fromUtf8(p.readAllStandardError()).trimmed();
        }
        return out;
    }
    return QString();
}

PythonAnalyzer::PythonAnalyzer(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_pythonPath(detectPythonInterpreter())
{
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &PythonAnalyzer::onProcessFinished);
}

PythonAnalyzer::~PythonAnalyzer()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

void PythonAnalyzer::setInterpreterPath(const QString &path)
{
    m_pythonPath = path;
}

void PythonAnalyzer::analyze(const QString &code)
{
    if (m_pythonPath.isEmpty()) {
        emit analysisFinished({}, {});
        return;
    }

    if (m_process->state() != QProcess::NotRunning) {
        m_pendingCode = code;
        m_hasPending = true;
        return;
    }
    startAnalysis(code);
}

void PythonAnalyzer::startAnalysis(const QString &code)
{
    m_hasPending = false;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONIOENCODING", "utf-8");
    env.insert("PYTHONUTF8", "1");
    m_process->setProcessEnvironment(env);
    m_process->start(m_pythonPath, QStringList() << "-c" << QString::fromUtf8(ANALYZER_PYTHON_SCRIPT));
    if (m_process->waitForStarted(1000)) {
        m_process->write(code.toUtf8());
        m_process->closeWriteChannel();
    }
}

void PythonAnalyzer::onProcessFinished(int /*exitCode*/, QProcess::ExitStatus /*exitStatus*/)
{
    QByteArray output = m_process->readAllStandardOutput();
    QVector<Diagnostic> diagnostics;
    QVector<SyntaxToken> tokens;

    QJsonDocument doc = QJsonDocument::fromJson(output);
    if (doc.isObject()) {
        QJsonObject root = doc.object();

        const QJsonArray diagArr = root.value("diagnostics").toArray();
        for (const QJsonValue &val : diagArr) {
            if (!val.isObject()) continue;
            QJsonObject obj = val.toObject();
            Diagnostic d;
            d.line = obj.value("line").toInt(1);
            d.column = obj.value("column").toInt(1);
            d.length = obj.value("length").toInt(1);

            QString cat = obj.value("category").toString("syntax");
            if (cat == "lexical") d.category = Diagnostic::Category::Lexical;
            else if (cat == "semantic") d.category = Diagnostic::Category::Semantic;
            else d.category = Diagnostic::Category::Syntax;

            QString sev = obj.value("severity").toString("error");
            d.severity = (sev == "warning") ? Diagnostic::Severity::Warning : Diagnostic::Severity::Error;

            d.message = obj.value("message").toString();
            diagnostics.append(d);
        }

        const QJsonArray tokArr = root.value("tokens").toArray();
        for (const QJsonValue &val : tokArr) {
            if (!val.isObject()) continue;
            QJsonObject obj = val.toObject();
            SyntaxToken tok;
            tok.line = obj.value("line").toInt(1);
            tok.column = obj.value("col").toInt(1);
            tok.length = obj.value("len").toInt(1);

            QString t = obj.value("type").toString();
            if (t == "kw_control") tok.type = SyntaxToken::Type::KeywordControl;
            else if (t == "kw_decl") tok.type = SyntaxToken::Type::KeywordDecl;
            else if (t == "builtin") tok.type = SyntaxToken::Type::Builtin;
            else if (t == "string") tok.type = SyntaxToken::Type::String;
            else if (t == "comment") tok.type = SyntaxToken::Type::Comment;
            else if (t == "number") tok.type = SyntaxToken::Type::Number;
            else if (t == "func") tok.type = SyntaxToken::Type::FunctionDef;
            else if (t == "func_call") tok.type = SyntaxToken::Type::FunctionCall;
            else if (t == "class") tok.type = SyntaxToken::Type::ClassDef;
            else if (t == "decorator") tok.type = SyntaxToken::Type::Decorator;
            else if (t == "self") tok.type = SyntaxToken::Type::Self;
            else if (t == "variable") tok.type = SyntaxToken::Type::Variable;
            else if (t == "operator") tok.type = SyntaxToken::Type::Operator;
            else continue;

            tokens.append(tok);
        }
    }

    emit analysisFinished(diagnostics, tokens);

    if (m_hasPending) {
        QString nextCode = m_pendingCode;
        m_pendingCode.clear();
        startAnalysis(nextCode);
    }
}

QString PythonAnalyzer::formatRuntimeError(const QString &rawStderr)
{
    if (rawStderr.trimmed().isEmpty()) {
        return QString();
    }

    QRegularExpression fileLineRe(R"(File \"([^\"]+)\", line (\d+)(?:, in ([^\n]+))?\n\s*([^\n]+))");
    QRegularExpressionMatchIterator it = fileLineRe.globalMatch(rawStderr);
    QString lastLineNum = "?";
    QString lastScope;
    QString lastCodeLine;

    while (it.hasNext()) {
        QRegularExpressionMatch m = it.next();
        lastLineNum = m.captured(2);
        lastScope = m.captured(3).trimmed();
        lastCodeLine = m.captured(4).trimmed();
    }

    QStringList lines = rawStderr.trimmed().split('\n');
    QString lastLine = lines.isEmpty() ? "" : lines.last().trimmed();

    QRegularExpression excRe(R"(^([A-Za-z_][A-Za-z0-9_]*)(?::\s*(.*))?$)");
    QRegularExpressionMatch excMatch = excRe.match(lastLine);

    QString excType = excMatch.hasMatch() ? excMatch.captured(1) : "Error";
    QString excMsg = excMatch.hasMatch() ? excMatch.captured(2) : lastLine;

    QString explanation;

    if (excType == "ZeroDivisionError") {
        explanation = "Intentaste hacer una división entre 0 (o módulo % 0), lo cual no es posible matemáticamente.";
    } else if (excType == "NameError") {
        QRegularExpression nameRe("name '([^']+)' is not defined");
        QRegularExpressionMatch nm = nameRe.match(excMsg);
        QString varName = nm.hasMatch() ? nm.captured(1) : "?";
        explanation = QString("Intentaste usar '%1', pero esa variable o función no está definida en este lugar. Verifica si la escribiste mal o olvidaste declararla antes.").arg(varName);
    } else if (excType == "UnboundLocalError") {
        explanation = "Intentaste leer una variable local antes de asignarle un valor dentro de la función.";
    } else if (excType == "TypeError") {
        explanation = QString("Error de tipos: estás intentando operar o llamar algo con un tipo de dato incompatible (%1).").arg(excMsg);
    } else if (excType == "ValueError") {
        explanation = QString("Valor inválido: la función recibió un dato del tipo correcto, pero con un valor que no puede procesar (%1).").arg(excMsg);
    } else if (excType == "IndexError") {
        explanation = "Intentaste acceder a una posición (índice) que está fuera del rango de la lista o secuencia.";
    } else if (excType == "KeyError") {
        explanation = QString("La clave %1 no existe dentro del diccionario.").arg(excMsg);
    } else if (excType == "AttributeError") {
        explanation = QString("El objeto no tiene el atributo o método al que intentaste acceder (%1).").arg(excMsg);
    } else if (excType == "IndentationError" || excType == "TabError") {
        explanation = "Error de indentación: la sangría (espacios o tabulaciones) está desalineada o mezcla tabs y espacios.";
    } else if (excType == "SyntaxError") {
        explanation = QString("Error de sintaxis en Python: revisa paréntesis, comillas o dos puntos (%1).").arg(excMsg);
    } else if (excType == "ModuleNotFoundError" || excType == "ImportError") {
        explanation = QString("No se encontró el módulo o librería que intentaste importar (%1).").arg(excMsg);
    } else if (excType == "FileNotFoundError") {
        explanation = QString("No se encontró el archivo que intentaste abrir (%1).").arg(excMsg);
    } else if (excType == "RecursionError") {
        explanation = "Recursión infinita: una función se llamó a sí misma demasiadas veces sin detenerse.";
    } else {
        explanation = QString("Se produjo '%1': %2").arg(excType, excMsg);
    }

    QString result = "\n========================================\n";
    result += QString("❌ ERROR DETECTADO EN LA LÍNEA %1").arg(lastLineNum);
    if (!lastScope.isEmpty()) {
        result += QString(" (en %1)").arg(lastScope);
    }
    result += "\n";
    if (!lastCodeLine.isEmpty()) {
        result += QString("   Código: %1\n").arg(lastCodeLine);
    }
    result += QString("   Explicación: %1\n").arg(explanation);
    result += "----------------------------------------\n";
    result += "Detalle técnico original:\n" + rawStderr.trimmed() + "\n";
    result += "========================================\n";

    return result;
}
