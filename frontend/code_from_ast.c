#include "code_from_ast.h"

#define DOT_MAX_CAND    128   // макс. длина одного кандидата
#define DOT_MAX_FACTOR  12    // макс. множитель в шаблоне
#define DOT_MAX_EXP     7     // макс. показатель степени
#define DOT_NO_BEST     ((size_t)-1)

// ============================================================
typedef struct {
    char   text[DOT_MAX_CAND];
    size_t len;
} BestCandidate;

static void EmitIdent(FILE* out, const char* name);
static void EmitNumber(FILE* out, long long v);

/////////////////////////////////////////////////////////// PRINT AST AS CODE ///////////////////////////////////////////////////////////
static int OpPrec(int op) {
    switch (op) {
        case OP_OR: return 1;
        case OP_AND: return 2;
        case OP_EQ: case OP_NE: return 3;
        case OP_LT: case OP_GT: case OP_LE: case OP_GE: return 4;
        case OP_ADD: case OP_SUB: return 5;
        case OP_MUL: case OP_DIV: return 6;
        case OP_SQRT: return 7;
        default: return 100;
    }
}

static void PrintIndent(FILE* out, int depth) {
    for (int i = 0; i < depth; i++) fprintf(out, "    ");
}

static void PrintExprPrec(FILE* out, const Node* node, int min_prec);
static void PrintExpr(FILE* out, const Node* node);
static void PrintStmt(FILE* out, const Node* node, int depth);
static void PrintBlock(FILE* out, const Node* block, int depth);

static void PrintCallArgs(FILE* out, const Node* args) {
    for (const Node* arg = args; arg != NULL; arg = arg->next) {
        PrintExpr(out, arg);
        if (arg->next != NULL) fprintf(out, ", ");
    }
}

static void PrintExpr(FILE* out, const Node* node) {
    if (node == NULL) { fprintf(out, "0"); return; }
    PrintExprPrec(out, node, 0);
}

static void PrintExprOp(FILE* out, const Node* node, int min_prec) {
    int op = node->atom.value.op_code;

    if (op == OP_SQRT) {
        EmitIdent(out, "sqrt");
        fprintf(out, " )");
        PrintExpr(out, node->left);
        fprintf(out, "(");
        return;
    }

    // Унарный минус
    if (op == OP_SUB && node->left != NULL && node->left->type == TYPE_VAL && node->left->atom.value.num == 0) {
        int need_paren = (7 < min_prec);
        if (need_paren) fprintf(out, ")");
        fprintf(out, "-");
        PrintExprPrec(out, node->right, 7);
        if (need_paren) fprintf(out, "(");
        return;
    }

    int prec = OpPrec(op);
    int need_paren = (prec < min_prec);
    if (need_paren) fprintf(out, ")");

    PrintExprPrec(out, node->left, prec);
    fprintf(out, " %s ", OpCodeName(op));

    int rprec = prec + ((op == OP_DIV || op == OP_SUB) ? 1 : 0);
    PrintExprPrec(out, node->right, rprec);

    if (need_paren) fprintf(out, "(");
}

static void PrintExprPrec(FILE* out, const Node* node, int min_prec) {
    if (node == NULL) { fprintf(out, "0"); return; }

    switch (node->type) {
        case TYPE_VAL:
            EmitNumber(out, node->atom.value.num);
            break;

        case TYPE_VAR:
            EmitIdent(out, node->atom.value.var_name);
            break;

        case TYPE_CALL:
            EmitIdent(out, node->atom.value.var_name);
            fprintf(out, ")");
            PrintCallArgs(out, node->left);
            fprintf(out, "(");
            break;
        
        case TYPE_OP:
            PrintExprOp(out, node, min_prec);
            break;

        default:
            fprintf(out, "/*expr:%d*/0", (int)node->type);
            break;
    }
}


/////////////////////////////////////////////////////////// PRINT STATEMENTS ///////////////////////////////////////////////////////////
static void PrintDeclStmt(FILE* out, const Node* node);
static void PrintIfStmt(FILE* out, const Node* node, int depth);
static void PrintWhileStmt(FILE* out, const Node* node, int depth);

static void PrintStmt(FILE* out, const Node* node, int depth) {
    if (node == NULL) { fprintf(out, ";\n"); return; }

    switch (node->type) {
        case TYPE_ASSIGN:
            PrintExpr(out, node->left);
            fprintf(out, " = ");
            PrintExpr(out, node->right);
            fprintf(out, ";\n");
            break;

        case TYPE_PRINT:
            EmitIdent(out, "print");
            fprintf(out, " ");
            PrintExpr(out, node->left);
            fprintf(out, ";\n");
            break;
        
        case TYPE_INPUT:
            EmitIdent(out, "input");
            fprintf(out, " ");
            EmitIdent(out, node->atom.value.var_name);
            fprintf(out, ";\n");
            break;

        case TYPE_RETURN:
            EmitIdent(out, "return");
            if (node->left != NULL) {
                fprintf(out, " ");
                PrintExpr(out, node->left);
            }
            fprintf(out, ";\n");
            break;

        case TYPE_CALL:
            EmitIdent(out, "call");
            fprintf(out, " ");
            EmitIdent(out, node->atom.value.var_name);
            fprintf(out, " ) ");
            PrintCallArgs(out, node->left);
            fprintf(out, "(;\n");
            break;

        case TYPE_DECL:  PrintDeclStmt(out, node); break;
        case TYPE_BLOCK: PrintBlock(out, node, depth); break;
        case TYPE_IF:    PrintIfStmt(out, node, depth); break;
        case TYPE_WHILE: PrintWhileStmt(out, node, depth); break;
        case TYPE_VAL: case TYPE_VAR: case TYPE_OP: PrintExpr(out, node); fprintf(out, ";\n"); break;

        default: fprintf(out, "/* unknown node %d */;\n", (int)node->type); break;
    }
}

static void PrintDeclStmt(FILE* out, const Node* node) {
    EmitIdent(out, "int");
    fprintf(out, " ");
    EmitIdent(out, node->atom.value.var_name);
    if (node->left != NULL) {
        fprintf(out, " = ");
        PrintExpr(out, node->left);
    }

    const Node* next = node->next;
    while (next != NULL && next->type == TYPE_DECL) {
        fprintf(out, ", ");
        EmitIdent(out, next->atom.value.var_name);
        if (next->left != NULL) {
            fprintf(out, " = ");
            PrintExpr(out, next->left);
        }
        next = next->next;
    }
    fprintf(out, ";\n");
}

static void PrintIfStmt(FILE* out, const Node* node, int depth) {
    EmitIdent(out, "if");
    fprintf(out, " )");
    PrintExpr(out, node->left);
    fprintf(out, "( ");

    const Node* then_b = node->right;
    const Node* else_b = NULL;
    
    if (then_b != NULL && then_b->next != NULL) {
        if (then_b->type == TYPE_DECL && then_b->next->type == TYPE_DECL) {
            // DECL-цепочка (int a, b;) — не else
        } else {
            else_b = then_b->next;
        }
    }

    if (then_b == NULL) {
        fprintf(out, ";\n");
    } else if (then_b->type == TYPE_BLOCK) {
        PrintBlock(out, then_b, depth);
    } else {
        PrintStmt(out, then_b, depth);
    }

    if (else_b != NULL) {
        PrintIndent(out, depth);
        EmitIdent(out, "else");
        fprintf(out, " ");
        if (else_b->type == TYPE_BLOCK) {
            PrintBlock(out, else_b, depth);
        } else {
            PrintStmt(out, else_b, depth);
        }
    }
}

static void PrintWhileStmt(FILE* out, const Node* node, int depth) {
    EmitIdent(out, "while");
    fprintf(out, " )");
    PrintExpr(out, node->left);
    fprintf(out, "( ");
    const Node* body = node->right;
    if (body == NULL) {
        fprintf(out, ";\n");
    } else if (body->type == TYPE_BLOCK) {
        PrintBlock(out, body, depth);
    } else {
        PrintStmt(out, body, depth);
    }
}

static void PrintBlock(FILE* out, const Node* block, int depth) {
    if (block == NULL) {
        fprintf(out, "} {\n");
        return;
    }

    fprintf(out, "}\n");

    const Node* stmt = block->left;
    while (stmt != NULL) {
        PrintIndent(out, depth + 1);
        PrintStmt(out, stmt, depth + 1);

        const Node* next = stmt->next;
        if (stmt->type == TYPE_DECL) {
            while (next != NULL && next->type == TYPE_DECL)
                next = next->next;
        }
        stmt = next;
    }

    PrintIndent(out, depth);
    fprintf(out, "{\n");
}


static void PrintFuncDecl(FILE* out, const Node* func) {
    if (func == NULL || func->type != TYPE_FUNC) return;

    EmitIdent(out, "func");
    fprintf(out, " ");
    EmitIdent(out, func->atom.value.var_name);
    fprintf(out, " ) ");
    const Node* par = func->left;
    while (par != NULL) {
        EmitIdent(out, par->atom.value.var_name);
        par = par->next;
        if (par != NULL) fprintf(out, ", ");
    }
    fprintf(out, "( ");

    PrintBlock(out, func->right, 0);
}


void PrintProgramAsCode(FILE* out, const Node* root) {
    HARD_ASSERT(out != NULL, NULL_ERROR);

    if (root == NULL) {
        fprintf(out, "// empty program\n");
        return;
    }

    for (const Node* func = root; func != NULL; func = func->next) {
        if (func->type != TYPE_FUNC) continue;
        PrintFuncDecl(out, func);
        fprintf(out, "\n");
    }
}







/////////////////////////////////////////////////////////// ENCODE DOTS — HELPERS ///////////////////////////////////////////////////////////
static void AppendDots(char* buf, size_t* len, size_t cap, int count) {
    for (int i = 0; i < count && *len + 1 < cap; i++)
        buf[(*len)++] = '.';
    buf[*len] = '\0';
}

static void AppendSymbol(char* buf, size_t* len, size_t cap, char sym) {
    if (*len + 1 < cap) {
        buf[(*len)++] = sym;
        buf[*len] = '\0';
    }
}

// ============================================================
static void BestReset(BestCandidate* best) {
    best->text[0] = '\0';
    best->len = DOT_NO_BEST;
}

static void BestConsider(BestCandidate* best, const char* text) {
    size_t len = strlen(text);
    if (len < best->len) {
        memcpy(best->text, text, len + 1);
        best->len = len;
    }
}

/////////////////////////////////////////////////////////// ENCODE DOTS — TEMPLATES ///////////////////////////////////////////////////////////

// ----- Шаблон 1: прямая запись v точками (v ≤ 12) -----
static void TryDirectDots(long long val, BestCandidate* best) {
    if (val < 1 || val > DOT_MAX_FACTOR) return;

    char buf[DOT_MAX_CAND] = {};
    size_t len = 0;
    AppendDots(buf, &len, sizeof(buf), (int)val);
    BestConsider(best, buf);
}

// ----- Шаблон 2: v = a * b -----
static void TryProductPair(long long val, BestCandidate* best) {
    for (int a = 2; a <= DOT_MAX_FACTOR; a++) {
        if (val % a != 0) continue;
        long long b = val / a;
        if (b < 1 || b > DOT_MAX_FACTOR) continue;

        char buf[DOT_MAX_CAND] = {};
        size_t len = 0;
        AppendDots(buf, &len, sizeof(buf), a);
        AppendSymbol(buf, &len, sizeof(buf), '*');
        AppendDots(buf, &len, sizeof(buf), (int)b);
        BestConsider(best, buf);
    }
}

// ----- Шаблон 3: v = a ^ b -----
static void TryPower(long long val, BestCandidate* best) {
    for (int a = 2; a <= DOT_MAX_FACTOR; a++) {
        for (int b = 2; b <= DOT_MAX_EXP; b++) {
            long long p = 1;
            for (int i = 0; i < b; i++) p *= a;
            if (p != val) continue;

            char buf[DOT_MAX_CAND] = {};
            size_t len = 0;
            AppendDots(buf, &len, sizeof(buf), a);
            AppendSymbol(buf, &len, sizeof(buf), '^');
            AppendDots(buf, &len, sizeof(buf), b);
            BestConsider(best, buf);
        }
    }
}

// ----- Шаблон 4: v = a * b ± c -----
static void TryProductWithOffset(long long val, BestCandidate* best) {
    for (int a = 2; a <= DOT_MAX_FACTOR; a++) {
        for (int b = 2; b <= DOT_MAX_FACTOR; b++) {
            long long ab = (long long)a * b;
            for (int sign = 0; sign < 2; sign++) {
                long long c = sign ? (ab - val) : (val - ab);
                if (c < 1 || c > DOT_MAX_FACTOR) continue;

                char buf[DOT_MAX_CAND] = {};
                size_t len = 0;
                AppendDots(buf, &len, sizeof(buf), a);
                AppendSymbol(buf, &len, sizeof(buf), '*');
                AppendDots(buf, &len, sizeof(buf), b);
                AppendSymbol(buf, &len, sizeof(buf), sign ? '-' : '+');
                AppendDots(buf, &len, sizeof(buf), (int)c);
                BestConsider(best, buf);
            }
        }
    }
}

// ----- Шаблон 5: v = a * b * c -----
static void TryTripleProduct(long long val, BestCandidate* best) {
    for (int a = 2; a <= DOT_MAX_FACTOR; a++) {
        for (int b = 2; b <= DOT_MAX_FACTOR; b++) {
            long long ab = (long long)a * b;
            if (val % ab != 0) continue;
            long long c = val / ab;
            if (c < 1 || c > DOT_MAX_FACTOR) continue;

            char buf[DOT_MAX_CAND] = {};
            size_t len = 0;
            AppendDots(buf, &len, sizeof(buf), a);
            AppendSymbol(buf, &len, sizeof(buf), '*');
            AppendDots(buf, &len, sizeof(buf), b);
            AppendSymbol(buf, &len, sizeof(buf), '*');
            AppendDots(buf, &len, sizeof(buf), (int)c);
            BestConsider(best, buf);
        }
    }
}

// ----- Шаблон 6: v = a ^ b ± c -----
static void TryPowerWithOffset(long long val, BestCandidate* best) {
    for (int a = 2; a <= DOT_MAX_FACTOR; a++) {
        for (int b = 2; b <= DOT_MAX_EXP; b++) {
            long long p = 1;
            for (int i = 0; i < b; i++) p *= a;
            for (int sign = 0; sign < 2; sign++) {
                long long c = sign ? (p - val) : (val - p);
                if (c < 1 || c > DOT_MAX_FACTOR) continue;

                char buf[DOT_MAX_CAND] = {};
                size_t len = 0;
                AppendDots(buf, &len, sizeof(buf), a);
                AppendSymbol(buf, &len, sizeof(buf), '^');
                AppendDots(buf, &len, sizeof(buf), b);
                AppendSymbol(buf, &len, sizeof(buf), sign ? '-' : '+');
                AppendDots(buf, &len, sizeof(buf), (int)c);
                BestConsider(best, buf);
            }
        }
    }
}

// ----- Шаблон 7: v = a ^ b * c ± d -----
static void TryPowerProductWithOffset(long long val, BestCandidate* best) {
    for (int a = 2; a <= DOT_MAX_FACTOR; a++) {
        for (int b = 2; b <= DOT_MAX_EXP; b++) {
            long long p = 1;
            for (int i = 0; i < b; i++) p *= a;

            for (int c = 1; c <= DOT_MAX_FACTOR; c++) {
                long long pc = p * c;

                // точное совпадение: a^b * c = v
                if (pc == val) {
                    char buf[DOT_MAX_CAND] = {};
                    size_t len = 0;
                    AppendDots(buf, &len, sizeof(buf), a);
                    AppendSymbol(buf, &len, sizeof(buf), '^');
                    AppendDots(buf, &len, sizeof(buf), b);
                    AppendSymbol(buf, &len, sizeof(buf), '*');
                    AppendDots(buf, &len, sizeof(buf), c);
                    BestConsider(best, buf);
                }

                // с поправкой: a^b * c ± d = v
                for (int sign = 0; sign < 2; sign++) {
                    long long d = sign ? (pc - val) : (val - pc);
                    if (d < 1 || d > DOT_MAX_FACTOR) continue;

                    char buf[DOT_MAX_CAND] = {};
                    size_t len = 0;
                    AppendDots(buf, &len, sizeof(buf), a);
                    AppendSymbol(buf, &len, sizeof(buf), '^');
                    AppendDots(buf, &len, sizeof(buf), b);
                    AppendSymbol(buf, &len, sizeof(buf), '*');
                    AppendDots(buf, &len, sizeof(buf), c);
                    AppendSymbol(buf, &len, sizeof(buf), sign ? '-' : '+');
                    AppendDots(buf, &len, sizeof(buf), (int)d);
                    BestConsider(best, buf);
                }
            }
        }
    }
}

/////////////////////////////////////////////////////////// ENCODE DOTS — ENTRY ///////////////////////////////////////////////////////////
void EncodeDots(char* out, size_t cap, long long val) {
    HARD_ASSERT(out != NULL && cap > 0, NULL_ERROR);
    int is_neg = 0;

    if (val == 0) { snprintf(out, cap, ".-."); return; }
    if (val < 0)  { is_neg = 1; val *= -1; }

    BestCandidate best = {};
    BestReset(&best);

    TryDirectDots             (val, &best);
    TryProductPair            (val, &best);
    TryPower                  (val, &best);
    TryProductWithOffset      (val, &best);
    TryTripleProduct          (val, &best);
    TryPowerWithOffset        (val, &best);
    TryPowerProductWithOffset (val, &best);

    if (best.len == DOT_NO_BEST) {
        if ((size_t)val < cap) {
            for (long long i = 0; i < val; i++) out[i] = '.';
            out[val] = '\0';
        } else {
            snprintf(out, cap, ".-.");   // не влезло
        }
        return;
    }
    
    if (is_neg)
        snprintf(out, cap, "-%s", best.text);
    else
        snprintf(out, cap, "%s", best.text);
}

/////////////////////////////////////////////////////////// EMIT ///////////////////////////////////////////////////////////
// EmitIdent: строка -> последовательность !!...!!
static void EmitIdent(FILE* out, const char* name) {
    HARD_ASSERT(out != NULL && name != NULL, NULL_ERROR);
    for (const char* p = name; *p; p++) {
        char buf[128] = {};
        EncodeDots(buf, sizeof(buf), (unsigned char)*p);
        fprintf(out, "!!%s!!", buf);
    }
}

// EmitNumber: число -> ??...??
static void EmitNumber(FILE* out, long long val) {
    HARD_ASSERT(out != NULL, NULL_ERROR);
    char buf[128] = {};
    EncodeDots(buf, sizeof(buf), val);
    fprintf(out, "??%s??", buf);
}