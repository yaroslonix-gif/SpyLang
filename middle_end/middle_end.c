#include "middle_end.h"
#include "save_tree.h"

const char* GetFileName(const int argc, const char* argv[]);

int main(const int argc, const char* argv[]) {
    START_LOGG;
    PrepareLog();

    if (CreateDir("build") == -1) {
        LOGG("cannot create 'build'\n");
        STOP_LOGG;
        return 1;
    }

    const char* file_name = GetFileName(argc, argv);
    if (file_name == NULL) {
        LOGG("wrong arguments\n");
        STOP_LOGG;
        return 1;
    }

    const char* save_filename = GetSaveFileName(file_name);

    struct bin_tree tree = {};
    InitTree(&tree);

    VarTable vt = {};
    VarTableInit(&vt);
    FuncTable ft = {};
    FuncTableInit(&ft);

    if (LoadTreeFromFile(&tree, &vt, &ft, save_filename) != 0) {
        LOGG("cannot load '%s'\n", save_filename);
        FuncTableFree(&ft);
        VarTableFree(&vt);
        DestroyTree(&tree);
        STOP_LOGG;
        return 1;
    }

    if (tree.root != NULL) {
        Node* simplified = Simplify(tree.root);
        if (simplified != NULL) {
            _DestroySubTree(tree.root);
            tree.root = simplified;
        }
    }

    if (SaveTreeToFile(&tree, &vt, &ft, save_filename) != 0)
        LOGG("FAILED to save '%s'\n", save_filename);
    else
        LOGG("saved %s\n", save_filename);

    FuncTableFree(&ft);
    VarTableFree(&vt);
    DestroyTree(&tree);

    printf("ok\n");
    STOP_LOGG;
    return 0;
}

const char* GetFileName(const int argc, const char* argv[]) {
    HARD_ASSERT(argv != NULL, NULL_ERROR);
    if (argc != 2) return NULL;
    return argv[1];
}

/////////////////////////////////////////////////////////// ПРОТОТИПЫ: SIMPLIFY ///////////////////////////////////////////////////////////
static Node* SimplifyAdd(Node* left, Node* right);
static Node* SimplifySub(Node* left, Node* right);
static Node* SimplifyMul(Node* left, Node* right);
static Node* SimplifyDiv(Node* left, Node* right);

static Node* SimplifyOp       (const Node* node);
static Node* SimplifyFunc     (const Node* node);
static Node* SimplifyBlock    (const Node* node);
static Node* SimplifyAssign   (const Node* node);
static Node* SimplifyDecl     (const Node* node);
static Node* SimplifyIf       (const Node* node);
static Node* SimplifyWhile    (const Node* node);
static Node* SimplifyPrint    (const Node* node);
static Node* SimplifyReturn   (const Node* node);
static Node* SimplifyCall     (const Node* node);
static Node* CopySubTreeNoNext(const Node* node);

/////////////////////////////////////////////////////////// HELPERS ///////////////////////////////////////////////////////////
int IsZero(const Node* node) {
    if (node == NULL) return 0;

    return node->type == TYPE_VAL && node->atom.value.num == 0;
}

int IsOne(const Node* node) {
    if (node == NULL) return 0;

    return node->type == TYPE_VAL && node->atom.value.num == 1;
}

/////////////////////////////////////////////////////////// COPY ///////////////////////////////////////////////////////////
static Node* CopySubTreeNoNext(const Node* node) {
    if (node == NULL) return NULL;

    Node* copied  = _calloc_node();
    copied->type  = node->type;
    copied->atom  = AtomClone(&node->atom);
    copied->left  = CopySubTree(node->left);
    copied->right = CopySubTree(node->right);
    copied->next  = NULL;

    if (copied->left  != NULL) copied->left->parent  = copied;
    if (copied->right != NULL) copied->right->parent = copied;

    return copied;
}


Node* Simplify(const Node* node) {
    if (node == NULL) return NULL;

    switch (node->type) {
        case TYPE_OP:     return SimplifyOp(node);
        case TYPE_FUNC:   return SimplifyFunc(node);
        case TYPE_BLOCK:  return SimplifyBlock(node);
        case TYPE_ASSIGN: return SimplifyAssign(node);
        case TYPE_DECL:   return SimplifyDecl(node);
        case TYPE_IF:     return SimplifyIf(node);
        case TYPE_WHILE:  return SimplifyWhile(node);
        case TYPE_PRINT:  return SimplifyPrint(node);
        case TYPE_RETURN: return SimplifyReturn(node);
        case TYPE_CALL:   return SimplifyCall(node);

        case TYPE_INPUT:
        case TYPE_VAR:
        case TYPE_VAL:
        default:
            return CopySubTreeNoNext(node);
    }
}

/////////////////////////////////////////////////////////// SIMPLIFY TYPES ///////////////////////////////////////////////////////////
static Node* SimplifyOp(const Node* node) {
    Node* left  = Simplify(node->left);
    Node* right = Simplify(node->right);

    Node* folded = TryFoldConst(node->atom.value.op_code, left, right);
    if (folded != NULL) {
        _DestroySubTree(left);
        _DestroySubTree(right);
        return folded;
    }

    switch (node->atom.value.op_code) {
        case OP_ADD: return SimplifyAdd(left, right);
        case OP_SUB: return SimplifySub(left, right);
        case OP_MUL: return SimplifyMul(left, right);
        case OP_DIV: return SimplifyDiv(left, right);
        default:     return MakeOpNode(node->atom.value.op_code, left, right);
    }
}

static Node* SimplifyFunc(const Node* node) {
    Node* params = CopySubTree(node->left);
    Node* body   = Simplify(node->right);
    Node* func   = MakeFuncNode(node->atom.value.var_name, params, body);

    if (node->next != NULL)
        func->next = Simplify(node->next);

    return func;
}

static Node* SimplifyBlock(const Node* node) {
    Node* head = NULL;
    Node** tail = &head;

    for (const Node* stmt = node->left; stmt != NULL; ) {
        const Node* next_s = stmt->next;
        Node* simp = Simplify(stmt);
        *tail = simp;
        while (*tail != NULL) tail = &(*tail)->next;
        stmt = next_s;
    }

    return MakeBlockNode(head);
}

static Node* SimplifyAssign(const Node* node) {
    Node* lhs = CopySubTree(node->left);
    Node* rhs = Simplify(node->right);
    return MakeAssignNode(lhs, rhs);
}

static Node* SimplifyDecl(const Node* node) {
    Node* init = Simplify(node->left);
    return MakeDeclNode(node->atom.value.var_name, init);
}

static Node* SimplifyIf(const Node* node) {
    Node* cond = Simplify(node->left);

    const Node* else_orig = (node->right != NULL) ? node->right->next : NULL;

    Node* then_b = Simplify(node->right);
    Node* if_node = MakeIfNode(cond, then_b);

    if (else_orig != NULL) {
        Node* else_b = Simplify(else_orig);
        if_node->right->next = else_b;
        else_b->parent = if_node;
    }

    return if_node;
}

static Node* SimplifyWhile(const Node* node) {
    Node* cond = Simplify(node->left);
    Node* body = Simplify(node->right);
    return MakeWhileNode(cond, body);
}

static Node* SimplifyPrint(const Node* node) {
    return MakePrintNode(Simplify(node->left));
}

static Node* SimplifyReturn(const Node* node) {
    return MakeReturnNode(Simplify(node->left));
}

static Node* SimplifyCall(const Node* node) {
    Node* args = NULL;
    Node** arg_tail = &args;

    for (const Node* arg = node->left; arg != NULL; ) {
        const Node* next_arg = arg->next;
        Node* simp = Simplify(arg);
        *arg_tail = simp;
        while (*arg_tail != NULL) arg_tail = &(*arg_tail)->next;
        arg = next_arg;
    }

    return MakeCallNode(node->atom.value.var_name, args);
}

/////////////////////////////////////////////////////////// ALGEBRA ///////////////////////////////////////////////////////////
static Node* SimplifyAdd(Node* left, Node* right) {
    if (left == NULL || right == NULL) return MakeOpNode(OP_ADD, left, right);

    if (IsZero(left)) {
        _DestroySubTree(left);
        return right;
    }

    if (IsZero(right)) {
        _DestroySubTree(right);
        return left;
    }

    // A + (-C * X) -> A - (C * X)
    if (right->type == TYPE_OP && right->atom.value.op_code == OP_MUL && 
        right->left != NULL && IsNegativeVal(right->left)) {
        
        right->left->atom.value.num = -right->left->atom.value.num;
        if (right->left->atom.value.num == 1) {
            Node* X = right->right;
            right->right = NULL;
            _DestroySubTree(right->left);
            free(right);
            return MakeOpNode(OP_SUB, left, X);
        }
        return MakeOpNode(OP_SUB, left, right);
    }
    return MakeOpNode(OP_ADD, left, right);
}

static Node* SimplifySub(Node* left, Node* right) {
    if (left == NULL || right == NULL) return MakeOpNode(OP_SUB, left, right);

    if (IsZero(right)) {
        _DestroySubTree(right);
        return left;
    }

    if (IsZero(left)) { 
        _DestroySubTree(left); 
        return MakeOpNode(OP_MUL, MakeValNode(-1), right); 
    }

    // A - (-C * X) -> A + (C * X)
    if (right->type == TYPE_OP && right->atom.value.op_code == OP_MUL && 
        right->left != NULL && IsNegativeVal(right->left)) {
        
        right->left->atom.value.num = -right->left->atom.value.num;
        if (right->left->atom.value.num == 1) {
            Node* X = right->right;
            right->right = NULL;
            _DestroySubTree(right->left);
            free(right);
            return MakeOpNode(OP_ADD, left, X);
        }
        return MakeOpNode(OP_ADD, left, right);
    }
    return MakeOpNode(OP_SUB, left, right);
}

static Node* SimplifyMul(Node* left, Node* right) {
    if (left == NULL || right == NULL) return MakeOpNode(OP_MUL, left, right);

    if (IsZero(left) || IsZero(right)) {
        _DestroySubTree(left);
        _DestroySubTree(right);
        return MakeValNode(0);
    }

    if (IsOne(left)) {
        _DestroySubTree(left);
        return right;
    }

    if (IsOne(right)) {
        _DestroySubTree(right);
        return left;
    }

    // Нормализация: X * C -> C * X
    if (left->type != TYPE_VAL && right->type == TYPE_VAL) {
        Node* tmp = left;
        left = right;
        right = tmp;
    }

    // Сбор констант: (C1) * (C2 * X) -> (C1*C2) * X
    if (left->type == TYPE_VAL && right->type == TYPE_OP && right->atom.value.op_code == OP_MUL) {
        if (right->left != NULL && right->left->type == TYPE_VAL) {
            left->atom.value.num *= right->left->atom.value.num;
            Node* new_right = right->right;
            right->right = NULL;
            _DestroySubTree(right->left);
            free(right);
            return MakeOpNode(OP_MUL, left, new_right);
        }
    }
    return MakeOpNode(OP_MUL, left, right);
}

static Node* SimplifyDiv(Node* left, Node* right) {
    if (left == NULL || right == NULL) return MakeOpNode(OP_DIV, left, right);

    if (IsOne(right)) {
        _DestroySubTree(right);
        return left;
    }

    return MakeOpNode(OP_DIV, left, right);
}

/////////////////////////////////////////////////////////// CONST FOLD ///////////////////////////////////////////////////////////
Node* TryFoldConst(int op, const Node* left, const Node* right) {
    int cnt_op = GetCntOpOperands(op);

    if (cnt_op == 2) {
        if (left == NULL || left->type != TYPE_VAL) return NULL;
        if (right == NULL || right->type != TYPE_VAL) return NULL;

        node_elem_t val = 0;
        enum eval_status st = EvalBinary(op, left->atom.value.num, right->atom.value.num, &val);
        if (st != EVAL_OK) return NULL;

        return MakeValNode(val);
    }

    if (cnt_op == 1) {
        if (left == NULL || left->type != TYPE_VAL) return NULL;

        node_elem_t val = 0;
        enum eval_status st = EvalUnary(op, left->atom.value.num, &val);
        if (st != EVAL_OK) return NULL;

        return MakeValNode(val);
    }

    return NULL;
}

/////////////////////////////////////////////////////////// EVAL ///////////////////////////////////////////////////////////
int IsNegativeVal(const Node* node) {
    return node != NULL && node->type == TYPE_VAL && node->atom.value.num < 0;
}

int IsMulWithNegativeVal(const Node* node) {
    return node != NULL && node->type == TYPE_OP && node->atom.value.op_code == OP_MUL && 
           (IsNegativeVal(node->left) || IsNegativeVal(node->right));
}

enum eval_status EvalBinary(int op, node_elem_t left, node_elem_t right, node_elem_t* out) {
    switch (op) {
        case OP_ADD: *out = left + right; return EVAL_OK;
        case OP_SUB: *out = left - right; return EVAL_OK;
        case OP_MUL: *out = left * right; return EVAL_OK;

        case OP_DIV:
            if (right == 0) return EVAL_DIV_ZERO;
            *out = left / right;
            return EVAL_OK;

        case OP_LT: *out = (left <  right) ? 1 : 0; return EVAL_OK;
        case OP_GT: *out = (left >  right) ? 1 : 0; return EVAL_OK;
        case OP_LE: *out = (left <= right) ? 1 : 0; return EVAL_OK;
        case OP_GE: *out = (left >= right) ? 1 : 0; return EVAL_OK;
        case OP_EQ: *out = (left == right) ? 1 : 0; return EVAL_OK;
        case OP_NE: *out = (left != right) ? 1 : 0; return EVAL_OK;

        case OP_AND: *out = (left != 0 && right != 0) ? 1 : 0; return EVAL_OK;
        case OP_OR:  *out = (left != 0 || right != 0) ? 1 : 0; return EVAL_OK;

        default:
            LOGG("EvalBinary: unknown operator %d\n", (int)op);
            return EVAL_BAD_TREE;
    }
}

enum eval_status EvalUnary(int op, node_elem_t operand, node_elem_t* out) {
    switch (op) {
        case OP_SQRT:
            if (operand < 0) return EVAL_MATH_ERROR;
            *out = (node_elem_t)sqrt((double)operand);
            return EVAL_OK;
        default:
            LOGG("EvalUnary: unknown operator %d\n", (int)op);
            return EVAL_BAD_TREE;
    }
}