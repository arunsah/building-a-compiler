// SPDX-FileCopyrightText: 2026 Arun Sah
// SPDX-License-Identifier: MIT
// Author: https://arunsah.com/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

typedef struct
{
    const char *path;
    unsigned char *bytes;
    size_t length;
} Source;

typedef enum {
    TOKEN_EOF,

    TOKEN_IDENTIFIER,
    TOKEN_INTEGER,

    TOKEN_FN,
    TOKEN_RETURN,
    TOKEN_CONST,
    TOKEN_LET,
    TOKEN_VAR,
    TOKEN_AS,
    TOKEN_IF,
    TOKEN_ELSE,
    TOKEN_WHILE,
    TOKEN_BREAK,
    TOKEN_CONTINUE,
    TOKEN_TRUE,
    TOKEN_FALSE,
    TOKEN_AND,
    TOKEN_OR,
    TOKEN_NOT,

    TOKEN_LEFT_PAREN,
    TOKEN_RIGHT_PAREN,
    TOKEN_LEFT_BRACE,
    TOKEN_RIGHT_BRACE,
    TOKEN_ARROW,
    TOKEN_MINUS,
    TOKEN_ASSIGN,
    TOKEN_EQUAL,
    TOKEN_GREATER,
    TOKEN_GREATER_EQUAL,
    TOKEN_SHIFT_RIGHT,
    TOKEN_SHIFT_RIGHT_ASSIGN,
    TOKEN_PLUS,
    TOKEN_PLUS_ASSIGN,
    TOKEN_SLASH,
    TOKEN_SLASH_ASSIGN,
    TOKEN_COLON,
    TOKEN_SEMICOLON,
    TOKEN_MINUS_ASSIGN,
    TOKEN_STAR,
    TOKEN_STAR_ASSIGN,
    TOKEN_PERCENT,
    TOKEN_PERCENT_ASSIGN,
    TOKEN_BIT_AND,
    TOKEN_BIT_AND_ASSIGN,
    TOKEN_BIT_OR,
    TOKEN_BIT_OR_ASSIGN,
    TOKEN_BIT_XOR,
    TOKEN_BIT_XOR_ASSIGN,
    TOKEN_BIT_NOT,
    TOKEN_SHIFT_LEFT,
    TOKEN_SHIFT_LEFT_ASSIGN,
    TOKEN_LESS,
    TOKEN_LESS_EQUAL,
    TOKEN_NOT_EQUAL
} TokenKind;

typedef struct {
    TokenKind kind;
    size_t start;
    size_t length;
    size_t line;
    size_t column;
} Token;

typedef struct {
    const Source *source;
    size_t position;
    size_t line;
    size_t column;
} Lexer;

static void advance(Lexer *lexer) {
    const Source *source = lexer->source;

    if (lexer->position >= source->length) {
        return;
    }

    unsigned char byte = source->bytes[lexer->position];
    lexer->position++;

    if (byte == '\r' && lexer->position < source->length &&
        source->bytes[lexer->position] == '\n') {
        lexer->position++;
    }

    if (byte == '\r' || byte == '\n') {
        lexer->line++;
        lexer->column = 1;
    } else {
        lexer->column++;
    }
}

static bool is_ascii_letter(unsigned char byte) {
    return (byte >= 'a' && byte <= 'z') ||
           (byte >= 'A' && byte <= 'Z');
}

static bool is_ascii_digit(unsigned char byte) {
    return byte >= '0' && byte <= '9';
}

static bool is_word_start(unsigned char byte) {
    return is_ascii_letter(byte) || byte == '_';
}

static bool is_word_continue(unsigned char byte) {
    return is_word_start(byte) || is_ascii_digit(byte);
}

static bool spelling_equals(const Source *source, const Token *token,
                            const char *expected) {
    if (token->length != strlen(expected)) {
        return false;
    }

    const unsigned char *spelling = &source->bytes[token->start];
    return memcmp(spelling, expected, token->length) == 0;
}

typedef struct {
    const char *spelling;
    TokenKind kind;
} FixedSpelling;

static const FixedSpelling keywords[] = {
    {"fn",       TOKEN_FN},
    {"return",   TOKEN_RETURN},
    {"const",    TOKEN_CONST},
    {"let",      TOKEN_LET},
    {"var",      TOKEN_VAR},
    {"as",       TOKEN_AS},
    {"if",       TOKEN_IF},
    {"else",     TOKEN_ELSE},
    {"while",    TOKEN_WHILE},
    {"break",    TOKEN_BREAK},
    {"continue", TOKEN_CONTINUE},
    {"true",     TOKEN_TRUE},
    {"false",    TOKEN_FALSE},
    {"and",      TOKEN_AND},
    {"or",       TOKEN_OR},
    {"not",      TOKEN_NOT},
};

static TokenKind word_kind(const Source *source, const Token *token) {
    size_t count = sizeof keywords / sizeof keywords[0];

    for (size_t i = 0; i < count; i++) {
        if (spelling_equals(source, token, keywords[i].spelling)) {
            return keywords[i].kind;
        }
    }

    return TOKEN_IDENTIFIER;
}

static Token scan_word(Lexer *lexer) {
    Token token = {
        .start = lexer->position,
        .line = lexer->line,
        .column = lexer->column,
    };

    const Source *source = lexer->source;
    advance(lexer);

    while (lexer->position < source->length &&
           is_word_continue(source->bytes[lexer->position])) {
        advance(lexer);
    }

    token.length = lexer->position - token.start;
    token.kind = word_kind(source, &token);
    return token;
}

static int read_integer_base(Lexer *lexer) {
    const Source *source = lexer->source;
    size_t start = lexer->position;

    if (source->bytes[start] != '0' || source->length - start < 2) {
        return 10;
    }

    int base;
    switch (source->bytes[start + 1]) {
    case 'b': base = 2;  break;
    case 'o': base = 8;  break;
    case 'x': base = 16; break;
    default: return 10;
    }

    advance(lexer);
    advance(lexer);
    return base;
}

static bool is_digit_in_base(unsigned char byte, int base) {
    if (is_ascii_digit(byte)) {
        return byte - '0' < base;
    }

    return base == 16 && ((byte >= 'a' && byte <= 'f') ||
                          (byte >= 'A' && byte <= 'F'));
}

static bool read_integer_suffix(Lexer *lexer) {
    static const char *const suffixes[] = {
        "i8", "i16", "i32", "i64",
        "u8", "u16", "u32", "u64", "usize",
    };

    const Source *source = lexer->source;
    Token suffix = {
        .start = lexer->position,
        .line = lexer->line,
        .column = lexer->column,
    };

    while (lexer->position < source->length &&
           is_word_continue(source->bytes[lexer->position])) {
        advance(lexer);
    }
    suffix.length = lexer->position - suffix.start;

    size_t count = sizeof suffixes / sizeof suffixes[0];
    for (size_t i = 0; i < count; i++) {
        if (spelling_equals(source, &suffix, suffixes[i])) {
            return true;
        }
    }

    fprintf(stderr, "%s:%zu:%zu: unknown integer suffix '",
            source->path, suffix.line, suffix.column);
    fwrite(&source->bytes[suffix.start], 1, suffix.length, stderr);
    fputs("'\n", stderr);
    return false;
}

static bool scan_integer(Lexer *lexer, Token *token) {
    const Source *source = lexer->source;
    *token = (Token){
        .kind = TOKEN_INTEGER,
        .start = lexer->position,
        .line = lexer->line,
        .column = lexer->column,
    };

    int base = read_integer_base(lexer);
    size_t digits_start = lexer->position;

    while (lexer->position < source->length &&
           is_digit_in_base(source->bytes[lexer->position], base)) {
        advance(lexer);

        if (lexer->position < source->length &&
            source->bytes[lexer->position] == '_') {
            size_t next = lexer->position + 1;
            if (next == source->length || !is_digit_in_base(source->bytes[next], base)) {
                fprintf(stderr, "%s:%zu:%zu: expected a base-%d digit after '_'\n",
                        source->path, lexer->line, lexer->column, base);
                return false;
            }
            advance(lexer);
        }
    }

    if (lexer->position == digits_start) {
        fprintf(stderr, "%s:%zu:%zu: expected a base-%d digit\n",
                source->path, lexer->line, lexer->column, base);
        return false;
    }

    if (lexer->position < source->length) {
        unsigned char next = source->bytes[lexer->position];
        if (is_ascii_digit(next)) {
            fprintf(stderr, "%s:%zu:%zu: unexpected '%c' after base-%d digits\n",
                    source->path, lexer->line, lexer->column, next, base);
            return false;
        }
        if (is_ascii_letter(next) && !read_integer_suffix(lexer)) {
            return false;
        }
    }

    token->length = lexer->position - token->start;
    return true;
}

static bool is_operator_byte(unsigned char byte) {
    return byte != 0 && strchr("+-*/%&|^~!=<>", byte) != NULL;
}

static bool starts_comment(const Source *source, size_t position) {
    if (source->length - position < 2 || source->bytes[position] != '/') {
        return false;
    }

    unsigned char next = source->bytes[position + 1];
    return next == '/' || next == '*';
}

static bool skip_comment(Lexer *lexer) {
    const Source *source = lexer->source;
    size_t opening_line = lexer->line;
    size_t opening_column = lexer->column;
    bool is_block = source->bytes[lexer->position + 1] == '*';

    advance(lexer);
    advance(lexer);

    while (lexer->position < source->length) {
        unsigned char byte = source->bytes[lexer->position];
        if (byte == 0) {
            fprintf(stderr, "%s:%zu:%zu: zero byte in comment\n",
                    source->path, lexer->line, lexer->column);
            return false;
        }

        if (!is_block && (byte == '\n' || byte == '\r')) {
            return true;
        }

        if (is_block && byte == '*') {
            size_t next = lexer->position + 1;
            if (next < source->length && source->bytes[next] == '/') {
                advance(lexer);
                advance(lexer);
                return true;
            }
        }

        advance(lexer);
    }

    if (is_block) {
        fprintf(stderr, "%s:%zu:%zu: unterminated block comment\n",
                source->path, opening_line, opening_column);
        return false;
    }
    return true;
}

static const FixedSpelling symbols[] = {
    {"(", TOKEN_LEFT_PAREN},   {")", TOKEN_RIGHT_PAREN},
    {"{", TOKEN_LEFT_BRACE},   {"}", TOKEN_RIGHT_BRACE},
    {"-", TOKEN_MINUS},        {"->", TOKEN_ARROW},
    {"+", TOKEN_PLUS},         {"+=", TOKEN_PLUS_ASSIGN},
    {"=", TOKEN_ASSIGN},       {"==", TOKEN_EQUAL},
    {">", TOKEN_GREATER},      {">=", TOKEN_GREATER_EQUAL},
    {">>", TOKEN_SHIFT_RIGHT}, {">>=", TOKEN_SHIFT_RIGHT_ASSIGN},
    {"/", TOKEN_SLASH},        {"/=", TOKEN_SLASH_ASSIGN},
    {":",  TOKEN_COLON},       {";",   TOKEN_SEMICOLON},
    {"-=", TOKEN_MINUS_ASSIGN},
    {"*",  TOKEN_STAR},        {"*=",  TOKEN_STAR_ASSIGN},
    {"%",  TOKEN_PERCENT},     {"%=",  TOKEN_PERCENT_ASSIGN},
    {"&",  TOKEN_BIT_AND},     {"&=",  TOKEN_BIT_AND_ASSIGN},
    {"|",  TOKEN_BIT_OR},      {"|=",  TOKEN_BIT_OR_ASSIGN},
    {"^",  TOKEN_BIT_XOR},     {"^=",  TOKEN_BIT_XOR_ASSIGN},
    {"~",  TOKEN_BIT_NOT},
    {"<<", TOKEN_SHIFT_LEFT},  {"<<=", TOKEN_SHIFT_LEFT_ASSIGN},
    {"<",  TOKEN_LESS},        {"<=",  TOKEN_LESS_EQUAL},
    {"!=", TOKEN_NOT_EQUAL},
};

static bool scan_symbol(Lexer *lexer, Token *token) {
    const Source *source = lexer->source;
    size_t start = lexer->position;
    unsigned char first = source->bytes[start];
    bool is_operator = is_operator_byte(first);
    size_t length = 1;

    if (is_operator) {
        size_t end = start;
        while (end < source->length &&
               is_operator_byte(source->bytes[end]) &&
               !starts_comment(source, end)) {
            end++;
        }
        length = end - start;
    }

    *token = (Token){
        .start = start, .length = length,
        .line = lexer->line, .column = lexer->column,
    };

    size_t count = sizeof symbols / sizeof symbols[0];
    for (size_t i = 0; i < count; i++) {
        if (spelling_equals(source, token, symbols[i].spelling)) {
            token->kind = symbols[i].kind;
            for (size_t j = 0; j < length; j++) {
                advance(lexer);
            }
            return true;
        }
    }

    fprintf(stderr, "%s:%zu:%zu: ", source->path, token->line, token->column);
    if (is_operator && length > 0) {
        fputs("unsupported operator '", stderr);
        fwrite(&source->bytes[start], 1, length, stderr);
        fputs("'\n", stderr);
    } else {
        fprintf(stderr, "cannot scan byte 0x%02X yet\n", (unsigned int)first);
    }
    return false;
}

static int read_source(Source *source){
    const char *path = source->path;
    FILE *file = fopen(path, "rb");
    if(file == NULL){
        perror(path);
        return 1;
    }

    if(fseek(file, 0, SEEK_END) != 0){
        perror(path);
        fclose(file);
        return 1;
    }

    long length = ftell(file);
    if(length < 0 || fseek(file, 0, SEEK_SET) != 0){
        perror(path);
        fclose(file);
        return 1;
    }

    size_t byte_count = (size_t)length;
    if(byte_count == 0){
        fclose(file);
        return 0;
    }

    unsigned char *bytes = malloc(byte_count);
    if(bytes == NULL){
        perror("malloc");
        fclose(file);
        return 1;
    }

    size_t bytes_read = fread(bytes, 1, byte_count, file);
    if(bytes_read != byte_count) {
        if(ferror(file)) {
            perror(path);
        } else {
            fprintf(stderr, "%s: file ended before measured length\n", path);
        }
        fclose(file);
        free(bytes);
        return 1;
    }
    fclose(file);

    source->bytes = bytes;
    source->length = byte_count;
    return 0;
}

static bool string_equals(const char *left, const char *right) {
    return strcmp(left, right) == 0;
}

static bool next_token(Lexer *lexer, Token *token) {
    const Source *source = lexer->source;

    while (lexer->position < source->length) {
        unsigned char byte = source->bytes[lexer->position];

        if (byte == ' ' || byte == '\t' || byte == '\r' || byte == '\n') {
            advance(lexer);
            continue;
        }

        if (starts_comment(source, lexer->position)) {
            if (!skip_comment(lexer)) {
                return false;
            }
            continue;
        }

        if (is_word_start(byte)) {
            *token = scan_word(lexer);
            return true;
        }

        if (is_ascii_digit(byte)) {
            return scan_integer(lexer, token);
        }

        return scan_symbol(lexer, token);
    }

    *token = (Token){
        .kind = TOKEN_EOF,
        .start = lexer->position,
        .length = 0,
        .line = lexer->line,
        .column = lexer->column,
    };
    return true;
}

typedef enum {
    EXPR_LEAF,
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_CAST
} ExpressionKind;

typedef struct {
    ExpressionKind kind;
    Token token;
    size_t operand;
    size_t left;
    size_t right;
    Token target_type;
} Expression;

typedef struct {
    Expression *nodes;
    size_t count;
    size_t capacity;
} Expressions;

typedef struct {
    Lexer lexer;
    Token current;
    Expressions *expressions;
} Parser;

static bool advance_token(Parser *parser) {
    return next_token(&parser->lexer, &parser->current);
}

static bool expect_token(Parser *parser, TokenKind kind, const char *message) {
    if (parser->current.kind != kind) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", parser->lexer.source->path,
                parser->current.line, parser->current.column, message);
        return false;
    }
    return advance_token(parser);
}

typedef struct {
    size_t value_index;
} ReturnStatement;

typedef struct {
    ReturnStatement statement;
} Block;

typedef struct {
    Token name;
    Token return_type;
    Block body;
    Expressions expressions;
} Function;

static bool take_token(Parser *parser, TokenKind kind, const char *message,
                       Token *result) {
    Token token = parser->current;
    if (!expect_token(parser, kind, message)) {
        return false;
    }
    *result = token;
    return true;
}

static bool append_expression(Expressions *list, Expression node, size_t *index) {
    if (list->count == list->capacity) {
        if (list->capacity > SIZE_MAX / sizeof node / 2) {
            fputs("expression tree is too large\n", stderr);
            return false;
        }

        size_t capacity = list->capacity == 0 ? 8 : list->capacity * 2;
        Expression *nodes = realloc(list->nodes, capacity * sizeof node);
        if (nodes == NULL) {
            perror("realloc");
            return false;
        }
        list->nodes = nodes;
        list->capacity = capacity;
    }

    *index = list->count;
    list->nodes[*index] = node;
    list->count++;
    return true;
}

enum {
    PREC_NONE,
    PREC_OR,
    PREC_AND,
    PREC_COMPARE,
    PREC_BIT_OR,
    PREC_BIT_XOR,
    PREC_BIT_AND,
    PREC_SHIFT,
    PREC_SUM,
    PREC_PRODUCT,

    PREC_LOWEST = PREC_OR
};

static const struct {
    TokenKind kind;
    int precedence;
} binary_operators[] = {
    {TOKEN_OR,            PREC_OR},
    {TOKEN_AND,           PREC_AND},

    {TOKEN_EQUAL,         PREC_COMPARE},
    {TOKEN_NOT_EQUAL,     PREC_COMPARE},
    {TOKEN_LESS,          PREC_COMPARE},
    {TOKEN_LESS_EQUAL,    PREC_COMPARE},
    {TOKEN_GREATER,       PREC_COMPARE},
    {TOKEN_GREATER_EQUAL, PREC_COMPARE},

    {TOKEN_BIT_OR,        PREC_BIT_OR},
    {TOKEN_BIT_XOR,       PREC_BIT_XOR},
    {TOKEN_BIT_AND,       PREC_BIT_AND},
    {TOKEN_SHIFT_LEFT,    PREC_SHIFT},
    {TOKEN_SHIFT_RIGHT,   PREC_SHIFT},

    {TOKEN_PLUS,          PREC_SUM},
    {TOKEN_MINUS,         PREC_SUM},
    {TOKEN_STAR,          PREC_PRODUCT},
    {TOKEN_SLASH,         PREC_PRODUCT},
    {TOKEN_PERCENT,       PREC_PRODUCT},
};

static int binary_precedence(TokenKind kind) {
    size_t count = sizeof binary_operators / sizeof binary_operators[0];
    for (size_t i = 0; i < count; i++) {
        if (binary_operators[i].kind == kind) {
            return binary_operators[i].precedence;
        }
    }
    return PREC_NONE;
}

static bool parse_expression(Parser *parser, int minimum, size_t *index,
                             const char *expected);

static bool parse_prefix(Parser *parser, size_t *index, const char *expected) {
    Token token = parser->current;
    switch (token.kind) {
    case TOKEN_INTEGER:
    case TOKEN_TRUE:
    case TOKEN_FALSE:
    case TOKEN_IDENTIFIER: {
        Expression leaf = {.kind = EXPR_LEAF, .token = token};
        return advance_token(parser)
            && append_expression(parser->expressions, leaf, index);
    }

    case TOKEN_PLUS:
    case TOKEN_MINUS:
    case TOKEN_BIT_NOT:
    case TOKEN_NOT: {
        if (!advance_token(parser)) {
            return false;
        }

        size_t operand;
        if (!parse_prefix(parser, &operand, "expected an operand after prefix operator")) {
            return false;
        }

        Expression unary = {.kind = EXPR_UNARY, .token = token, .operand = operand};
        return append_expression(parser->expressions, unary, index);
    }

    case TOKEN_LEFT_PAREN:
        return advance_token(parser)
            && parse_expression(parser, PREC_LOWEST, index, "expected an expression after '('")
            && expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after expression");

    default:
        fprintf(stderr, "%s:%zu:%zu: %s\n", parser->lexer.source->path,
                token.line, token.column, expected);
        return false;
    }
}

static bool parse_cast(Parser *parser, size_t *index, const char *expected) {
    size_t operand;
    if (!parse_prefix(parser, &operand, expected)) {
        return false;
    }

    while (parser->current.kind == TOKEN_AS) {
        Token keyword = parser->current;
        if (!advance_token(parser)) {
            return false;
        }

        Token type;
        if (!take_token(parser, TOKEN_IDENTIFIER,
                        "expected a type name after 'as'", &type)) {
            return false;
        }

        Expression cast = {
            .kind = EXPR_CAST,
            .token = keyword,
            .operand = operand,
            .target_type = type,
        };

        if (!append_expression(parser->expressions, cast, &operand)) {
            return false;
        }
    }

    *index = operand;
    return true;
}

static bool parse_expression(Parser *parser, int minimum, size_t *index,
                             const char *expected) {
    size_t left;
    if (!parse_cast(parser, &left, expected)) {
        return false;
    }

    while (true) {
        Token op = parser->current;
        int precedence = binary_precedence(op.kind);
        if (precedence < minimum) {
            break;
        }
        if (!advance_token(parser)) {
            return false;
        }

        size_t right;
        int right_minimum = precedence + 1;
        if (!parse_expression(parser, right_minimum, &right,
                              "expected an expression after binary operator")) {
            return false;
        }

        Token next = parser->current;
        if (precedence == PREC_COMPARE &&
            binary_precedence(next.kind) == PREC_COMPARE) {
            fprintf(stderr, "%s:%zu:%zu: chained comparisons require explicit grouping\n",
                    parser->lexer.source->path, next.line, next.column);
            return false;
        }

        Expression binary = {
            .kind = EXPR_BINARY,
            .token = op,
            .left = left,
            .right = right,
        };
        if (!append_expression(parser->expressions, binary, &left)) {
            return false;
        }
    }

    *index = left;
    return true;
}

static bool parse_block(Parser *parser, Block *block) {
    return expect_token(parser, TOKEN_LEFT_BRACE, "expected '{' before function body")
        && expect_token(parser, TOKEN_RETURN, "expected 'return'")
        && parse_expression(parser, PREC_LOWEST, &block->statement.value_index,
                            "expected an expression after 'return'")
        && expect_token(parser, TOKEN_RIGHT_BRACE, "expected '}' after return value");
}

static bool parse_function(Parser *parser, Function *function) {
    return expect_token(parser, TOKEN_FN, "expected 'fn'")
        && take_token(parser, TOKEN_IDENTIFIER, "expected a function name", &function->name)
        && expect_token(parser, TOKEN_LEFT_PAREN, "expected '(' after function name")
        && expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')'")
        && expect_token(parser, TOKEN_ARROW, "expected '->' before return type")
        && take_token(parser, TOKEN_IDENTIFIER, "expected a return type", &function->return_type)
        && parse_block(parser, &function->body);
}

static void print_indent(int depth) {
    for (int i = 0; i < depth; i++) {
        fputs("  ", stdout);
    }
}

static void print_named_token(const Source *source, int depth, const char *label,
                              Token token) {
    print_indent(depth);
    printf("%s ", label);
    fwrite(&source->bytes[token.start], 1, token.length, stdout);
    putchar('\n');
}

static void print_expression(const Source *source, const Expressions *list,
                             size_t index, int depth) {
    const Expression *node = &list->nodes[index];

    if (node->kind == EXPR_UNARY) {
        print_named_token(source, depth, "unary", node->token);
        print_expression(source, list, node->operand, depth + 1);
        return;
    }

    if (node->kind == EXPR_CAST) {
        print_named_token(source, depth, "cast to", node->target_type);
        print_expression(source, list, node->operand, depth + 1);
        return;
    }

    if (node->kind == EXPR_BINARY) {
        print_named_token(source, depth, "binary", node->token);
        print_expression(source, list, node->left, depth + 1);
        print_expression(source, list, node->right, depth + 1);
        return;
    }

    const char *label = "integer";
    if (node->token.kind == TOKEN_IDENTIFIER) {
        label = "name";
    } else if (node->token.kind == TOKEN_TRUE || node->token.kind == TOKEN_FALSE) {
        label = "boolean";
    }

    print_named_token(source, depth, label, node->token);
}

static void print_function(const Source *source, const Function *function) {
    print_named_token(source, 0, "function", function->name);
    print_named_token(source, 1, "return type", function->return_type);
    print_indent(1);
    puts("block");
    print_indent(2);
    puts("return");
    print_expression(source, &function->expressions,
                     function->body.statement.value_index, 3);
}

static int show_parsed(const Source *source, bool want_ast) {
    Function function = {0};
    Parser parser = {
        .lexer = {.source = source, .line = 1, .column = 1},
        .expressions = &function.expressions,
    };

    bool ok = advance_token(&parser) && parse_function(&parser, &function);
    if (ok && parser.current.kind != TOKEN_EOF) {
        fprintf(stderr, "%s:%zu:%zu: expected end of file after function\n",
                source->path, parser.current.line, parser.current.column);
        ok = false;
    }

    if (ok) {
        if (want_ast) {
            print_function(source, &function);
        } else {
            puts("syntax ok");
        }
    }

    free(function.expressions.nodes);
    return ok ? 0 : 1;
}

static int show_tokens(const Source *source) {
    Lexer lexer = {.source = source, .line = 1, .column = 1};
    Token token;

    while (next_token(&lexer, &token)) {
        if (token.kind == TOKEN_EOF) {
            printf("%zu:%zu  eof\n", token.line, token.column);
            return 0;
        }

        const char *label = "symbol";
        if (token.kind == TOKEN_IDENTIFIER) {
            label = "identifier";
        } else if (token.kind == TOKEN_INTEGER) {
            label = "integer";
        } else if (token.kind >= TOKEN_FN && token.kind <= TOKEN_NOT) {
            label = "keyword";
        }

        printf("%zu:%zu  %s  ", token.line, token.column, label);
        fwrite(&source->bytes[token.start], 1, token.length, stdout);
        fputc('\n', stdout);
    }

    return 1;
}

int main(int argc, char *argv[]) {
    const char *usage = "Usage: ava show {source|tokens|syntax|ast} SOURCE_FILE\n";
    if (argc != 4 || !string_equals(argv[1], "show")) {
        fputs(usage, stderr);
        return 1;
    }

    bool want_tokens = string_equals(argv[2], "tokens");
    bool want_syntax = string_equals(argv[2], "syntax");
    bool want_ast = string_equals(argv[2], "ast");
    if (!want_tokens && !want_syntax && !want_ast && !string_equals(argv[2], "source")) {
        fputs(usage, stderr);
        return 1;
    }

    Source source = {.path = argv[3]};
    if (read_source(&source) != 0) {
        return 1;
    }

    if (want_ast || want_syntax || want_tokens) {
        int status;
        if (want_tokens) {
            status = show_tokens(&source);
        } else {
            status = show_parsed(&source, want_ast);
        }
        free(source.bytes);
        return status;
    }

    if (source.length == 0) {
        return 0;
    }

    size_t bytes_written = fwrite(source.bytes, 1, source.length, stdout);
    free(source.bytes);
    if (bytes_written != source.length || fflush(stdout) == EOF) {
        perror("stdout");
        return 1;
    }
    return 0;
}
