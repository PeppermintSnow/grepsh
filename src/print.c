#include <stdio.h>

#include "print.h"

#define MAX_TREE_PREFIX 256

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

static void print_branch_header(const char *prefix, char is_last) {
    printf("%s%s", prefix, is_last ? "└── " : "├── ");
}

static void next_prefix(char *out, size_t out_size,
                        const char *prefix, char is_last) {
    snprintf(out, out_size, "%s%s", prefix, is_last ? "    " : "│   ");
}

static void print_expr_tree(const expr_t *expr, const char *prefix, char is_last) {
    print_branch_header(prefix, is_last);

    if (!expr) {
        printf("(null)\n");
        return;
    }

    char child_prefix[MAX_TREE_PREFIX];
    next_prefix(child_prefix, sizeof(child_prefix), prefix, is_last);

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
            print_expr_tree(expr->as.binary.left, child_prefix, 0);
            print_expr_tree(expr->as.binary.right, child_prefix, 1);
            break;
        case EXPR_CALL:
            printf("CALL (%.*s, args=%zu)\n",
                   (int)expr->as.call.name_len, expr->as.call.name,
                   expr->as.call.arg_count);
            for (size_t i = 0; i < expr->as.call.arg_count; i++) {
                char arg_last = (i + 1 == expr->as.call.arg_count);
                print_expr_tree(expr->as.call.args[i], child_prefix, arg_last);
            }
            break;
    }
}

static void print_stmt_tree(const stmt_t *stmt, const char *prefix, char is_last) {
    print_branch_header(prefix, is_last);

    if (!stmt) {
        printf("(null)\n");
        return;
    }

    char child_prefix[MAX_TREE_PREFIX];
    next_prefix(child_prefix, sizeof(child_prefix), prefix, is_last);

    switch (stmt->kind) {
        case STMT_LET:
            printf("LET (line %zu, %s, name=%.*s)\n",
                   stmt->line,
                   stmt->as.let.is_mut ? "mut" : "immut",
                   (int)stmt->as.let.name_len,
                   stmt->as.let.name);
            if (stmt->as.let.value) {
                print_expr_tree(stmt->as.let.value, child_prefix, 1);
            }
            break;

        case STMT_EXPR:
            printf("EXPR_STMT (line %zu)\n", stmt->line);
            print_expr_tree(stmt->as.expr.expr, child_prefix, 1);
            break;

        case STMT_ASSIGN:
            printf("ASSIGN (line %zu, op=%s, name=%.*s)\n",
                   stmt->line,
                   token_to_str(stmt->as.assign.op),
                   (int)stmt->as.assign.name_len,
                   stmt->as.assign.name);
            print_expr_tree(stmt->as.assign.value, child_prefix, 1);
            break;

        case STMT_BLOCK:
            printf("BLOCK (line %zu, items=%zu)\n",
                   stmt->line, stmt->as.block.count);
            for (size_t i = 0; i < stmt->as.block.count; i++) {
                char item_last = (i + 1 == stmt->as.block.count);
                print_stmt_tree(stmt->as.block.items[i], child_prefix, item_last);
            }
            break;

        case STMT_IF_ELSE:
            printf("IF (line %zu)\n", stmt->line);
            print_expr_tree(stmt->as.if_else.condition, child_prefix,
                            stmt->as.if_else.then_branch == NULL &&
                            stmt->as.if_else.else_branch == NULL);
            if (stmt->as.if_else.then_branch) {
                print_stmt_tree(stmt->as.if_else.then_branch, child_prefix,
                                stmt->as.if_else.else_branch == NULL);
            }
            if (stmt->as.if_else.else_branch) {
                print_stmt_tree(stmt->as.if_else.else_branch, child_prefix, 1);
            }
            break;

        case STMT_FOR_IN:
            printf("FOR (line %zu, var=%.*s)\n",
                   stmt->line,
                   (int)stmt->as.for_in.var_len,
                   stmt->as.for_in.var);
            print_expr_tree(stmt->as.for_in.iterable, child_prefix, 0);
            print_stmt_tree(stmt->as.for_in.body, child_prefix, 1);
            break;

        case STMT_MATCH:
            printf("MATCH (line %zu, arms=%zu)\n",
                   stmt->line, stmt->as.match.arm_count);
            print_expr_tree(stmt->as.match.subject, child_prefix,
                            stmt->as.match.arm_count == 0);
            for (size_t i = 0; i < stmt->as.match.arm_count; i++) {
                const match_arm_t *arm = &stmt->as.match.arms[i];
                char arm_last = (i + 1 == stmt->as.match.arm_count);
                char arm_child_prefix[MAX_TREE_PREFIX];

                print_branch_header(child_prefix, arm_last);
                if (arm->is_wildcard) {
                    printf("ARM (_)\n");
                } else {
                    printf("ARM (%.*s)\n", (int)arm->pat_len, arm->pat_ptr);
                }

                next_prefix(arm_child_prefix, sizeof(arm_child_prefix),
                            child_prefix, arm_last);
                print_stmt_tree(arm->body, arm_child_prefix, 1);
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
        char stmt_last = (i + 1 == prog->count);
        print_stmt_tree(prog->stmts[i], "", stmt_last);
    }
}
