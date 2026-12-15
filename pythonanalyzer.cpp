#include "pythonanalyzer.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>

static const char *ANALYZER_PYTHON_SCRIPT = R"PY(
import sys
import io
import ast
import json
import tokenize
import builtins

code = sys.stdin.read()
diagnostics = []

def add_diag(line, col, length, category, severity, message):
    diagnostics.append({
        "line": max(1, int(line or 1)),
        "column": max(1, int(col or 1)),
        "length": max(1, int(length or 1)),
        "category": category,
        "severity": severity,
        "message": message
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

# 1. Análisis Léxico con tokenize
lexical_failed = False
try:
    tokens = list(tokenize.generate_tokens(io.StringIO(code).readline))
    for tok in tokens:
        if tok.type == tokenize.ERRORTOKEN:
            ch = tok.string
            add_diag(
                tok.start[0], tok.start[1] + 1, max(1, len(ch)),
                "lexical", "error",
                f"Token léxico inválido '{ch}': carácter no permitido en Python."
            )
            lexical_failed = True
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
    BUILTIN_NAMES = set(dir(builtins)) | {"__name__", "__file__", "__doc__", "__package__"}

    class SemanticAnalyzer(ast.NodeVisitor):
        def __init__(self):
            # Lista de diccionarios de ámbito: nombre -> {"line": int, "col": int, "used": bool, "kind": str}
            self.scopes = [{}]
            # Funciones definidas para validar número de argumentos: nombre -> (min_args, max_args, has_vararg)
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
            # Registrar aridad de la función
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

print(json.dumps(diagnostics, ensure_ascii=False))
)PY";

PythonAnalyzer::PythonAnalyzer(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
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

void PythonAnalyzer::analyze(const QString &code)
{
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
    m_process->start("python3", QStringList() << "-c" << QString::fromUtf8(ANALYZER_PYTHON_SCRIPT));
    if (m_process->waitForStarted(1000)) {
        m_process->write(code.toUtf8());
        m_process->closeWriteChannel();
    }
}

void PythonAnalyzer::onProcessFinished(int /*exitCode*/, QProcess::ExitStatus /*exitStatus*/)
{
    QByteArray output = m_process->readAllStandardOutput();
    QVector<Diagnostic> result;

    QJsonDocument doc = QJsonDocument::fromJson(output);
    if (doc.isArray()) {
        const QJsonArray arr = doc.array();
        for (const QJsonValue &val : arr) {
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
            result.append(d);
        }
    }

    emit analysisFinished(result);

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

    // Buscar la última línea y código del traceback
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

    // Buscar el nombre de la excepción y su mensaje en la última línea no vacía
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
