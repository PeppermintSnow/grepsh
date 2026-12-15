#include <stdio.h>
#include <stdlib.h>

#include "ast.h"

static expr_t *expr_alloc(expr_kind_t kind, size_t line) {
    struct expr *expr = calloc(1, sizeof(*expr));
    if (!expr) {
        perror("malloc failed");
        exit(EXIT_FAILURE);
    }

    expr->kind = kind;
    expr->line = line;
    return expr;
}

static stmt_t *stmt_alloc(stmt_kind_t kind, size_t line) {
    struct stmt *stmt = calloc(1, sizeof(*stmt));
    if (!stmt) {
        perror("malloc failed");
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

void stmt_block_push(stmt_t *stmt, stmt_t *child) {
    if (!stmt || stmt->kind != STMT_BLOCK || !child) return;

    if (stmt->as.block.count == stmt->as.block.cap) {
        size_t next_cap = stmt->as.block.cap == 0 ? 8 : stmt->as.block.cap * 2;
        struct stmt **next = realloc(stmt->as.block.items, 
                                     next_cap * sizeof(*next));
        if (!next) {
            perror("failed to resize block");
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
