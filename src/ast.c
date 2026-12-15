#include <stdio.h>
#include <stdlib.h>

#include "ast.h"

static expr_t *expr_alloc(expr_kind_t kind, size_t line) {
    struct expr *expr = calloc(1, sizeof(*expr));
    if (!expr) {
        perror("calloc failed");
        exit(EXIT_FAILURE);
    }

    expr->kind = kind;
    expr->line = line;
    return expr;
}

static stmt_t *stmt_alloc(stmt_kind_t kind, size_t line) {
    struct stmt *stmt = calloc(1, sizeof(*stmt));
    if (!stmt) {
        perror("calloc failed");
        exit(EXIT_FAILURE);
    }

    stmt->kind = kind;
    stmt->line = line;
    return stmt;
}

expr_t *expr_new_identifier(size_t line, const char *ptr, size_t len) {
    struct expr *expr = expr_alloc(EXPR_IDENTIFIER, line);
    expr->as.text.ptr = ptr;
    expr->as.text.len = len;
    return expr;
}

expr_t *expr_new_binary(size_t line, token_type_t op, expr_t *left, 
                        expr_t *right) {
    struct expr *expr = expr_alloc(EXPR_BINARY, line);
    expr->as.binary.op = op;
    expr->as.binary.left = left;
    expr->as.binary.right = right;
    return expr;
}

expr_t *expr_new_int(size_t line, long long val) {
    expr_t *expr = expr_alloc(EXPR_INT, line);
    expr->as.int_val = val;
    return expr;
}

expr_t *expr_new_float(size_t line, double val) {
    expr_t *expr = expr_alloc(EXPR_FLOAT, line);
    expr->as.float_val = val;
    return expr;
}

expr_t *expr_new_bool(size_t line, char val) {
    expr_t *expr = expr_alloc(EXPR_BOOL, line);
    expr->as.int_val = val ? 1 : 0;
    return expr;
}

expr_t *expr_new_text(expr_kind_t kind, size_t line, const char *ptr, size_t len) {
    expr_t *expr = expr_alloc(kind, line);
    expr->as.text.ptr = ptr;
    expr->as.text.len = len;
    return expr;
}

expr_t *expr_new_call(size_t line, const char *name, size_t name_len,
                      expr_t **args, size_t arg_count) {
    expr_t *expr = expr_alloc(EXPR_CALL, line);
    expr->as.call.name = name;
    expr->as.call.name_len = name_len;
    expr->as.call.args = args;
    expr->as.call.arg_count = arg_count;
    return expr;
}

void expr_free(expr_t *expr) {
    if (!expr) return;
    switch (expr->kind) {
        case EXPR_BINARY:
            expr_free(expr->as.binary.left);
            expr_free(expr->as.binary.right);
            break;
        case EXPR_CALL:
            for (size_t i = 0; i < expr->as.call.arg_count; i++)
                expr_free(expr->as.call.args[i]);
            free(expr->as.call.args);
            break;
        default: 
            break;
    }
    free(expr);
}

stmt_t *stmt_new_let(size_t line, char is_mut, const char *name, 
                     size_t name_len, type_kind_t type, expr_t *value) {
    struct stmt *stmt = stmt_alloc(STMT_LET, line);
    stmt->as.let.is_mut = is_mut;
    stmt->as.let.name = name;
    stmt->as.let.name_len = name_len;
    stmt->as.let.type = type;
    stmt->as.let.value = value;
    return stmt;
}

stmt_t *stmt_new_expr(size_t line, expr_t *expr) {
    stmt_t *stmt = stmt_alloc(STMT_EXPR, line);
    stmt->as.expr.expr = expr;
    return stmt;
}

stmt_t *stmt_new_assign(size_t line, const char *name, size_t name_len,
                        token_type_t op, expr_t *value) {
    stmt_t *stmt = stmt_alloc(STMT_ASSIGN, line);
    stmt->as.assign.name = name;
    stmt->as.assign.name_len = name_len;
    stmt->as.assign.op = op;
    stmt->as.assign.value = value;
    return stmt;
}

stmt_t *stmt_new_block(size_t line) {
    return stmt_alloc(STMT_BLOCK, line);
}

stmt_t *stmt_new_if_else(size_t line, expr_t *cond, stmt_t *then_b, stmt_t *else_b) {
    stmt_t *stmt = stmt_alloc(STMT_IF_ELSE, line);
    stmt->as.if_else.condition = cond;
    stmt->as.if_else.then_branch = then_b;
    stmt->as.if_else.else_branch = else_b;
    return stmt;
}

stmt_t *stmt_new_for_in(size_t line, const char *var, size_t var_len,
                        expr_t *iterable, stmt_t *body) {
    stmt_t *stmt = stmt_alloc(STMT_FOR_IN, line);
    stmt->as.for_in.var = var;
    stmt->as.for_in.var_len = var_len;
    stmt->as.for_in.iterable = iterable;
    stmt->as.for_in.body = body;
    return stmt;
}

stmt_t *stmt_new_match(size_t line, expr_t *subject) {
    stmt_t *stmt = stmt_alloc(STMT_MATCH, line);
    stmt->as.match.subject = subject;
    return stmt;
}

void stmt_match_push_arm(stmt_t *stmt, match_arm_t arm) {
    if (!stmt || stmt->kind != STMT_MATCH) return;
    if (stmt->as.match.arm_count == stmt->as.match.arm_cap) {
        size_t next_cap = stmt->as.match.arm_cap == 0 ? 4 : stmt->as.match.arm_cap * 2;
        match_arm_t *next = realloc(stmt->as.match.arms, next_cap * sizeof(*next));
        if (!next) {
            perror("realloc failed");
            exit(EXIT_FAILURE);
        }
        stmt->as.match.arms = next;
        stmt->as.match.arm_cap = next_cap;
    }
    stmt->as.match.arms[stmt->as.match.arm_count++] = arm;
}

stmt_t *stmt_new_simple(stmt_kind_t kind, size_t line) {
    return stmt_alloc(kind, line);
}

void stmt_block_push(stmt_t *stmt, stmt_t *child) {
    if (!stmt || stmt->kind != STMT_BLOCK || !child) return;

    if (stmt->as.block.count == stmt->as.block.cap) {
        size_t next_cap = stmt->as.block.cap == 0 ? 8 : stmt->as.block.cap * 2;
        struct stmt **next = realloc(stmt->as.block.items, 
                                     next_cap * sizeof(*next));
        if (!next) {
            perror("realloc failed");
            exit(EXIT_FAILURE);
        }
        stmt->as.block.items = next;
        stmt->as.block.cap = next_cap;
    }

    stmt->as.block.items[stmt->as.block.count] = child;
    stmt->as.block.count += 1;
}

void stmt_free(stmt_t *stmt) {
    if (!stmt) return;
    switch (stmt->kind) {
        case STMT_LET:
            expr_free(stmt->as.let.value);
            break;
        case STMT_EXPR:
            expr_free(stmt->as.expr.expr);
            break;
        case STMT_ASSIGN:
            expr_free(stmt->as.assign.value);
            break;
        case STMT_BLOCK:
            for (size_t i = 0; i < stmt->as.block.count; i++)
                stmt_free(stmt->as.block.items[i]);
            free(stmt->as.block.items);
            break;
        case STMT_IF_ELSE:
            expr_free(stmt->as.if_else.condition);
            stmt_free(stmt->as.if_else.then_branch);
            stmt_free(stmt->as.if_else.else_branch);
            break;
        case STMT_FOR_IN:
            expr_free(stmt->as.for_in.iterable);
            stmt_free(stmt->as.for_in.body);
            break;
        case STMT_MATCH:
            expr_free(stmt->as.match.subject);
            for (size_t i = 0; i < stmt->as.match.arm_count; i++)
                stmt_free(stmt->as.match.arms[i].body);
            free(stmt->as.match.arms);
            break;
        default:
            break;
    }
    free(stmt);
}

void program_free(program_t *prog) {
    if (!prog) return;
    for (size_t i = 0; i < prog->count; i++)
        stmt_free(prog->stmts[i]);
    free(prog->stmts);
    free(prog);
}
