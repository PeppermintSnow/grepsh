#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static long long parser_parse_int_slice(const char *start, size_t len) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, start, n);
    buf[n] = '\0';
    return strtoll(buf, NULL, 10);
}

static double parser_parse_float_slice(const char *start, size_t len) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, start, n);
    buf[n] = '\0';
    return strtod(buf, NULL);
}

static expr_t *parser_parse_expr(parser_t *p);

static expr_t *parser_parse_primary(parser_t *p) {
    token_t tok = p->current;

    if (parser_match(p, TOKEN_IDENTIFIER))
        return expr_new_identifier(tok.line, tok.start, tok.len);

    if (parser_match(p, TOKEN_INT_LITERAL))
        return expr_new_int(tok.line, parser_parse_int_slice(tok.start, 
                                                             tok.len));

    if (parser_match(p, TOKEN_FLOAT_LITERAL))
        return expr_new_float(tok.line, parser_parse_float_slice(tok.start,
                                                                 tok.len));

    if (parser_match(p, TOKEN_CHAR))
        return expr_new_text(EXPR_CHAR, tok.line, tok.start, tok.len);

    if (parser_match(p, TOKEN_STRING_LITERAL) ||
        parser_match(p, TOKEN_INTERPOLATED_STRING))
        return expr_new_text(EXPR_STRING, tok.line, tok.start, tok.len);

    if (parser_match(p, TOKEN_REGEX_LITERAL))
        return expr_new_text(EXPR_REGEX, tok.line, tok.start, tok.len);

    if (parser_match(p, TOKEN_TRUE))
        return expr_new_bool(tok.line, 1);

    if (parser_match(p, TOKEN_FALSE))
        return expr_new_bool(tok.line, 0);

    if (parser_match(p, TOKEN_LPAREN)) {
        expr_t *inner = parser_parse_expr(p);
        parser_consume(p, TOKEN_RPAREN, "expected ')' after expression");
        return inner;
    }

    parser_error(p, "expected expression");
    return NULL;
}

static expr_t *parser_parse_call(parser_t *p) {
    token_t callee_tok = p->current;
    expr_t *expr = NULL;

    if (parser_check(p, TOKEN_REPLACE)) {
        parser_advance(p);
        if (!parser_check(p, TOKEN_LPAREN)) {
            parser_error(p, "expected '(' after 'replace'");
            return NULL;
        }
        expr = expr_new_identifier(callee_tok.line, callee_tok.start, callee_tok.len);
    } else {
        expr = parser_parse_primary(p);
    }

    if (!expr) return NULL;

    while (parser_match(p, TOKEN_LPAREN)) {
        size_t arg_cap = 0;
        size_t arg_count = 0;
        expr_t **args = NULL;

        if (!parser_check(p, TOKEN_RPAREN)) {
            do {
                expr_t *arg = parser_parse_expr(p);
                if (p->panic_mode) {
                    expr_free(arg);
                    for (size_t i = 0; i < arg_count; i++) expr_free(args[i]);
                    free(args);
                    expr_free(expr);
                    return NULL;
                }
                if (arg_count == arg_cap) {
                    size_t next_cap = arg_cap == 0 ? 4 : arg_cap * 2;
                    expr_t **next = realloc(args, next_cap * sizeof(*next));
                    if (!next) {
                        perror("realloc failed");
                        exit(EXIT_FAILURE);
                    }
                    args = next;
                    arg_cap = next_cap;
                }
                args[arg_count++] = arg;
            } while (parser_match(p, TOKEN_COMMA));
        }

        if (!parser_consume(p, TOKEN_RPAREN, "expected ')' after arguments")) {
            for (size_t i = 0; i < arg_count; i++) expr_free(args[i]);
            free(args);
            expr_free(expr);
            return NULL;
        }

        if (expr->kind == EXPR_IDENTIFIER) {
            expr_t *call = expr_new_call(callee_tok.line,
                                         expr->as.text.ptr,
                                         expr->as.text.len,
                                         args, arg_count);
            free(expr);
            expr = call;
        } else {
            for (size_t i = 0; i < arg_count; i++) expr_free(args[i]);
            free(args);
            expr_free(expr);
            parser_error(p, "callee must be an identifier");
            return NULL;
        }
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

static stmt_t *parser_parse_stmt(parser_t *p);

static stmt_t *parser_parse_block(parser_t *p) {
    size_t line = p->current.line;
    if (!parser_consume(p, TOKEN_LBRACE, "expected '{'")) return NULL;

    struct stmt *block = stmt_new_block(line);
    while (!parser_check(p, TOKEN_RBRACE) && !parser_check(p, TOKEN_EOF)) {
        struct stmt *child = parser_parse_stmt(p);
        if (p->panic_mode) {
            stmt_free(child);
            parser_sync(p);
            continue;
        }
        if (child) stmt_block_push(block, child);
    }

    if (!parser_consume(p, TOKEN_RBRACE, "expected '}' after block")) {
        stmt_free(block);
        return NULL;
    }
    return block;
}

static stmt_t *parser_parse_if(parser_t *p) {
    size_t line = p->current.line;
    parser_advance(p); // 'if'

    struct expr *cond = parser_parse_expr(p);
    struct stmt *then_b = parser_parse_block(p);
    struct stmt *else_b = NULL;

    if (parser_match(p, TOKEN_ELSE)) {
        if (parser_check(p, TOKEN_IF)) {
            else_b = parser_parse_if(p);
        } else {
            else_b = parser_parse_block(p);
        }
    }

    if (p->panic_mode) {
        expr_free(cond);
        stmt_free(then_b);
        stmt_free(else_b);
        return NULL;
    }
    return stmt_new_if_else(line, cond, then_b, else_b);
}

static stmt_t *parser_parse_for(parser_t *p) {
    size_t line = p->current.line;
    parser_advance(p);

    struct token var_tok = p->current;
    if (!parser_consume(p, TOKEN_IDENTIFIER, 
                        "expected loop variable after 'for'"))
        return NULL;
    if (!parser_consume(p, TOKEN_IN, "expected 'in' after loop variable"))
        return NULL;

    struct expr *iterable = parser_parse_expr(p);
    struct stmt *body = parser_parse_block(p);

    if (p->panic_mode) {
        expr_free(iterable);
        stmt_free(body);
        return NULL;
    }
    return stmt_new_for_in(line, var_tok.start, var_tok.len, iterable, body);
}

static char is_assign_op(token_type_t t) {
    return t == TOKEN_ASSIGN || t == TOKEN_ADD_ASSIGN ||
           t == TOKEN_SUB_ASSIGN || t == TOKEN_MUL_ASSIGN ||
           t == TOKEN_DIV_ASSIGN || t == TOKEN_MOD_ASSIGN;
}

static stmt_t *parser_parse_expr_or_assign(parser_t *p) {
    size_t line = p->current.line;
    struct expr *expr = parser_parse_expr(p);
    if (p->panic_mode) {
        expr_free(expr);
        return NULL;
    }

    if (expr && expr->kind == EXPR_IDENTIFIER && is_assign_op(p->current.type)) {
        token_type_t op = p->current.type;
        parser_advance(p);
        struct expr *rhs = parser_parse_expr(p);
        parser_consume(p, TOKEN_SEMICOLON, "expected ';' after assignment");
        const char *name = expr->as.text.ptr;
        size_t name_len = expr->as.text.len;
        free(expr);
        if (p->panic_mode) {
            expr_free(rhs);
            return NULL;
        }
        return stmt_new_assign(line, name, name_len, op, rhs);
    }

    parser_consume(p, TOKEN_SEMICOLON, "expected ';' after expression");
    if (p->panic_mode) {
        expr_free(expr);
        return NULL;
    }
    return stmt_new_expr(line, expr);
}

static stmt_t *parser_parse_match(parser_t *p) {
    size_t line = p->current.line;
    parser_advance(p);

    struct expr *subject = parser_parse_expr(p);
    if (p->panic_mode) {
        expr_free(subject);
        return NULL;
    }

    if (!parser_consume(p, TOKEN_LBRACE, "expected '{' after match subject")) {
        expr_free(subject);
        return NULL;
    }

    struct stmt *match_stmt = stmt_new_match(line, subject);

    while (!parser_check(p, TOKEN_RBRACE) && !parser_check(p, TOKEN_EOF)) {
        match_arm_t arm = {0};
        token_t pat = p->current;

        if (parser_match(p, TOKEN_IDENTIFIER) &&
            pat.len == 1 && pat.start[0] == '_') {
            arm.is_wildcard = 1;
        } else if (parser_match(p, TOKEN_STRING_LITERAL) ||
                   parser_match(p, TOKEN_REGEX_LITERAL) ||
                   parser_match(p, TOKEN_INT_LITERAL) ||
                   parser_match(p, TOKEN_CHAR) ||
                   parser_match(p, TOKEN_TRUE) ||
                   parser_match(p, TOKEN_FALSE)) {
            arm.is_wildcard = 0;
            arm.pat_ptr = pat.start;
            arm.pat_len = pat.len;
        } else {
            parser_error(p, "expected match arm pattern or '_'");
            stmt_free(match_stmt);
            return NULL;
        }

        if (!parser_consume(p, TOKEN_MATCH_ARM, "expected '=>' after match pattern")) {
            stmt_free(match_stmt);
            return NULL;
        }

        arm.body = parser_parse_block(p);
        if (p->panic_mode) {
            stmt_free(arm.body);
            stmt_free(match_stmt);
            return NULL;
        }

        stmt_match_push_arm(match_stmt, arm);
        parser_match(p, TOKEN_COMMA); // optional trailing comma
    }

    if (!parser_consume(p, TOKEN_RBRACE, "expected '}' after match arms")) {
        stmt_free(match_stmt);
        return NULL;
    }

    return match_stmt;
}

static stmt_t *parser_parse_stmt(parser_t *p) {
    if (parser_check(p, TOKEN_LET))     return parser_parse_stmt_let(p);
    if (parser_check(p, TOKEN_LBRACE)) return parser_parse_block(p);
    if (parser_check(p, TOKEN_IF))     return parser_parse_if(p);
    if (parser_check(p, TOKEN_FOR))    return parser_parse_for(p);
    if (parser_check(p, TOKEN_MATCH))   return parser_parse_match(p);

    if (parser_check(p, TOKEN_BREAK)) {
        size_t line = p->current.line;
        parser_advance(p);
        parser_consume(p, TOKEN_SEMICOLON, "expected ';' after 'break'");
        return p->panic_mode ? NULL : stmt_new_simple(STMT_BREAK, line);
    }
    if (parser_match(p, TOKEN_CONTINUE)) {
        size_t line = p->current.line;
        parser_consume(p, TOKEN_SEMICOLON, "expected ';' after 'continue'");
        return p->panic_mode ? NULL : stmt_new_simple(STMT_CONTINUE, line);
    }

    return parser_parse_expr_or_assign(p);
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
