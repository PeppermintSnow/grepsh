#ifndef GREPSH_AST_H
#define GREPSH_AST_H

#include <stddef.h>

#include "tokens.h"

typedef enum type_kind {
    TYPE_INT,
    TYPE_FLOAT,
    TYPE_CHAR,
    TYPE_STRING,
    TYPE_REGEX,
    TYPE_BOOL
} type_kind_t;

typedef enum expr_kind {
    EXPR_IDENTIFIER,
    EXPR_INT,
    EXPR_FLOAT,
    EXPR_CHAR,
    EXPR_STRING,
    EXPR_REGEX,
    EXPR_BOOL,
    EXPR_BINARY,
    EXPR_CALL
} expr_kind_t;

typedef struct expr {
    enum expr_kind kind;
    size_t line;
    union {
        int int_val;
        double float_val;
        struct {
            const char *ptr;
            size_t len;
        } text;
        struct {
            enum token_type op;
            struct expr *left;
            struct expr *right;
        } binary;
        struct {
            const char *name;
            size_t name_len;
            struct expr **args;
            size_t arg_count;
        } call;
    } as;
} expr_t;

typedef enum stmt_kind {
    STMT_LET,
    STMT_EXPR,
    STMT_ASSIGN,
    STMT_BLOCK,
    STMT_IF_ELSE,
    STMT_FOR_IN,
    STMT_MATCH,
    STMT_BREAK,
    STMT_CONTINUE
} stmt_kind_t;

typedef struct match_arm {
    char is_wildcard;
    const char *pat_ptr;
    size_t pat_len;
    struct stmt *body;
} match_arm_t;

typedef struct stmt {
    enum stmt_kind kind;
    size_t line;
    union {
        struct {
            char is_mut;
            const char *name;
            size_t name_len;
            enum type_kind type;
            struct expr *value;
        } let;
        struct {
            struct expr *expr;
        } expr;
        struct {
            const char *name;
            size_t name_len;
            enum token_type op;
            struct expr *value;
        } assign;
        struct {
            struct stmt **items;
            size_t count;
            size_t cap;
        } block;
        struct {
            struct expr *condition;
            struct stmt *then_branch;
            struct stmt *else_branch;
        } if_else;
        struct {
            const char *var;
            size_t var_len;
            struct expr *iterable;
            struct stmt *body;
        } for_in;
        struct {
            struct expr *subject;
            struct match_arm *arms;
            size_t arm_count;
            size_t arm_cap;
        } match;
    } as;
} stmt_t;

typedef struct program {
    struct stmt **stmts;
    size_t count;
    size_t cap;
} program_t;

expr_t *expr_new_identifier(size_t line, const char *ptr, size_t len);
expr_t *expr_new_binary(size_t line, token_type_t op, expr_t *left, 
                        expr_t *right);
expr_t *expr_new_int(size_t line, long long val);
expr_t *expr_new_float(size_t line, double val);
expr_t *expr_new_bool(size_t line, char val);
expr_t *expr_new_text(expr_kind_t kind, size_t line, const char *ptr, 
                      size_t len);
expr_t *expr_new_call(size_t line, const char *name, size_t name_len,
                      expr_t **args, size_t arg_count);
void expr_free(expr_t *e);

stmt_t *stmt_new_let(size_t line, char is_mut, const char *name, 
                     size_t name_len, type_kind_t type, expr_t *init);
stmt_t *stmt_new_expr(size_t line, expr_t *expr);
stmt_t *stmt_new_assign(size_t line, const char *name, size_t name_len,
                        token_type_t op, expr_t *value);
stmt_t *stmt_new_block(size_t line);
stmt_t *stmt_new_if_else(size_t line, expr_t *cond, stmt_t *then_b, 
                         stmt_t *else_b);
stmt_t *stmt_new_for_in(size_t line, const char *var, size_t var_len,
                        expr_t *iterable, stmt_t *body);
stmt_t *stmt_new_match(size_t line, expr_t *subject);
stmt_t *stmt_new_block(size_t line);
stmt_t *stmt_new_simple(stmt_kind_t kind, size_t line);
void stmt_match_push_arm(stmt_t *stmt, match_arm_t arm);
void stmt_block_push(stmt_t *block, stmt_t *child);
void stmt_free(stmt_t *s);

void program_free(program_t *prog);

#endif

