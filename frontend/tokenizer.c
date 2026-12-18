#include "tokenizer.h"

typedef struct {
    const char* text;
    size_t      len;
    int         kw;
} KeywordEntry;

static const KeywordEntry KEYWORDS[] = {
    { "if",     2, KW_IF     },
    { "while",  5, KW_WHILE  },
    { "int",    3, KW_INT    },
    { "else",   4, KW_ELSE   },
    { "print",  5, KW_PRINT  },
    { "input",  5, KW_INPUT  },
    { "return", 6, KW_RETURN },
    { "func",   4, KW_FUNC   },
    { "call",   4, KW_CALL   },
    { "sqrt",   4, KW_SQRT   }
};

static const size_t KEYWORDS_COUNT = sizeof(KEYWORDS) / sizeof(KEYWORDS[0]);

#define MAX_IDENT_CHARS 256

// =============================================================== HELPERS ===============================================================
static void  PushToken(TokenizedCode* tc, Token tok);
static Token MakeToken(AtomKind kind, size_t line, size_t col);
static void  PushPunct(TokenizedCode* tc, char punct, size_t line, size_t col);
static void  PushOp(TokenizedCode* tc, int op_code, size_t line, size_t col);
static void  PushNum(TokenizedCode* tc, long long val, size_t line, size_t col);
static int   KeywordFromSlice(const char* str, size_t sz);
static void  LexErr(TokenizedCode* tc, size_t line, size_t col, const char* msg);
static int   IsAlnumChar(int ch);

static void PushToken(TokenizedCode* tc, Token tok) {
    if (tc->len == tc->cap) {
        size_t new_cap = tc->cap ? tc->cap * 2 : 256;
        Token* p_tokens = (Token*)realloc(tc->tokens, new_cap * sizeof(Token));
        HARD_VERIFY(p_tokens != NULL, NULL_MEMORY_ERR);
        tc->tokens = p_tokens;
        tc->cap = new_cap;
    }
    tc->tokens[tc->len++] = tok;
}

static Token MakeToken(AtomKind kind, size_t line, size_t col) {
    Token tok = {};
    tok.atom.kind = kind;
    tok.line = line;
    tok.col = col;
    return tok;
}

static void PushPunct(TokenizedCode* tc, char punct, size_t line, size_t col) {
    Token tok = MakeToken(ATOM_PUNCT, line, col);
    tok.atom.value.punct = punct;
    PushToken(tc, tok);
}

static void PushOp(TokenizedCode* tc, int op_code, size_t line, size_t col) {
    Token tok = MakeToken(ATOM_OP, line, col);
    tok.atom.value.op_code = op_code;
    PushToken(tc, tok);
}

static void PushNum(TokenizedCode* tc, long long val, size_t line, size_t col) {
    Token tok = MakeToken(ATOM_NUM, line, col);
    tok.atom.value.num = val;
    PushToken(tc, tok);
}

static int KeywordFromSlice(const char* str, size_t sz) {
    HARD_ASSERT(str != NULL, NULL_ERROR);

    for (size_t i = 0; i < KEYWORDS_COUNT; i++) {
        if (KEYWORDS[i].len != sz) continue;
        if (memcmp(KEYWORDS[i].text, str, sz) == 0)
            return KEYWORDS[i].kw;
    }
    return KW_UNKNOWN;
}

static void LexErr(TokenizedCode* tc, size_t line, size_t col, const char* msg) {
    tc->err_cnt++;
    fprintf(stderr, "lexer error at %zu:%zu: %s\n", line, col, msg);
}

static int IsAlnumChar(int ch) {
    return isalnum(ch) || (ch == '_');
}

// =============================================================== TokenizedCode LifeCycle ===============================================================

void InitTokenizedCode(TokenizedCode* tc) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);

    tc->tokens = NULL;
    tc->len = 0;
    tc->cap = 0;
    tc->line = 1;
    tc->col = 1;
    tc->err_cnt = 0;
}

void FreeTokenizedCode(TokenizedCode* tc) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);
    for (size_t i = 0; i < tc->len; i++)
        AtomFree(&tc->tokens[i].atom);
    
    free(tc->tokens);
    tc->tokens = NULL;
    tc->len = tc->cap = 0;
    tc->line = tc->col = 1;
    tc->err_cnt = 0;
}

// ==============================================================================================================================
static size_t LexExclaimWord(TokenizedCode* tc, const char* code, size_t len, size_t start_pos);
static int    ReadExclaimOne(TokenizedCode* tc, const char* code, size_t len, size_t* pos, size_t line, size_t col, long long* out_val);
static size_t LexDots(TokenizedCode* tc, const char* code, size_t len, size_t pos);
static size_t LexQuestionNumber(TokenizedCode* tc, const char* code, size_t len, size_t start_pos);
static size_t LexComment(TokenizedCode* tc, const char* code, size_t len, size_t pos);

// ==============================================================================================================================

void SkipSpaces(const char* str, size_t len, size_t* ind) {
    while (*ind < len && str[*ind] == ' ') (*ind)++;
}

static int EvalInnerExpr(const char* str, size_t len, long long* out) {
    HARD_ASSERT(str != NULL, NULL_ERROR);
    HARD_ASSERT(out != NULL, NULL_ERROR);

    size_t ind = 0;
    long long val = 0;
    int neg = 0;

    if (ind < len && str[ind] == '-') {
        neg = 1;
        ind++;
        SkipSpaces(str, len, &ind);
    }

    SkipSpaces(str, len, &ind);
    if (ind >= len || str[ind] != '.') return 1;
    while (ind < len && str[ind] == '.') { val++; ind++; }

    while (ind < len) {
        SkipSpaces(str, len, &ind);
        if (ind >= len) break;

        char ch = str[ind];
        long long rhs = 0;

        if (ch == '\t') {
            ind++;
            SkipSpaces(str, len, &ind);
            if (ind >= len || str[ind] != '.') return 1;
            while (ind < len && str[ind] == '.') { rhs++; ind++; }
            val = val * rhs;
        } else if (ch == '+' || ch == '-' || ch == '*' || ch == '^') {
            ind++;
            SkipSpaces(str, len, &ind);
            if (ind >= len || str[ind] != '.') return 1;
            while (ind < len && str[ind] == '.') { rhs++; ind++; }

            switch (ch) {
                case '+': val = val + rhs; break;
                case '-': val = val - rhs; break;
                case '*': val = val * rhs; break;
                case '^': {
                    if (rhs < 0) return 1;
                    long long res = 1;
                    for (long long k = 0; k < rhs; k++) res *= val;
                    val = res;
                    break;
                }
            }
        } else {
            return 1;
        }
    }

    *out = neg ? -val : val;
    return 0;
}

size_t LexOp(TokenizedCode* tc, const char* code, size_t len, size_t pos) {
    unsigned char ch = (unsigned char)code[pos];

    if (pos + 1 < len) {
        char nch = code[pos + 1];
        int op = OP_UNKNOWN;
        if      (ch == '=' && nch == '=') op = OP_EQ;
        else if (ch == '!' && nch == '=') op = OP_NE;
        else if (ch == '<' && nch == '=') op = OP_LE;
        else if (ch == '>' && nch == '=') op = OP_GE;

        if (op != OP_UNKNOWN) {
            PushOp(tc, op, tc->line, tc->col);
            tc->col += 2;
            return 2;
        }
    }

    int op = OP_UNKNOWN;
    switch (ch) {
        case '+': op = OP_ADD;    break;
        case '-': op = OP_SUB;    break;
        case '*': op = OP_MUL;    break;
        case '/': op = OP_DIV;    break;
        case '=': op = OP_ASSIGN; break;
        case '<': op = OP_LT;     break;
        case '>': op = OP_GT;     break;
        case '&': op = OP_AND;    break;
        case '|': op = OP_OR;     break;
    }    
    if (op != OP_UNKNOWN) {
        PushOp(tc, op, tc->line, tc->col);
        tc->col++;
        return 1;
    }
    return 0;
}

void TokenizeCode(TokenizedCode* tc, const char* code, size_t len) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);
    HARD_ASSERT(code != NULL, NULL_ERROR);

    size_t pos = 0;

    while (pos < len) {
        unsigned char ch = (unsigned char)code[pos];

        if (ch == ' ' || ch == '\t') { pos++; tc->col++; continue; }
        if (ch == '\r') { pos++; continue; }
        if (ch == '\n') {
            pos++; tc->line++; tc->col = 1;
            continue;
        }

        if (ch == '.') { pos = LexDots(tc, code, len, pos); continue; }
        if (ch == '!' && pos + 1 < len && code[pos + 1] == '!') { pos = LexExclaimWord(tc, code, len, pos); continue; }
        if (ch == '?' && pos + 1 < len && code[pos + 1] == '?') { pos = LexQuestionNumber(tc, code, len, pos); continue; }
        if (ch == '@' && pos + 1 < len && code[pos + 1] == '@') { pos = LexComment(tc, code, len, pos); continue; }

        size_t step = LexOp(tc, code, len, pos);
        if (step != 0) { pos += step; continue; }

        switch (ch) {
            case ')': PushPunct(tc, '(', tc->line, tc->col); pos++; tc->col++; continue;
            case '(': PushPunct(tc, ')', tc->line, tc->col); pos++; tc->col++; continue;
            case '}': PushPunct(tc, '{', tc->line, tc->col); pos++; tc->col++; continue;
            case '{': PushPunct(tc, '}', tc->line, tc->col); pos++; tc->col++; continue;

            case ';': PushPunct(tc, ';', tc->line, tc->col); pos++; tc->col++; continue;
            case ',': PushPunct(tc, ',', tc->line, tc->col); pos++; tc->col++; continue;

            default: break;
        }

        char msg[80] = {};
        snprintf(msg, sizeof(msg), "unexpected character 0x%02X, '%c'", ch, ch);
        LexErr(tc, tc->line, tc->col, msg);
        pos++;
        tc->col++;
    }

    PushToken(tc, MakeToken(ATOM_EOF, tc->line, tc->col));
}

// =================================================================================
static size_t LexComment(TokenizedCode* tc, const char* code, size_t len, size_t pos) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);
    HARD_ASSERT(code != NULL, NULL_ERROR);
    size_t start_line = tc->line;
    size_t start_col  = tc->col;
    
    pos += 2;
    tc->col += 2;

    while (pos + 1 < len && !(code[pos] == '@' && code[pos + 1] == '@')) {
        if (code[pos] == '\n') {
            tc->line++;
            tc->col = 1;
        } else {
            tc->col++;
        }
        pos++;
    }

    if (pos + 1 >= len) {
        LexErr(tc, start_line, start_col, "unterminated comment (missing closing '@@')");
        return len;
    }

    pos += 2;
    tc->col += 2;

    return pos;
}

static size_t LexDots(TokenizedCode* tc, const char* code, size_t len, size_t pos) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);
    HARD_ASSERT(code != NULL, NULL_ERROR);

    size_t line = tc->line;
    size_t col  = tc->col;
    long long num = 0;

    while (pos < len && code[pos] == '.') {
        num++;
        pos++;
        tc->col++;
    }

    PushNum(tc, num, line, col);
    return pos;
}

static size_t LexQuestionNumber(TokenizedCode* tc, const char* code, size_t len, size_t start_pos) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);
    HARD_ASSERT(code != NULL, NULL_ERROR);

    size_t line = tc->line;
    size_t col  = tc->col;
    size_t pos  = start_pos;

    if ((pos + 1 < len && code[pos] == '?' && code[pos + 1] == '?') == 0) return pos;

    size_t expr_start = pos + 2;
    size_t expr_end = expr_start;
    while (expr_end + 1 < len && ((code[expr_end] == '?' && code[expr_end + 1] == '?') == 0)) {
        expr_end++;
    }
    if (expr_end + 1 >= len) {
        LexErr(tc, line, col, "unclosed '?\?'");
        return len;
    }

    long long val = 0;
    if (EvalInnerExpr(code + expr_start, expr_end - expr_start, &val) != 0) {
        LexErr(tc, line, col, "invalid expression inside '?\?...?\?'");
        pos = expr_end + 2;
        tc->col += pos - start_pos;
        return pos;
    }

    PushNum(tc, val, line, col);

    pos = expr_end + 2;
    tc->col += pos - start_pos;
    return pos;
}

static int ReadExclaimOne(TokenizedCode* tc, const char* code, size_t len, size_t* ppos, size_t line, size_t col, long long* out_val) {
    size_t pos = *ppos;
    if (!(pos + 1 < len && code[pos] == '!' && code[pos + 1] == '!')) return 1;

    size_t expr_start = pos + 2;
    size_t expr_end = expr_start;
    while (expr_end + 1 < len && ((code[expr_end] == '!' && code[expr_end + 1] == '!') == 0)) {
        expr_end++;
    }
    if (expr_end + 1 >= len) {
        LexErr(tc, line, col, "unclosed '!!'");
        return 1;
    }

    if (EvalInnerExpr(code + expr_start, expr_end - expr_start, out_val) != 0) {
        LexErr(tc, line, col, "invalid expression inside '!!...!!'");
        *ppos = expr_end + 2;
        tc->col += (*ppos) - pos;
        return 1;
    }

    *ppos = expr_end + 2;
    tc->col += (*ppos) - pos;
    return 0;
}

static size_t LexExclaimWord(TokenizedCode* tc, const char* code, size_t len, size_t start_pos) {
    HARD_ASSERT(tc != NULL, NULL_ERROR);
    HARD_ASSERT(code != NULL, NULL_ERROR);

    size_t line = tc->line;
    size_t col  = tc->col;
    size_t pos  = start_pos;

    char word_buf[MAX_IDENT_CHARS + 1] = {};
    size_t word_len = 0;

    while (1) {
        if (word_len > 0) {
            while (pos < len && code[pos] == '@' && pos + 1 < len && code[pos + 1] == '@')
                pos = LexComment(tc, code, len, pos);
        }

        long long val = 0;
        size_t before = pos;
        if (ReadExclaimOne(tc, code, len, &pos, line, col, &val) != 0) {
            if (pos == before) break;
            continue;
        }

        int ascii = (int)(val & 0x7F);
        if (IsAlnumChar(ascii) == 0) {
            char msg[80] = {};
            snprintf(msg, sizeof(msg), "ASCII code %d (0x%02X) is not letter/digit", ascii, ascii);
            LexErr(tc, line, col, msg);
        } else if (word_len < MAX_IDENT_CHARS) {
            word_buf[word_len++] = (char)ascii;
        }
    }

    if (word_len == 0) return pos;

    word_buf[word_len] = '\0';

    int kw = KeywordFromSlice(word_buf, word_len);
    if (kw != KW_UNKNOWN) {
        Token t = MakeToken(ATOM_KW, line, col);
        t.atom.value.kw = kw;
        PushToken(tc, t);
    } else {
        Token t = MakeToken(ATOM_VAR, line, col);
        t.atom.value.var_name = (char*)malloc(word_len + 1);
        HARD_VERIFY(t.atom.value.var_name != NULL, NULL_MEMORY_ERR);
        memcpy(t.atom.value.var_name, word_buf, word_len + 1);
        PushToken(tc, t);
    }

    return pos;
}




/////////////////////////////////////////////////////////// TokenizedCodePrint ///////////////////////////////////////////////////////////

static const char* AtomKindStr(AtomKind kind) {
    switch (kind) {
        case ATOM_NUM:   return "NUM  ";
        case ATOM_VAR:   return "VAR  ";
        case ATOM_OP:    return "OP   ";
        case ATOM_KW:    return "KW   ";
        case ATOM_PUNCT: return "PUNCT";
        case ATOM_EOF:   return "EOF  ";
        default:         return "?    ";
    }
}

static const char* KwName(int kw) {
    switch (kw) {
        case KW_IF:     return "if";
        case KW_WHILE:  return "while";
        case KW_INT:    return "int";
        case KW_ELSE:   return "else";
        case KW_PRINT:  return "print";
        case KW_INPUT:  return "input";
        case KW_RETURN: return "return";
        case KW_FUNC:   return "func";
        case KW_CALL:   return "call";
        case KW_SQRT:   return "sqrt";
        default:        return "?";
    }
}

void TokenPrint(const Token* tok, size_t idx, FILE* out) {
    HARD_ASSERT(tok != NULL, NULL_ERROR);
    HARD_ASSERT(out != NULL, NULL_ERROR);

    fprintf(out, "[%3zu] %3zu:%-3zu %s  ", idx, tok->line, tok->col, AtomKindStr(tok->atom.kind));

    switch (tok->atom.kind) {
        case ATOM_NUM:
            fprintf(out, "num = %lld\n", tok->atom.value.num);
            break;
        case ATOM_VAR:
            fprintf(out, "var = \"%s\" (len=%zu)\n",
                    tok->atom.value.var_name ? tok->atom.value.var_name : "(null)",
                    tok->atom.value.var_name ? strlen(tok->atom.value.var_name) : 0);
            break;
        case ATOM_OP:
            fprintf(out, "op  = %2d (%s)\n", tok->atom.value.op_code, OpCodeName(tok->atom.value.op_code));
            break;
        case ATOM_KW:
            fprintf(out, "kw  = %2d (%s)\n", tok->atom.value.kw, KwName(tok->atom.value.kw));
            break;
        case ATOM_PUNCT:
            fprintf(out, "punct = '%c' (0x%02X)\n", tok->atom.value.punct, (unsigned char)tok->atom.value.punct);
            break;
        case ATOM_EOF:
            fprintf(out, "EOF\n");
            break;
        default:
            fprintf(out, "?\n");
            break;
    }
}

void TokenizedCodePrint(const TokenizedCode* tc, FILE* out) {
    #ifndef SPY_DEBUG_TOKENS
        return;
    #endif

    HARD_ASSERT(tc != NULL, NULL_ERROR);
    HARD_ASSERT(out != NULL, NULL_ERROR);

    fprintf(out, "=== TokenizedCode: %zu token(s), err_cnt=%d ===\n", tc->len, tc->err_cnt);

    for (size_t i = 0; i < tc->len; i++)
        TokenPrint(&tc->tokens[i], i, out);

    fprintf(out, "=== end (%zu tokens) ===\n", tc->len);
}