#include <stdio.h>
#include "print.h"

void print_source_trace(const char *source_buf, const struct token *tokens,
                        size_t token_count) {
    printf("==================================================\n\n");

    size_t current_line = 1;
    const char *line_start = source_buf;
    size_t token_idx = 0;

    for (size_t i = 0; source_buf[i] != '\0'; i++) {
        if (source_buf[i] == '\n' || source_buf[i + 1] == '\0') {
            size_t line_len = &source_buf[i] - line_start + (source_buf[i] == '\n' ? 0 : 1);
            
            printf("[Line %zu] %.*s\n", current_line, (int)line_len, line_start);

            size_t line_token_count = 0;
            size_t temp_idx = token_idx;
            while (temp_idx < token_count && tokens[temp_idx].line == current_line) {
                if (tokens[temp_idx].type != TOKEN_EOF) {
                    line_token_count++;
                }
                temp_idx++;
            }

            size_t printed = 0;
            while (token_idx < token_count && tokens[token_idx].line == current_line) {
                if (tokens[token_idx].type == TOKEN_EOF) {
                    token_idx++;
                    continue;
                }

                printed++;
                const char *connector = (printed == line_token_count) ? "└──" : "├──";

                printf("         %s %-18s (\"%.*s\")\n",
                    connector,
                    token_to_str(tokens[token_idx].type),
                    (int)tokens[token_idx].len,
                    tokens[token_idx].start
                );
                token_idx++;
            }

            printf("\n");
            current_line++;
            line_start = &source_buf[i + 1];
        }
    }

    printf("==================================================\n");
}

static void print_indent(int depth) {
    for (int i = 0; i < depth; i++) {
        printf("  ");
    }
}

static void print_expr(const expr_t *expr, int depth) {
    if (!expr) {
        print_indent(depth);
        printf("(null)\n");
        return;
    }

    print_indent(depth);
    switch (expr->kind) {
        case EXPR_IDENTIFIER:
            printf("IDENT (%.*s)\n", (int)expr->as.text.len, expr->as.text.ptr);
            break;
        case EXPR_INT:
            printf("INT (%d)\n", expr->as.int_val);
            break;
        case EXPR_FLOAT:
            printf("FLOAT (%g)\n", expr->as.float_val);
            break;
        case EXPR_CHAR:
        case EXPR_STRING:
        case EXPR_REGEX:
            printf("TEXT (%.*s)\n", (int)expr->as.text.len, expr->as.text.ptr);
            break;
        case EXPR_BOOL:
            printf("BOOL (%s)\n", expr->as.int_val ? "true" : "false");
            break;
        case EXPR_BINARY:
            printf("BINARY (%s)\n", token_to_str(expr->as.binary.op));
            print_expr(expr->as.binary.left, depth + 1);
            print_expr(expr->as.binary.right, depth + 1);
            break;
        case EXPR_CALL:
            printf("CALL (%.*s, args=%zu)\n",
                   (int)expr->as.call.name_len, expr->as.call.name,
                   expr->as.call.arg_count);
            for (size_t i = 0; i < expr->as.call.arg_count; i++) {
                print_expr(expr->as.call.args[i], depth + 1);
            }
            break;
    }
}

static void print_stmt(const stmt_t *stmt, int depth) {
    if (!stmt) {
        print_indent(depth);
        printf("(null)\n");
        return;
    }

    print_indent(depth);
    switch (stmt->kind) {
        case STMT_LET:
            printf("LET (line %zu, mut=%d, name=%.*s)\n",
                   stmt->line, (int)stmt->as.let.is_mut,
                   (int)stmt->as.let.name_len, stmt->as.let.name);
            if (stmt->as.let.value) {
                print_expr(stmt->as.let.value, depth + 1);
            }
            break;
        case STMT_EXPR:
            printf("EXPR_STMT (line %zu)\n", stmt->line);
            print_expr(stmt->as.expr.expr, depth + 1);
            break;
        case STMT_ASSIGN:
            printf("ASSIGN (line %zu, op=%s, name=%.*s)\n",
                   stmt->line, token_to_str(stmt->as.assign.op),
                   (int)stmt->as.assign.name_len, stmt->as.assign.name);
            print_expr(stmt->as.assign.value, depth + 1);
            break;
        case STMT_BLOCK:
            printf("BLOCK (line %zu, items=%zu)\n",
                   stmt->line, stmt->as.block.count);
            for (size_t i = 0; i < stmt->as.block.count; i++) {
                print_stmt(stmt->as.block.items[i], depth + 1);
            }
            break;
        case STMT_IF_ELSE:
            printf("IF (line %zu)\n", stmt->line);
            print_expr(stmt->as.if_else.condition, depth + 1);
            print_stmt(stmt->as.if_else.then_branch, depth + 1);
            if (stmt->as.if_else.else_branch) {
                print_stmt(stmt->as.if_else.else_branch, depth + 1);
            }
            break;
        case STMT_FOR_IN:
            printf("FOR (line %zu, var=%.*s)\n",
                   stmt->line, (int)stmt->as.for_in.var_len, stmt->as.for_in.var);
            print_expr(stmt->as.for_in.iterable, depth + 1);
            print_stmt(stmt->as.for_in.body, depth + 1);
            break;
        case STMT_MATCH:
            printf("MATCH (line %zu, arms=%zu)\n",
                   stmt->line, stmt->as.match.arm_count);
            print_expr(stmt->as.match.subject, depth + 1);
            for (size_t i = 0; i < stmt->as.match.arm_count; i++) {
                const match_arm_t *arm = &stmt->as.match.arms[i];
                print_indent(depth + 1);
                if (arm->is_wildcard) {
                    printf("ARM (_)\n");
                } else {
                    printf("ARM (%.*s)\n", (int)arm->pat_len, arm->pat_ptr);
                }
                print_stmt(arm->body, depth + 2);
            }
            break;
        case STMT_BREAK:
            printf("BREAK (line %zu)\n", stmt->line);
            break;
        case STMT_CONTINUE:
            printf("CONTINUE (line %zu)\n", stmt->line);
            break;
    }
}

void print_ast(const program_t *prog) {
    if (!prog) return;
    printf("PROGRAM (stmts=%zu)\n", prog->count);
    for (size_t i = 0; i < prog->count; i++) {
        print_stmt(prog->stmts[i], 1);
    }
}
