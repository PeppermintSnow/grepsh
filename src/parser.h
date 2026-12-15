#ifndef GREPSH_PARSER_H
#define GREPSH_PARSER_H

#include "ast.h"
#include "lexer.h"
#include "tokens.h"

typedef struct parser {
    struct lexer *lexer;
    struct token current;
    char had_error;
    char panic_mode;
} parser_t;

void parser_init(parser_t *p, lexer_t *l);
program_t *parser_parse_program(parser_t *p);

#endif
