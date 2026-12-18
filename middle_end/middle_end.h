#pragma once

#include "base.h"
#include "tree.h"


enum eval_status {
    EVAL_OK = 0,
    EVAL_UNDEFINED_VAR = 0x1,
    EVAL_DIV_ZERO = 0x2,
    EVAL_BAD_TREE = 0x3,
    EVAL_MATH_ERROR = 0x4
};


int IsZero(const Node* node);
int IsOne(const Node* node);


Node* Simplify(const Node* node);
Node* TryFoldConst(int op, const Node* left, const Node* right);
int IsNegativeVal(const Node* node);
int IsMulWithNegativeVal(const Node* node);
enum eval_status EvalBinary(int op, node_elem_t left, node_elem_t right, node_elem_t* out);
enum eval_status EvalUnary(int op, node_elem_t operand, node_elem_t* out);