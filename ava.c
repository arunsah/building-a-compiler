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
    if (argc != 4 || !string_equals(argv[1], "show")) {
        fprintf(stderr, "Usage: ava show {source|tokens} SOURCE_FILE\n");
        return 1;
    }

    bool want_tokens = string_equals(argv[2], "tokens");
    if (!want_tokens && !string_equals(argv[2], "source")) {
        fprintf(stderr, "Usage: ava show {source|tokens} SOURCE_FILE\n");
        return 1;
    }

    Source source = {.path = argv[3]};
    if (read_source(&source) != 0) {
        return 1;
    }

    if (want_tokens) {
        int status = show_tokens(&source);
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
