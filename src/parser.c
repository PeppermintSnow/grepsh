#include <stdio.h>
#include <stdlib.h>

#include "parser.h"
#include "ast.h"
#include "tokens.h"

static void parser_error(parser_t *p, const char *msg) {
    if (p->panic_mode) return;
    p->panic_mode = 1;
    p->had_error = 1;
    fprintf(stderr, "[Line %zu] Parse error near '%.*s': %s\n",
            p->current.line, (int)p->current.len, p->current.start, msg);
}

static void parser_advance(parser_t *p) {
    p->current = token_next(p->lexer);
}

static char parser_check(const parser_t *p, token_type_t type) {
    return p->current.type == type;
}

static char parser_match(parser_t *p, token_type_t type) {
    if (!parser_check(p, type)) return 0;
    parser_advance(p);
    return 1;
}

static char parser_consume(parser_t *p, token_type_t type, const char *msg) {
    if (parser_check(p, type)) {
        parser_advance(p);
        return 1;
    }
    parser_error(p, msg);
    return 0;
}

static void parser_sync(parser_t *p) {
    p->panic_mode = 0;
    while (!parser_check(p, TOKEN_EOF)) {
        if (p->current.type == TOKEN_SEMICOLON) {
            parser_advance(p);
            return;
        }
        switch (p->current.type) {
            case TOKEN_LET:
            case TOKEN_IF:
            case TOKEN_FOR:
            case TOKEN_WHILE:
            case TOKEN_MATCH:
            case TOKEN_RETURN:
            case TOKEN_RBRACE:
                return;
            default:
                parser_advance(p);
                break;
        }
    }
}

static type_kind_t parser_parse_type(parser_t *p) {
    struct token token = p->current;
    switch (token.type) {
        case TOKEN_INT:
			parser_advance(p);
			return TYPE_INT;
        case TOKEN_FLOAT:
			parser_advance(p);
			return TYPE_FLOAT;
        case TOKEN_CHAR:
			parser_advance(p);
			return TYPE_CHAR;
        case TOKEN_STRING:
			parser_advance(p);
			return TYPE_STRING;
        case TOKEN_REGEX:
			parser_advance(p);
			return TYPE_REGEX;
        case TOKEN_BOOL:
			parser_advance(p);
			return TYPE_BOOL;
        default:
            parser_error(p, "expected type name");
            return 0;
    }
}

static expr_t *parser_parse_expr(parser_t *p);

static expr_t *parser_parse_primary(parser_t *p) {
    struct token token = p->current;
    if (parser_match(p, TOKEN_IDENTIFIER))
        return expr_new_identifier(token.line, token.start, token.len);

    if (parser_match(p, TOKEN_LPAREN)) {
        struct expr *inner = parser_parse_expr(p);
        parser_consume(p, TOKEN_RPAREN, "expected ')' after expression");
        return inner;
    }
    parser_error(p, "expected expression");
    return NULL;
}

static expr_t *parser_parse_call(parser_t *p) {
    struct expr *expr = parser_parse_primary(p);
    while (parser_match(p, TOKEN_LPAREN)) {
        parser_consume(p, TOKEN_RPAREN, "expected ')' after arguments");
    }
    return expr;
}

static expr_t *parser_parse_multiplicative(parser_t *p) {
    struct expr *left = parser_parse_call(p);
    while (parser_check(p, TOKEN_MUL) || 
           parser_check(p, TOKEN_DIV) ||
           parser_check(p, TOKEN_MOD)) {
        enum token_type op = p->current.type;
        size_t line = p->current.line;
        parser_advance(p);
        struct expr *right = parser_parse_call(p);
        left = expr_new_binary(line, op, left, right);
    }
    return left;
}

static expr_t *parser_parse_additive(parser_t *p) {
    struct expr *left = parser_parse_multiplicative(p);
    while (parser_check(p, TOKEN_ADD) || parser_check(p, TOKEN_SUB)) {
        enum token_type op = p->current.type;
        size_t line = p->current.line;
        parser_advance(p);
        struct expr *right = parser_parse_multiplicative(p);
        left = expr_new_binary(line, op, left, right);
    }
    return left;
}

static expr_t *parser_parse_comparison(parser_t *p) {
    expr_t *left = parser_parse_additive(p);
    while (parser_check(p, TOKEN_EQ) || parser_check(p, TOKEN_NEQ) ||
           parser_check(p, TOKEN_LT) || parser_check(p, TOKEN_LEQ) || 
           parser_check(p, TOKEN_GT) || parser_check(p, TOKEN_GEQ) ||
           parser_check(p, TOKEN_MATCH)) {
        enum token_type op = p->current.type;
        size_t line = p->current.line;
        parser_advance(p);
        struct expr *right = parser_parse_additive(p);
        left = expr_new_binary(line, op, left, right);
    }
    return left;
}

static expr_t *parser_parse_expr(parser_t *p) {
    return parser_parse_comparison(p);
}

static stmt_t *parser_parse_stmt_let(parser_t *p) {
    size_t line = p->current.line;
    parser_advance(p);

    char is_mut = parser_match(p, TOKEN_MUT);
    const char *name = p->current.start;
    size_t name_len = p->current.len;
    if (!parser_consume(p, TOKEN_IDENTIFIER, 
        "expected variable name after 'let'"))
        return NULL;

    enum type_kind type = TYPE_INT;
    if (parser_match(p, TOKEN_COLON))
        type = parser_parse_type(p);

    struct expr *value = NULL;
    if (parser_match(p, TOKEN_ASSIGN))
        value = parser_parse_expr(p);

    parser_consume(p, TOKEN_SEMICOLON, 
                   "expected ';' after variable declaration");

    return stmt_new_let(line, is_mut, name, name_len, type, value);
}

static stmt_t *parser_parse_stmt(parser_t *p) {
    if (parser_check(p, TOKEN_LET))
        return parser_parse_stmt_let(p);

    parser_error(p, "unexpected token in statement");
    return NULL;
}

void parser_init(parser_t *p, lexer_t *l) {
    p->lexer = l;
    p->had_error = 0;
    p->panic_mode = 0;
    parser_advance(p);
}

program_t *parser_parse_program(parser_t *p) {
    struct program *prog = calloc(1, sizeof(*prog));
    if (!prog) {
        perror("calloc failed");
        exit(EXIT_FAILURE);
    }

    while (!parser_check(p, TOKEN_EOF)) {
        struct stmt *stmt = parser_parse_stmt(p);
        if (p->panic_mode) {
            stmt_free(stmt);
            parser_sync(p);
            continue;
        }
        if (stmt) {
            if (prog->count == prog->cap) {
                size_t next_cap = prog->cap == 0 ? 8 : prog->cap * 2;
                struct stmt **next = realloc(prog->stmts, 
                                             next_cap * sizeof(*next));
                if (!next) {
                    perror("realloc failed");
                    exit(EXIT_FAILURE);
                }
                prog->stmts = next;
                prog->cap = next_cap;
            }

            prog->stmts[prog->count] = stmt;
            prog->count += 1;
        }
    }

    return prog;
}
