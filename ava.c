// SPDX-FileCopyrightText: 2026 Arun Sah
// SPDX-License-Identifier: MIT
// Author: https://arunsah.com/

// Ava bootstrap compiler for x86-64 Linux.
// Build with cc -std=c17 -Wall -Wextra ava.c -o ava
//
// Read from the top to follow the data from source bytes to an executable.
// To trace a command, start at main near the end. process_program checks
// the source, process_ir chooses interpretation or code generation, and
// output_bytes selects a listing, raw bytes, an object or an executable.

#define _XOPEN_SOURCE 700
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

// Source files ===============================================================
//
// Source also describes binary input to the linker. Always use the recorded
// length, since zero is a valid byte in a file.

typedef struct {
    const char *path;
    unsigned char *bytes;
    size_t length;
} Source;

// Start with a zeroed Source and set only its borrowed path. On success the
// caller owns the bytes. An empty file leaves the buffer NULL and length zero.
static int read_source(Source *source) {
    const char *path = source->path;
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        perror(path);
        return 1;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        perror(path);
        fclose(file);
        return 1;
    }

    long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        perror(path);
        fclose(file);
        return 1;
    }

    size_t byte_count = (size_t)length;
    if (byte_count == 0) {
        fclose(file);
        return 0;
    }

    unsigned char *bytes = malloc(byte_count);
    if (bytes == NULL) {
        perror("malloc");
        fclose(file);
        return 1;
    }

    size_t bytes_read = fread(bytes, 1, byte_count, file);
    if (bytes_read != byte_count) {
        if (ferror(file)) {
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

typedef struct {
    Source *items;
    size_t count;
    size_t capacity;
} Sources;

// The table owns the bytes. The caller keeps the paths alive.
static void free_sources(Sources *sources) {
    for (size_t i = 0; i < sources->count; i++) {
        free(sources->items[i].bytes);
    }
    free(sources->items);
    *sources = (Sources){0};
}

static bool load_source(Sources *sources, const char *path, size_t *source_id) {
    if (sources->count == sources->capacity) {
        if (sources->capacity > SIZE_MAX / sizeof(Source) / 2) {
            fputs("too many source files\n", stderr);
            return false;
        }

        size_t capacity = sources->capacity == 0 ? 4 : sources->capacity * 2;
        Source *items = realloc(sources->items, capacity * sizeof(Source));
        if (!items) {
            perror("realloc");
            return false;
        }
        sources->items = items;
        sources->capacity = capacity;
    }

    Source file = {.path = path};
    if (read_source(&file) != 0) return false;

    *source_id = sources->count;
    sources->items[sources->count++] = file;
    return true;
}

// Use this for terminated C strings. Source tokens use spelling_equals.
static bool string_equals(const char *left, const char *right) {
    return strcmp(left, right) == 0;
}

// Scalar types and values ====================================================
//
// The checker assigns types. The interpreter keeps the low bits of each
// value and interprets the sign only when an operation needs it.

typedef uint32_t TypeId;

enum {
    TYPE_UNKNOWN,
    TYPE_UNIT,
    TYPE_BOOL,
    TYPE_I8, TYPE_I16, TYPE_I32, TYPE_I64,
    TYPE_U8, TYPE_U16, TYPE_U32, TYPE_U64,
    TYPE_USIZE,
    FIRST_DYNAMIC // The first ID after the built-in types.
};

static const char *const type_names[] = {
    [TYPE_UNIT] = "void",
    [TYPE_BOOL] = "bool",
    [TYPE_I8] = "i8",   [TYPE_I16] = "i16",
    [TYPE_I32] = "i32", [TYPE_I64] = "i64",
    [TYPE_U8] = "u8",   [TYPE_U16] = "u16",
    [TYPE_U32] = "u32", [TYPE_U64] = "u64",
    [TYPE_USIZE] = "usize"
};

typedef struct {
    TypeId type;
    uint64_t bits; // Scalar bits or a function index, according to type.
    size_t first;  // First cell of this aggregate in the owner's component array.
} Value;

// A completed calculation owns a copy of just its result's scalar leaves.
typedef struct {
    Value value; // A saved aggregate starts at component zero.
    Value *components;
} SavedValue;

static bool is_integer(TypeId type) {
    switch (type) {
    case TYPE_I8: case TYPE_I16: case TYPE_I32: case TYPE_I64:
    case TYPE_U8: case TYPE_U16: case TYPE_U32: case TYPE_U64:
    case TYPE_USIZE:
        return true;
    default:
        return false;
    }
}

static bool is_signed_integer(TypeId type) {
    return type >= TYPE_I8 && type <= TYPE_I64;
}

typedef struct {
    const char *name;
    const char *arch;
    const char *os;
    const char *abi;
    const char *format;
    unsigned pointer_width;
    const char *endianness;
} Target;

static const Target x86_64_linux = {
    .name = "x86_64-linux",
    .arch = "x86_64",
    .os = "linux",
    .abi = "sysv",
    .format = "elf",
    .pointer_width = 64,
    .endianness = "little",
};

static unsigned value_width(TypeId type) {
    switch (type) {
    case TYPE_BOOL: return 1;
    case TYPE_I8:  case TYPE_U8:  return 8;
    case TYPE_I16: case TYPE_U16: return 16;
    case TYPE_I32: case TYPE_U32: return 32;
    case TYPE_USIZE: return x86_64_linux.pointer_width;
    case TYPE_I64: case TYPE_U64: return 64;
    default: abort();
    }
}

static uint64_t value_mask(TypeId type) {
    unsigned width = value_width(type);
    if (width == 64) {
        // Shifting a 64-bit one by 64 places would be undefined in C.
        return UINT64_MAX;
    }
    return (UINT64_C(1) << width) - 1;
}

static Value make_value(TypeId type, uint64_t bits) {
    return (Value){.type = type, .bits = bits & value_mask(type)};
}

// An index belongs to this program's function table. Zero is a valid entry.
static Value function_value(TypeId signature, size_t index) {
    return (Value){.type = signature, .bits = index};
}

static uint64_t sign_bit(TypeId type) {
    return (value_mask(type) >> 1) + 1;
}

static int64_t signed_value(Value value) {
    if ((value.bits & sign_bit(value.type)) == 0) {
        return (int64_t)value.bits;
    }

    // Invert only the bits of this type. The result fits even for INT64_MIN.
    uint64_t inverted = value.bits ^ value_mask(value.type);
    return -1 - (int64_t)inverted;
}

static Value cast_integer(Value value, TypeId target) {
    uint64_t bits = value.bits;
    if (is_signed_integer(value.type)) {
        bits = (uint64_t)signed_value(value);
    }
    return make_value(target, bits);
}

static void write_value(FILE *out, Value value) {
    if (value.type == TYPE_UNIT) {
        fputs("()", out);
    } else if (value.type == TYPE_BOOL) {
        fputs(value.bits ? "true" : "false", out);
    } else if (is_signed_integer(value.type)) {
        fprintf(out, "%" PRId64, signed_value(value));
    } else {
        fprintf(out, "%" PRIu64, value.bits);
    }
}

static void print_value(Value value) {
    write_value(stdout, value);
}

// Lexical analysis ===========================================================
//
// The lexer advances through the source on demand. The token listing and
// the parser both consume the stream through next_token.

typedef enum {
    TOKEN_EOF,

    TOKEN_IDENTIFIER,
    TOKEN_INTEGER,
    TOKEN_STRING,

    TOKEN_FN,
    TOKEN_UNSAFE,
    TOKEN_IMPORT,
    TOKEN_PUB,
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
    TOKEN_AT,
    TOKEN_DOT,
    TOKEN_ELLIPSIS,
    TOKEN_RIGHT_PAREN,
    TOKEN_LEFT_BRACKET,
    TOKEN_RIGHT_BRACKET,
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
    TOKEN_COMMA,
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

// Spelling is a byte range in the source. Offsets start at zero, lines and
// columns at one. Keep the source alive as long as any token refers to it.
typedef struct {
    TokenKind kind;
    TypeId suffix_type;
    size_t source_id;
    size_t start;
    size_t length;
    size_t line;
    size_t column;
} Token;

// The source buffer has no terminating zero. Compare only the bytes
// belonging to this token.
static bool spelling_equals(const Source *source, const Token *token,
                            const char *expected) {
    if (token->length != strlen(expected)) {
        return false;
    }

    const unsigned char *spelling = &source->bytes[token->start];
    return memcmp(spelling, expected, token->length) == 0;
}

static TypeId lookup_type(const Source *source, Token token) {
    size_t count = sizeof type_names / sizeof type_names[0];
    for (size_t i = 0; i < count; i++) {
        const char *name = type_names[i];
        if (name != NULL && spelling_equals(source, &token, name)) {
            return (TypeId)i;
        }
    }
    return TYPE_UNKNOWN;
}

typedef struct {
    const Source *source;
    size_t source_id;
    size_t position;
    size_t line;
    size_t column;
} Lexer;

// A CRLF pair occupies two bytes but advances the line number only once.
static void advance_lexer(Lexer *lexer) {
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

typedef struct {
    const char *spelling;
    TokenKind kind;
} FixedSpelling;

static const FixedSpelling keywords[] = {
    {"fn",       TOKEN_FN},
    {"unsafe",   TOKEN_UNSAFE},
    {"import",   TOKEN_IMPORT},
    {"pub",      TOKEN_PUB},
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

// Read the entire word before testing for keywords, so return_value stays one name.
static Token scan_word(Lexer *lexer) {
    Token token = {
        .start = lexer->position,
        .line = lexer->line,
        .column = lexer->column,
    };

    const Source *source = lexer->source;
    advance_lexer(lexer);

    while (lexer->position < source->length &&
           is_word_continue(source->bytes[lexer->position])) {
        advance_lexer(lexer);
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

    advance_lexer(lexer);
    advance_lexer(lexer);
    return base;
}

static bool is_digit_in_base(unsigned char byte, int base) {
    if (is_ascii_digit(byte)) {
        return byte - '0' < base;
    }

    return base == 16 && ((byte >= 'a' && byte <= 'f') ||
                          (byte >= 'A' && byte <= 'F'));
}

static bool read_integer_suffix(Lexer *lexer, Token *integer) {
    const Source *source = lexer->source;
    Token suffix = {
        .source_id = lexer->source_id,
        .start = lexer->position,
        .line = lexer->line,
        .column = lexer->column,
    };

    while (lexer->position < source->length &&
           is_word_continue(source->bytes[lexer->position])) {
        advance_lexer(lexer);
    }
    suffix.length = lexer->position - suffix.start;

    TypeId kind = lookup_type(source, suffix);
    if (is_integer(kind)) {
        integer->suffix_type = kind;
        return true;
    }

    fprintf(stderr, "%s:%zu:%zu: unknown integer suffix '",
            source->path, suffix.line, suffix.column);
    fwrite(&source->bytes[suffix.start], 1, suffix.length, stderr);
    fputs("'\n", stderr);
    return false;
}

// Check the spelling now. The checker needs the surrounding expression to
// decide whether the magnitude fits the chosen integer type.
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
        advance_lexer(lexer);

        if (lexer->position < source->length &&
            source->bytes[lexer->position] == '_') {
            size_t next = lexer->position + 1;
            if (next == source->length || !is_digit_in_base(source->bytes[next], base)) {
                fprintf(stderr, "%s:%zu:%zu: expected a base-%d digit after '_'\n",
                        source->path, lexer->line, lexer->column, base);
                return false;
            }
            advance_lexer(lexer);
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
        if (is_ascii_letter(next) && !read_integer_suffix(lexer, token)) {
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

    advance_lexer(lexer);
    advance_lexer(lexer);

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
                advance_lexer(lexer);
                advance_lexer(lexer);
                return true;
            }
        }

        advance_lexer(lexer);
    }

    if (is_block) {
        fprintf(stderr, "%s:%zu:%zu: unterminated block comment\n",
                source->path, opening_line, opening_column);
        return false;
    }
    return true;
}

static const FixedSpelling symbols[] = {
    {"@", TOKEN_AT},
    {"(", TOKEN_LEFT_PAREN},   {")", TOKEN_RIGHT_PAREN},
    {"[", TOKEN_LEFT_BRACKET}, {"]", TOKEN_RIGHT_BRACKET},
    {"{", TOKEN_LEFT_BRACE},   {"}", TOKEN_RIGHT_BRACE},
    {"-", TOKEN_MINUS},        {"->", TOKEN_ARROW},
    {"+", TOKEN_PLUS},         {"+=", TOKEN_PLUS_ASSIGN},
    {"=", TOKEN_ASSIGN},       {"==", TOKEN_EQUAL},
    {">", TOKEN_GREATER},      {">=", TOKEN_GREATER_EQUAL},
    {">>", TOKEN_SHIFT_RIGHT}, {">>=", TOKEN_SHIFT_RIGHT_ASSIGN},
    {"/", TOKEN_SLASH},        {"/=", TOKEN_SLASH_ASSIGN},
    {",", TOKEN_COMMA},
    {".", TOKEN_DOT},          {"...", TOKEN_ELLIPSIS},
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

// Treat adjacent operator characters as one spelling. For example, +=- is
// unsupported even though += and - are valid separately. A comment ends the run.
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
    } else if (first == '.' && source->length - start >= 3 &&
               source->bytes[start + 1] == '.' && source->bytes[start + 2] == '.') {
        length = 3;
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
                advance_lexer(lexer);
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

static bool scan_string(Lexer *lexer, Token *token) {
    const Source *source = lexer->source;
    size_t start = lexer->position;
    size_t line = lexer->line;
    size_t column = lexer->column;

    advance_lexer(lexer);

    while (lexer->position < source->length) {
        unsigned char byte = source->bytes[lexer->position];
        if (byte == '\n' || byte == '\r') break;

        advance_lexer(lexer);
        if (byte == '"') {
            *token = (Token){
                .kind = TOKEN_STRING,
                .start = start,
                .length = lexer->position - start,
                .line = line,
                .column = column,
            };
            return true;
        }
    }

    fprintf(stderr, "%s:%zu:%zu: unterminated string\n",
            source->path, line, column);
    return false;
}

static bool scan_token(Lexer *lexer, Token *token) {
    const Source *source = lexer->source;

    while (lexer->position < source->length) {
        unsigned char byte = source->bytes[lexer->position];

        if (byte == ' ' || byte == '\t' || byte == '\r' || byte == '\n') {
            advance_lexer(lexer);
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

        if (byte == '"') {
            return scan_string(lexer, token);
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

// All successful scans, including lookahead and EOF, pass through here.
static bool next_token(Lexer *lexer, Token *token) {
    if (!scan_token(lexer, token)) return false;
    token->source_id = lexer->source_id;
    return true;
}

// Syntax tree ================================================================
//
// The parser builds the body and expression array. Checking later attaches
// types and binding indices to the same tree.

typedef enum {
    ABI_AVA,
    ABI_C
} FunctionAbi;

typedef size_t TypeSyntaxIndex;
static const TypeSyntaxIndex NO_TYPE_SYNTAX = SIZE_MAX;

// A type lists type indices. An expression lists indices in its own function.
typedef struct {
    size_t *elements;
    size_t count;
} TupleSyntax;

typedef struct {
    Token role; // Only a contextual input has a name.
    TypeSyntaxIndex type;
} TypeInput;

typedef struct {
    Token label; // Empty for a positional type argument.
    TypeSyntaxIndex type;
} TypeArgument;

typedef enum {
    TYPE_SYNTAX_NAME,
    TYPE_SYNTAX_QUALIFIED,
    TYPE_SYNTAX_APPLY,
    TYPE_SYNTAX_UNIT,
    TYPE_SYNTAX_GROUP,
    TYPE_SYNTAX_TUPLE,
    TYPE_SYNTAX_FUNCTION
} TypeSyntaxKind;

typedef struct {
    TypeSyntaxKind kind;
    size_t self_impl; // Nonzero only for Self written inside an impl.
    Token first;
    Token last;
    TypeSyntaxIndex child; // Path prefix, enclosed type or function result.
    TypeArgument *arguments;
    size_t argument_count;
    TupleSyntax tuple;
    FunctionAbi abi;
    bool is_unsafe;
    TypeInput *inputs;
    size_t ordinary_count;
    size_t input_count;
} TypeSyntax;

typedef struct {
    TypeSyntax *nodes;
    size_t count;
    size_t capacity;
} TypeNodes;

typedef struct Trait Trait;

typedef struct {
    TypeSyntaxIndex path;
    const Trait *trait; // Stable once all file modules have been parsed.
} Bound;

// A declaration introduces names. Each use supplies written types in source order.
typedef struct {
    Token name;
    TypeSyntaxIndex default_type; // NO_TYPE_SYNTAX when omitted.
    bool is_self; // The implicit parameter of one trait.
    Bound *bounds;
    size_t bound_count, bound_capacity;
    TypeId fallback; // Checked once, in terms of earlier parameters.
} TypeParameter;

// Borrow a node only while the array is stable. Keep indices across parsing.
static const TypeSyntax *type_node(const TypeNodes *types, TypeSyntaxIndex index) {
    return &types->nodes[index];
}

typedef enum {
    STMT_DECLARATION,
    STMT_ASSIGNMENT,
    STMT_RETURN,
    STMT_DISCARD,
    STMT_RESULT,
    STMT_WHILE,
    STMT_EXPRESSION,
    STMT_BREAK,
    STMT_CONTINUE
} StatementKind;

typedef struct {
    StatementKind kind;
    bool is_contextual;
    Token keyword;
    Token name;
    bool has_type;
    TypeSyntaxIndex type;
    bool has_pattern;
    size_t target_index; // A single assignment target or a pattern for either statement.
    TypeId declared_type; // Type of the entire initialiser.
    size_t calculation;   // One-based. Zero if no separate calculation is scheduled.
    Token assignment_operator;
    size_t value_index;
    size_t condition_index;
    size_t body_index;
    size_t binding_index;
} Statement;

typedef struct {
    Statement *statements;
    size_t count;
    size_t provider_count;
    size_t capacity;
    bool is_unsafe;
} Block;

typedef enum {
    EXPR_LEAF,
    EXPR_ANONYMOUS_FUNCTION,
    EXPR_UNIT,
    EXPR_TUPLE,
    EXPR_STRUCT,
    EXPR_PROJECT,
    EXPR_MEMBER,
    EXPR_CALL,
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_CAST,
    EXPR_BLOCK,
    EXPR_IF
} ExpressionKind;

typedef struct {
    bool named;
    Token label;
    size_t value_index;
    size_t parameter_index; // Destination parameter or structure field.
    TypeId word_type; // Required only for a system call's additional arguments.
} Argument;

typedef struct {
    size_t parameter_index; // Destination in the callee.
    size_t binding_index;   // Source in the caller.
} ForwardedArgument;

// An abstract use can carry a caller's type parameter into a callee slot.
// Zero means no dependency was recorded. Otherwise use a one-based slot.
typedef struct {
    size_t slot;
    bool wrapped;
} TypeDependency;

typedef struct {
    ExpressionKind kind;
    TypeId type;
    uint64_t magnitude;
    bool has_magnitude;
    Token token;
    size_t operand;
    size_t left;
    size_t right;
    TypeSyntaxIndex target_type;
    Block block;
    size_t condition_index;
    size_t then_index;
    bool has_else;
    size_t else_index;
    size_t binding_index;
    TypeId member_owner; // Owner selected by a receiver or qualified path.
    bool is_module_constant;
    size_t constant_index;
    TupleSyntax tuple;
    size_t position;       // Tuple position or checked structure field index.
    size_t base_index;     // Left of a dot or the path introducing a literal.
    TypeArgument *type_arguments; // On a name or member, even without a call.
    TypeDependency *dependencies; // Owned by the abstract check, in declaration order.
    size_t type_argument_count;
    size_t callee_index;   // Expression to the left of the argument list.
    bool is_function_ref;  // A name that resolves to a function declaration.
    bool is_indirect;      // A call through a value in callee_index.
    TypeId layout_type; // A query about a type, with no runtime arguments.
    bool compares_with_calls; // A tuple comparison may also invoke methods.
    bool calls_equality; // A structure comparison has a concrete call target.
    const Trait *bound_trait; // Choice made in the abstract body, before substitution.
    bool has_receiver;     // A dot call supplies parameter zero from base_index.
    size_t function_index; // A function reference or direct call target.
    Argument *arguments;
    size_t argument_count;
    size_t ordinary_argument_count;
    ForwardedArgument *forwarded;
    size_t forwarded_count;
} Expression;

typedef struct {
    Expression *nodes;
    size_t count;
    size_t capacity;
} Expressions;

typedef struct {
    Token name;
    Token keyword;
    TypeId type;
    bool is_parameter;
    bool is_contextual;
    bool is_mutable;
    size_t calculation; // Several names may share a single saved result.
    size_t first;       // First scalar component within that result.
} Binding;

typedef struct {
    Binding *items;
    size_t count;
    // Borrowed from the completed syntax tree, in checking order.
    const Statement **initialisers;
    size_t initialiser_count;
} Bindings;

typedef struct {
    Token name;
    TypeSyntaxIndex type;
    TypeId type_kind;
    bool is_mutable;
    bool has_default;
    size_t default_index;
} Parameter;

typedef enum {
    INTRINSIC_NONE,
    INTRINSIC_POP_COUNT,
    INTRINSIC_LINUX_SYSCALL,
    INTRINSIC_SIZE, INTRINSIC_ALIGN, INTRINSIC_OFFSET,
    INTRINSIC_EQUAL // Internal callable form of an existing comparison.
} IntrinsicKind;

typedef enum {
    IMPL_SOURCE,
    IMPL_INTRINSIC,
    IMPL_EXTERNAL
} ImplementationKind;

// A reference needs a local body or a symbol supplied at link time.
// Some builtins can only be expanded at a direct call site.
typedef enum {
    BODY_LOCAL,
    BODY_AT_CALL,
    BODY_EXTERNAL,
    BODY_INVALID
} BodyPlan;

static bool is_layout_query(IntrinsicKind kind) {
    return kind == INTRINSIC_SIZE || kind == INTRINSIC_ALIGN || kind == INTRINSIC_OFFSET;
}

static BodyPlan implementation_plan(ImplementationKind implementation, IntrinsicKind intrinsic) {
    switch (implementation) {
    case IMPL_SOURCE:
        if (intrinsic == INTRINSIC_NONE) return BODY_LOCAL;
        break;
    case IMPL_INTRINSIC:
        if (intrinsic == INTRINSIC_POP_COUNT || intrinsic == INTRINSIC_EQUAL) return BODY_LOCAL;
        if (intrinsic == INTRINSIC_LINUX_SYSCALL) return BODY_AT_CALL;
        break;
    case IMPL_EXTERNAL:
        if (intrinsic == INTRINSIC_NONE) return BODY_EXTERNAL;
        break;
    }
    return BODY_INVALID;
}

enum {
    LINUX_X64_MAX_WORDS = 6,
    LINUX_X64_WORD_BITS = 64
};

typedef struct {
    TypeId first; // Consecutive abstract IDs belonging to one declaration.
    size_t count;
    TypeId *arguments; // Substitutions in declaration order. May still mention an outer type.
} TypeScope;

typedef struct Function {
    struct Function *syntax; // Owned by the abstract check, borrowed by its instances.
    const struct Function *field_template; // A field scope lives outside Program.functions.
    size_t template_index; // Source declaration of a concrete instance.
    TypeScope type_scope; // Also visible to nested anonymous functions.
    Token name; // The fn token for an anonymous function.
    struct Function *requirement; // Owned, with Self substituted in the trait's scope.
    const struct Structure *derived; // Borrowed by a generated equality method.
    bool is_requirement; // A header owned by a trait, with no executable body.
    size_t owner_count; // Leading type parameters supplied by the impl.
    TypeId receiver_type; // Self in this checked member.
    size_t impl_id; // Lexical owner, inherited by anonymous functions.
    size_t module_id;
    bool is_public;
    bool is_anonymous;
    bool is_method; // The first ordinary parameter of an impl function is self.
    bool is_unsafe;
    ImplementationKind implementation;
    FunctionAbi abi;
    bool requests_c_export; // The declaration says export "c".
    bool is_c_export; // Selected by the root module for this compilation.
    bool is_ava_export; // Several public names can share this body.
    Token abi_name;
    Token external_module; // Quoted provider on an external Ava declaration.
    Token external_name;   // Original name before any local alias.
    char *external_symbol; // Owned link name of an external Ava declaration.
    char *member_symbol; // Owned export of a source implementation member.
    IntrinsicKind intrinsic_kind;
    bool takes_path; // The .path operand in a builtin declaration.
    Token intrinsic_name;
    TypeParameter *type_parameters;
    size_t type_parameter_count;
    Token ellipsis;
    Parameter *parameters;
    size_t parameter_count;
    size_t parameter_capacity;
    size_t ordinary_parameter_count;
    TypeSyntaxIndex return_type;
    TypeId result_kind;
    TypeId signature_id; // TYPE_UNKNOWN for a variadic builtin.
    Block body;
    Expressions expressions;
    Bindings bindings;
} Function;

// A concrete method supplies the body. Its trait supplies the direct call's
// labels and defaults. An indirect call sees only the signature.
static const Function *call_header(const Function *fn) {
    return fn->requirement ? fn->requirement : fn;
}

static bool is_template(const Function *fn) {
    return fn->type_scope.count && !fn->type_scope.arguments;
}

// Keep the body at a stable address while the list of requests grows.
typedef struct {
    size_t declaration;
    Token site;
    size_t parent; // One-based queue index, zero for a root request.
    const TypeDependency *dependencies; // Borrowed from the abstract call site.
    Function *body;
} Instance;

typedef enum {
    INIT_UNCHECKED,
    INIT_CHECKING,
    INIT_CHECKED
} InitialiserState;

typedef struct {
    bool is_public;
    InitialiserState state;
    Statement declaration;
    Function scope;
} ModuleConstant;

typedef struct {
    Token name;
    bool is_public;
    TypeSyntaxIndex type;
    TypeId type_kind; // Resolved in the module that declared the structure.
    bool has_default;
    size_t default_index;
} Field;

typedef enum {
    STRUCT_NAMED,
    STRUCT_VISITING,
    STRUCT_COMPLETE
} StructureState;

// Only member names are shared. A primitive has no field list or aggregate layout.
typedef struct {
    struct ModuleName *items;
    size_t count;
    size_t capacity;
} TypeMembers;

// A summary keeps one field path witnessing each embedded parameter.
typedef struct {
    size_t owner;
    Token field;
} FieldStep;

typedef struct {
    FieldStep *steps;
    size_t count;
} InlinePath;

typedef struct Structure {
    Token name;
    TypeParameter *type_parameters;
    size_t type_parameter_count;
    bool is_public;
    size_t module_id;
    TypeId id;
    // A published identity survives a change of file or local spelling.
    Token external_module, external_name;
    Token *aliases;
    size_t alias_count, alias_capacity;
    Token interface_name; // Spelling in the interface being written.
    bool published, described;
    StructureState state; // Tracks containment by value, independent of defaults.
    TypeScope scope;
    InlinePath *embedded;
    Field *fields;
    size_t field_count;
    size_t field_capacity;
    size_t derive_impl; // One-based index of an attached request, or zero.
    Function defaults; // Own the expression trees, as for parameter defaults.
    // Associated names never participate in field layout.
    TypeMembers members;
} Structure;

// The headers share a single abstract Self. Only the actual implementation
// bodies receive function indices and can appear in executable IR.
struct Trait {
    size_t module_id;
    Token name;
    bool is_public;
    Token role; // Empty for ordinary traits.
    size_t first_lambda, lambda_count; // Nested in parameter defaults.
    TypeParameter self;
    Function *requirements;
    size_t count;
    size_t capacity;
};

typedef struct {
    size_t module_id;
    TypeSyntaxIndex target;
    Token external_module;
    TypeSyntaxIndex trait_path; // NO_TYPE_SYNTAX for an inherent impl.
    TypeParameter *parameters;
    size_t count;
    TypeId closed; // Exact owner, or zero for a uniform implementation.
    Token derive; // Location of @ on a generated implementation.
    size_t *methods; // Concrete function indices in trait declaration order.
    const Trait *trait; // Resolved after all imports have been bound.
    const struct ModuleName *owner; // Borrowed once module name tables are complete.
} ImplBlock;

typedef struct {
    Function *functions;
    size_t count;
    size_t capacity;
    size_t main_index;

    Instance *instances;
    size_t instance_count;
    size_t checking_instance; // One-based queue cursor, zero outside the work list.
    size_t instance_capacity;
    TypeNodes types;
    // Keep active initialisers stable until checking has finished.
    ModuleConstant **pending_constants;
    size_t pending_count, pending_capacity;
    ModuleConstant *constants;
    size_t constant_count;
    size_t constant_capacity;
    Structure *structures;
    size_t structure_count;
    size_t structure_capacity;
    Trait *traits;
    size_t trait_count;
    size_t trait_capacity;
    ImplBlock *impls;
    size_t impl_count;
    size_t impl_capacity;
} Program;

typedef struct {
    Token name;
    Token local;
} ImportMember;

typedef enum {
    IMPORT_NAMESPACE,
    IMPORT_ALL,
    IMPORT_SELECTED,
} ImportKind;

typedef struct {
    bool is_public;
    Token path;
    ImportKind kind;
    size_t target_module;
    Token alias;
    ImportMember *members;
    size_t count;
    size_t capacity;
} Import;

typedef struct {
    size_t position;
    size_t line;
    size_t column;
    Token current;
    bool line_break_before;
} ResumePoint;

typedef struct {
    char *path;
    size_t module_id;
} FolderMember;

typedef struct {
    FolderMember *items;
    size_t count;
    size_t capacity;
} FolderMembers;

static void free_members(FolderMembers *members) {
    for (size_t i = 0; i < members->count; i++) {
        free(members->items[i].path);
    }
    free(members->items);
}

static bool append_file(FolderMembers *members, char *path) {
    if (members->count == members->capacity) {
        if (members->capacity > SIZE_MAX / sizeof(FolderMember) / 2) {
            fputs("too many folder members\n", stderr);
            return false;
        }
        size_t capacity = members->capacity ? members->capacity * 2 : 4;
        FolderMember *items = realloc(members->items, capacity * sizeof *items);
        if (!items) {
            perror("realloc");
            return false;
        }
        members->items = items;
        members->capacity = capacity;
    }
    members->items[members->count++] = (FolderMember){path, SIZE_MAX};
    return true;
}

static bool is_ava_filename(const char *name) {
    size_t n = strlen(name);
    return n >= 4 && strcmp(name + n - 4, ".ava") == 0;
}

static bool consider_entry(FolderMembers *members, const char *folder,
                           const char *name) {
    if (!is_ava_filename(name)) return true;
    size_t n = strlen(name);

    size_t length = strlen(folder);
    if (length > SIZE_MAX - n - 2) {
        fputs("folder member path too long\n", stderr);
        return false;
    }
    char *path = malloc(length + n + 2);
    if (!path) {
        perror("malloc");
        return false;
    }
    memcpy(path, folder, length);
    path[length] = '/';
    memcpy(path + length + 1, name, n + 1);

    struct stat info;
    if (stat(path, &info) != 0) {
        perror(path);
        free(path);
        return false;
    }
    if (!S_ISREG(info.st_mode)) {
        free(path);
        return true;
    }
    if (!append_file(members, path)) {
        free(path);
        return false;
    }
    return true;
}

static int compare_members(const void *a, const void *b) {
    const FolderMember *left = a;
    const FolderMember *right = b;
    return strcmp(left->path, right->path);
}

static bool read_folder(const char *folder, FolderMembers *members) {
    DIR *dir = opendir(folder);
    if (!dir) {
        perror(folder);
        return false;
    }

    bool ok = true;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            if (errno != 0) {
                perror(folder);
                ok = false;
            }
            break;
        }
        if (!consider_entry(members, folder, entry->d_name)) {
            ok = false;
            break;
        }
    }
    if (closedir(dir) != 0) {
        perror(folder);
        ok = false;
    }
    if (ok && members->count > 1) {
        qsort(members->items, members->count, sizeof(FolderMember), compare_members);
    }
    return ok;
}

typedef enum {
    MODULE_FILE,
    MODULE_FOLDER
} ModuleKind;

typedef enum {
    MODULE_VISITING,
    MODULE_COMPLETE
} ModuleState;

typedef enum {
    NAME_FUNCTION,
    NAME_NAMESPACE,
    NAME_CONSTANT,
    NAME_STRUCTURE,
    NAME_TRAIT,
    NAME_PRIMITIVE // Used as a type qualifier, never inserted into module scope.
} ModuleNameKind;

static const char *const module_name_kinds[] = {
    [NAME_FUNCTION] = "function",
    [NAME_NAMESPACE] = "module",
    [NAME_CONSTANT] = "constant",
    [NAME_STRUCTURE] = "structure",
    [NAME_TRAIT] = "trait",
    [NAME_PRIMITIVE] = "primitive"
};

typedef struct ModuleName {
    TypeId exact_owner; // Zero for members shared by every application.
    Token name;
    Token site;
    ModuleNameKind kind;
    size_t target;
    bool is_public;
    char *export_symbol; // Owned by this public binding in a library root.
} ModuleName;

typedef struct {
    ModuleName qualifier;
    TypeMembers members;
} Primitive;

typedef struct {
    ModuleKind kind;
    char *canonical_path;
    ModuleState state;

    // File modules retain their source and parser position.
    size_t source_id;
    ResumePoint resume;

    Import *imports;
    size_t count;
    size_t capacity;
    size_t next_dependency;
    FolderMembers members;

    // All constants parsed in this file, including private impl members.
    size_t first_constant;
    size_t constant_count;

    // Both file and folder modules provide a namespace.
    ModuleName *names;
    size_t name_count;
    size_t name_capacity;
} Module;

typedef struct {
    size_t *items;
    size_t count;
    size_t capacity;
} ModuleIds;

typedef struct {
    Module *items;
    size_t count;
    size_t capacity;
    ModuleIds order;
} Modules;

typedef struct {
    char *name;
    char *path;
} LibraryRoot;

typedef struct {
    LibraryRoot *items;
    size_t count;
    size_t capacity;
} LibraryRoots;

// Optional CPU features understood by our first backend.
enum {
    FEATURE_POPCNT,
    FEATURE_COUNT
};

static const char *const feature_names[FEATURE_COUNT] = {
    [FEATURE_POPCNT] = "popcnt"
};

typedef enum {
    FEATURE_DEFAULT,
    FEATURE_ENABLED,
    FEATURE_DISABLED
} FeatureSetting;

typedef struct {
    const char **names; // Borrow the strings from argv.
    size_t count;
    size_t capacity;
} BuildOptions;

// The paths are borrowed from argv until the build finishes.
typedef struct {
    char **paths;
    size_t count;
} ObjectPaths;

// Every entry describes a distinct fixed signature in this compilation.
// The parameter array contains ordinary inputs followed by contextual inputs.
typedef struct {
    FunctionAbi abi;
    bool is_unsafe;
    TypeId result;
    TypeId *parameters;
    Token *roles; // One token per contextual input, borrowed source text.
    size_t ordinary_count;
    size_t count;
} Signature;

typedef struct {
    size_t first;
    size_t count;
} ComponentRange;

typedef struct {
    TypeId *elements; // Immediate children in tuple or declaration order.
    size_t count;
    ComponentRange *ranges; // Relative to the start of this aggregate.
    size_t component_count;
    bool needs_test; // False for tuples made entirely from unit.
    bool calls_equality; // A tuple containing a structure may call user code.
} AggregateType;

typedef enum {
    KIND_FUNCTION,
    KIND_TUPLE,
    KIND_STRUCTURE,
    KIND_PARAMETER
} TypeKind;

typedef struct {
    uint64_t size;
    uint64_t alignment; // Zero until computed. An empty object has alignment one.
    uint64_t *offsets;   // Owned by the type entry, one per immediate child.
} ObjectLayout;

typedef struct {
    TypeKind kind;
    uint32_t index; // Position in the description array for this kind.
    const TypeParameter *parameter; // Borrowed from the declaration for KIND_PARAMETER.
    size_t equal_slot; // One plus the selected concrete function index, zero until requested.
    TypeId *arguments; // Owned for KIND_STRUCTURE, in parameter order.
    size_t argument_count;
    size_t default_row;
    Function *defaults; // Checked concrete view, owned by the type entry.
    AggregateType *application; // Separate storage survives growth of entries.
    StructureState planning;
    ObjectLayout layout;
} TypeEntry;

typedef struct {
    const TypeParameter *parameter; // Owned by a structure declaration.
    TypeId argument;
    Token site;
} FieldBound;

typedef struct {
    const Trait *equal_trait; // Borrowed after all sources have been parsed.
    TypeEntry *entries;
    size_t count;
    size_t capacity;
    Signature *signatures;
    size_t signature_count;
    size_t signature_capacity;
    AggregateType *tuples;
    size_t tuple_count;
    size_t tuple_capacity;
    AggregateType *structure_shapes; // Indexed by declaration, independent of tuple interning.
    size_t application_depth;
    TypeId *default_owners;
    size_t default_count, default_capacity;
    FieldBound *pending_bounds;
    size_t bound_count, bound_capacity;
    bool resolving_fields; // Signatures can mention a type without demanding its layout.
    size_t structure_count;
} TypeTable;

static void free_signature(Signature *s) {
    free(s->parameters);
    free(s->roles);
}

static bool allocate_inputs(Signature *s, size_t ordinary, size_t count) {
    s->ordinary_count = ordinary;
    s->count = count;
    if (count != 0) {
        s->parameters = calloc(count, sizeof *s->parameters);
        if (!s->parameters) {
            perror("calloc");
            return false;
        }
    }
    if (ordinary < count) {
        s->roles = calloc(count - ordinary, sizeof *s->roles);
        if (!s->roles) {
            perror("calloc");
            free(s->parameters);
            return false;
        }
    }
    return true;
}

static void free_function(Function *function);

static void free_type_table(TypeTable *table) {
    free(table->pending_bounds);
    for (size_t i = 0; i < table->signature_count; i++)
        free_signature(&table->signatures[i]);
    for (size_t i = 0; i < table->tuple_count; i++) {
        free(table->tuples[i].elements);
        free(table->tuples[i].ranges);
    }
    for (size_t i = 0; i < table->structure_count; i++) {
        free(table->structure_shapes[i].elements);
        free(table->structure_shapes[i].ranges);
    }
    free(table->default_owners);
    free(table->structure_shapes);
    free(table->signatures);
    free(table->tuples);
    for (size_t i = 0; i < table->count; i++) {
        if (table->entries[i].defaults) {
            free_function(table->entries[i].defaults);
            free(table->entries[i].defaults);
        }
        AggregateType *shape = table->entries[i].application;
        if (shape) {
            free(shape->elements);
            free(shape->ranges);
            free(shape);
        }
        free(table->entries[i].arguments);
        free(table->entries[i].layout.offsets);
    }
    free(table->entries);
}

// These pointers are borrowed until the next insertion. Keep IDs across calls.
static const TypeEntry *type_entry(const TypeTable *table, TypeId id) {
    if (!table || id < FIRST_DYNAMIC) return NULL;
    size_t i = id - FIRST_DYNAMIC;
    return i < table->count ? &table->entries[i] : NULL;
}

static const Signature *signature_for(const TypeTable *table, TypeId id) {
    const TypeEntry *entry = type_entry(table, id);
    if (!entry || entry->kind != KIND_FUNCTION || entry->index >= table->signature_count)
        return NULL;
    return &table->signatures[entry->index];
}

static const AggregateType *tuple_for(const TypeTable *table, TypeId id) {
    const TypeEntry *entry = type_entry(table, id);
    if (!entry || entry->kind != KIND_TUPLE || entry->index >= table->tuple_count)
        return NULL;
    return &table->tuples[entry->index];
}

// Share the ordered children. A named type still has its own TypeId.
static const AggregateType *aggregate_for(const TypeTable *table, TypeId id) {
    const TypeEntry *entry = type_entry(table, id);
    if (!entry) return NULL;
    if (entry->kind == KIND_TUPLE) return tuple_for(table, id);
    if (entry->kind != KIND_STRUCTURE || entry->index >= table->structure_count)
        return NULL;
    if (entry->argument_count) return entry->application;
    return &table->structure_shapes[entry->index];
}

typedef enum {
    COMPILE_PROGRAM,
    COMPILE_LIBRARY
} CompilationKind;

// Ordered by the first interface format that can describe each type.
typedef enum {
    INTERFACE_SCALARS,
    INTERFACE_CALLBACKS,
    INTERFACE_TUPLES,
    INTERFACE_STRUCTURES
} InterfaceFormat;

typedef struct {
    Sources sources;
    Modules modules;
    CompilationKind kind;
    const char *library_module; // Borrowed from argv for a native Ava library.
    bool no_prelude;
    bool has_core;
    size_t core_id;
    Primitive primitives[FIRST_DYNAMIC];
    Program program;
    TypeTable types;
    InterfaceFormat interface_format;
    LibraryRoots libraries;
    const Target *target;
    FeatureSetting features[FEATURE_COUNT];
    BuildOptions build;
    ObjectPaths objects;
    const char *lib_root; // Borrowed from argv when --lib-root is present.
} Compilation;

// No optional features are enabled by the baseline profile.
static bool feature_enabled(const Compilation *compilation, size_t i) {
    return compilation->features[i] == FEATURE_ENABLED;
}

static void free_module(Module *module) {
    for (size_t i = 0; i < module->count; i++) {
        free(module->imports[i].members);
    }
    free_members(&module->members);
    free(module->imports);
    for (size_t i = 0; i < module->name_count; i++) {
        free(module->names[i].export_symbol);
    }
    free(module->names);
}

static bool append_member(Import *item, ImportMember member) {
    if (item->count == item->capacity) {
        if (item->capacity > SIZE_MAX / sizeof member / 2) {
            fputs("too many imported names\n", stderr);
            return false;
        }
        size_t capacity = item->capacity == 0 ? 4 : item->capacity * 2;
        ImportMember *members = realloc(item->members, capacity * sizeof member);
        if (!members) {
            perror("realloc");
            return false;
        }
        item->members = members;
        item->capacity = capacity;
    }
    item->members[item->count++] = member;
    return true;
}

// Reserve a zeroed entry first so free_module also owns a partial import.
static Import *begin_import(Module *module) {
    if (module->count == module->capacity) {
        if (module->capacity > SIZE_MAX / sizeof(Import) / 2) {
            fputs("too many imports\n", stderr);
            return NULL;
        }
        size_t capacity = module->capacity == 0 ? 4 : module->capacity * 2;
        Import *imports = realloc(module->imports, capacity * sizeof(Import));
        if (!imports) {
            perror("realloc");
            return NULL;
        }
        module->imports = imports;
        module->capacity = capacity;
    }
    Import *item = &module->imports[module->count++];
    *item = (Import){0};
    return item;
}

static void free_function(Function *function) {
    for (size_t i = 0; i < function->expressions.count; i++) {
        Expression *node = &function->expressions.nodes[i];
        free(node->dependencies);
        if (!function->syntax) free(node->type_arguments);
        if (node->kind == EXPR_BLOCK) {
            free(node->block.statements);
        } else if (node->kind == EXPR_TUPLE) {
            if (!function->syntax) free(node->tuple.elements);
        } else if (node->kind == EXPR_CALL || node->kind == EXPR_STRUCT) {
            free(node->arguments);
            free(node->forwarded);
        }
    }

    if (function->requirement) {
        free_function(function->requirement);
        free(function->requirement);
    }
    free(function->external_symbol);
    free(function->member_symbol);
    if (function->type_scope.arguments) {
        // Only the enclosing concrete function owns the argument array.
        if (!function->is_anonymous) free(function->type_scope.arguments);
    } else if (function->syntax) {
        free_function(function->syntax);
        free(function->syntax);
    } else {
        for (size_t i = 0; i < function->type_parameter_count; i++)
            free(function->type_parameters[i].bounds);
        free(function->type_parameters);
    }
    free(function->parameters);
    free(function->bindings.items);
    free(function->bindings.initialisers);
    free(function->body.statements);
    free(function->expressions.nodes);
}

// Input arrays already exist at this size. Keep each original index in
// the checked view, including indices in a block and in a call's arguments.
static void *checked_records(const void *items, size_t count, size_t size) {
    if (!count) return NULL;
    void *copy = calloc(count, size);
    if (!copy) {
        perror("calloc");
        return NULL;
    }
    return memcpy(copy, items, count * size);
}

static bool checked_block(Block *block, const Block *syntax) {
    block->capacity = syntax->count;
    block->statements = checked_records(syntax->statements, syntax->count, sizeof(Statement));
    return !syntax->count || block->statements;
}

// Each check starts from the original indices and owns its writable records.
static bool make_checked_view(Function *fn, Function *syntax, TypeScope scope) {
    *fn = *syntax;
    fn->syntax = syntax;
    fn->type_scope = scope;
    fn->external_symbol = fn->member_symbol = NULL;
    fn->bindings = (Bindings){0};
    fn->expressions = (Expressions){0};
    fn->body.statements = NULL;
    fn->parameter_capacity = syntax->parameter_count;
    fn->parameters = checked_records(syntax->parameters, syntax->parameter_count, sizeof(Parameter));
    if (fn->parameter_count && !fn->parameters) return false;
    if (!checked_block(&fn->body, &syntax->body)) return false;

    size_t count = syntax->expressions.count;
    if (!count) return true;
    fn->expressions.nodes = calloc(count, sizeof(Expression));
    if (!fn->expressions.nodes) {
        perror("calloc");
        return false;
    }
    fn->expressions.capacity = count;
    for (size_t i = 0; i < count; i++) {
        const Expression *src = &syntax->expressions.nodes[i];
        Expression *dst = &fn->expressions.nodes[i];
        *dst = *src;
        fn->expressions.count++; // Cleanup includes this record if allocation fails.
        if (src->kind == EXPR_BLOCK) {
            if (!checked_block(&dst->block, &src->block)) return false;
        } else if (src->kind == EXPR_CALL || src->kind == EXPR_STRUCT) {
            dst->forwarded = NULL;
            dst->forwarded_count = 0;
            dst->arguments = checked_records(src->arguments, src->argument_count, sizeof(Argument));
            if (src->argument_count && !dst->arguments) return false;
        }
    }
    return true;
}

static bool begin_abstract_check(Function *fn, TypeScope scope) {
    Function *syntax = malloc(sizeof *syntax);
    if (!syntax) {
        perror("malloc");
        return false;
    }
    *syntax = *fn;
    return make_checked_view(fn, syntax, scope);
}

// A successful move into Program.functions zeroes its source. The same
// cleanup therefore handles failure before, during or after the moves.
static void free_instances(Program *p) {
    // Release a nested lambda before the function lending its type arguments.
    for (size_t i = p->instance_count; i > 0; i--) {
        Function *body = p->instances[i - 1].body;
        free_function(body);
        free(body);
    }
    free(p->instances);
    p->instances = NULL;
    p->instance_count = p->instance_capacity = 0;
}

static void free_program(Program *program) {
    free_instances(program);
    // The appended instances borrow syntax from earlier declarations.
    for (size_t i = program->count; i > 0; i--) {
        free_function(&program->functions[i - 1]);
    }
    for (size_t i = 0; i < program->constant_count; i++) {
        free_function(&program->constants[i].scope);
    }
    for (size_t i = 0; i < program->types.count; i++) {
        free(program->types.nodes[i].arguments);
        free(program->types.nodes[i].inputs);
        free(program->types.nodes[i].tuple.elements);
    }
    for (size_t i = 0; i < program->structure_count; i++) {
        for (size_t j = 0; j < program->structures[i].type_parameter_count; j++)
            free(program->structures[i].type_parameters[j].bounds);
        if (program->structures[i].embedded) {
            for (size_t j = 0; j < program->structures[i].type_parameter_count; j++)
                free(program->structures[i].embedded[j].steps);
            free(program->structures[i].embedded);
        }
        free(program->structures[i].type_parameters);
        free(program->structures[i].aliases);
        free(program->structures[i].fields);
        free(program->structures[i].members.items);
        free_function(&program->structures[i].defaults);
    }
    free(program->structures);
    for (size_t i = 0; i < program->trait_count; i++) {
        Trait *trait = &program->traits[i];
        for (size_t j = 0; j < trait->count; j++) free_function(&trait->requirements[j]);
        free(trait->requirements);
    }
    free(program->traits);
    for (size_t i = 0; i < program->impl_count; i++) {
        ImplBlock *block = &program->impls[i];
        for (size_t j = 0; j < block->count; j++) free(block->parameters[j].bounds);
        free(block->parameters);
        free(block->methods);
    }
    free(program->impls);
    free(program->types.nodes);
    free(program->functions);
    for (size_t i = 0; i < program->pending_count; i++) {
        free_function(&program->pending_constants[i]->scope);
        free(program->pending_constants[i]);
    }
    free(program->pending_constants);
    free(program->constants);
}

static bool append_module_constant(Program *program, ModuleConstant *constant) {
    if (program->constant_count == program->constant_capacity) {
        if (program->constant_capacity > SIZE_MAX / sizeof(ModuleConstant) / 2) {
            fputs("too many module constants\n", stderr);
            return false;
        }

        size_t capacity = program->constant_capacity ? program->constant_capacity * 2 : 8;
        ModuleConstant *items = realloc(program->constants, capacity * sizeof *items);
        if (!items) {
            perror("realloc");
            return false;
        }
        program->constants = items;
        program->constant_capacity = capacity;
    }

    program->constants[program->constant_count++] = *constant;
    *constant = (ModuleConstant){0};
    return true;
}

// Transfer the function's buffers to the program only on success.
static bool append_function(Program *program, Function *function) {
    if (program->count == program->capacity) {
        if (program->capacity > SIZE_MAX / sizeof(Function) / 2) {
            fputs("too many functions\n", stderr);
            return false;
        }

        size_t capacity = program->capacity == 0 ? 8 : program->capacity * 2;
        Function *functions = realloc(program->functions, capacity * sizeof(Function));
        if (functions == NULL) {
            perror("realloc");
            return false;
        }
        program->functions = functions;
        program->capacity = capacity;
    }

    program->functions[program->count] = *function;
    program->count++;
    *function = (Function){0};
    return true;
}

// Parser =====================================================================
//
// Keep one current token. Statements and expressions can contain blocks,
// so the expression and block parsers call each other.

typedef struct {
    Lexer lexer;
    Token current;
    bool line_break_before;
    bool ignore_line_breaks;
    bool in_condition; // Conditional imports only.
    bool before_body;  // Outermost level of an ordinary if or while condition.
    Expressions *expressions;
    Program *program;
    size_t module_id;
    size_t impl_id; // Zero outside an impl, otherwise the block index plus one.
} Parser;

// Skipping whitespace and comments may cross a line. Preserve that fact
// so the parser can decide whether a complete expression ends here.
static bool advance_token(Parser *parser) {
    size_t previous_end_line = parser->lexer.line;

    if (!next_token(&parser->lexer, &parser->current)) {
        return false;
    }

    parser->line_break_before = parser->current.line > previous_end_line;
    return true;
}

static bool at_expression_boundary(const Parser *parser) {
    return parser->line_break_before && !parser->ignore_line_breaks;
}

static bool expect_token(Parser *parser, TokenKind kind, const char *message) {
    if (parser->current.kind != kind) {
        if (kind == TOKEN_IDENTIFIER && parser->current.kind == TOKEN_UNSAFE) {
            message = "'unsafe' is a reserved keyword, choose another name";
        }
        fprintf(stderr, "%s:%zu:%zu: %s\n", parser->lexer.source->path,
                parser->current.line, parser->current.column, message);
        return false;
    }
    return advance_token(parser);
}

static bool take_token(Parser *parser, TokenKind kind, const char *message,
                       Token *result) {
    Token token = parser->current;
    if (!expect_token(parser, kind, message)) {
        return false;
    }
    *result = token;
    return true;
}

static bool declaration_error(const Source *source, Token at, const char *message) {
    fprintf(stderr, "%s:%zu:%zu: error: %s\n",
            source->path, at.line, at.column, message);
    return false;
}

static bool append_tuple_element(TupleSyntax *tuple, size_t *capacity, size_t index) {
    if (tuple->count == *capacity) {
        if (*capacity > SIZE_MAX / sizeof(size_t) / 2) {
            fputs("too many tuple elements\n", stderr);
            return false;
        }
        size_t next = *capacity == 0 ? 2 : *capacity * 2;
        size_t *elements = realloc(tuple->elements, next * sizeof(size_t));
        if (!elements) {
            perror("realloc");
            return false;
        }
        tuple->elements = elements;
        *capacity = next;
    }
    tuple->elements[tuple->count++] = index;
    return true;
}

// Return the new array only on success. Its owner keeps the old pointer on failure.
static void *grow_type_array(void *items, size_t *capacity, size_t size) {
    if (*capacity > SIZE_MAX / size / 2) {
        fputs("type table is too large\n", stderr);
        return NULL;
    }
    size_t next = *capacity == 0 ? 8 : *capacity * 2;
    void *larger = realloc(items, next * size);
    if (!larger) {
        perror("realloc");
        return NULL;
    }
    *capacity = next;
    return larger;
}

static bool append_type(TypeNodes *types, TypeSyntax node, TypeSyntaxIndex *index) {
    if (types->count == types->capacity) {
        if (types->capacity > SIZE_MAX / sizeof node / 2) {
            fputs("too many type nodes\n", stderr);
            return false;
        }
        size_t capacity = types->capacity == 0 ? 8 : types->capacity * 2;
        TypeSyntax *nodes = realloc(types->nodes, capacity * sizeof node);
        if (!nodes) {
            perror("realloc");
            return false;
        }
        types->nodes = nodes;
        types->capacity = capacity;
    }
    *index = types->count;
    types->nodes[types->count++] = node;
    return true;
}

static bool append_type_input(TypeSyntax *node, size_t *capacity, TypeInput input) {
    if (node->input_count == *capacity) {
        if (*capacity > SIZE_MAX / sizeof input / 2) {
            fputs("too many inputs in a function type\n", stderr);
            return false;
        }
        size_t next = *capacity == 0 ? 2 : *capacity * 2;
        TypeInput *inputs = realloc(node->inputs, next * sizeof input);
        if (!inputs) {
            perror("realloc");
            return false;
        }
        node->inputs = inputs;
        *capacity = next;
    }
    node->inputs[node->input_count++] = input;
    return true;
}

static bool is_abi_word(const Source *source, Token token) {
    return token.kind == TOKEN_IDENTIFIER && spelling_equals(source, &token, "abi");
}

static bool at_with(const Parser *parser) {
    return parser->current.kind == TOKEN_IDENTIFIER &&
           spelling_equals(parser->lexer.source, &parser->current, "with");
}

typedef enum {
    TYPE_INDEPENDENT,
    TYPE_AFTER_ARROW
} TypePosition;

static bool parse_type_argument_list(Parser *parser, TypeArgument **args, size_t *count);

static bool parse_type(Parser *parser, TypePosition position,
                       const char *message, TypeSyntaxIndex *index);

static bool parse_type_inputs(Parser *parser, TypeSyntax *node,
                              size_t *capacity, bool contextual) {
    if (!expect_token(parser, TOKEN_LEFT_PAREN, "expected '(' in function type"))
        return false;

    if (contextual && parser->current.kind == TOKEN_RIGHT_PAREN)
        return declaration_error(parser->lexer.source, parser->current,
                                 "expected at least one contextual input");

    while (parser->current.kind != TOKEN_RIGHT_PAREN) {
        TypeInput input = {0};
        if (contextual) {
            if (!take_token(parser, TOKEN_IDENTIFIER, "expected a contextual name", &input.role) ||
                !expect_token(parser, TOKEN_COLON, "expected ':' after contextual name"))
                return false;
        }
        if (!parse_type(parser, TYPE_INDEPENDENT, "expected an input type", &input.type) ||
            !append_type_input(node, capacity, input)) return false;

        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
    }
    return take_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after input types", &node->last);
}

static bool parse_function_type(Parser *parser, TypePosition position, TypeSyntax *node) {
    const Source *source = parser->lexer.source;
    node->kind = TYPE_SYNTAX_FUNCTION;
    if (parser->current.kind == TOKEN_UNSAFE) {
        node->is_unsafe = true;
        if (!advance_token(parser)) return false;
    }
    if (is_abi_word(source, parser->current)) {
        Token abi;
        if (!advance_token(parser) ||
            !take_token(parser, TOKEN_STRING, "expected a quoted ABI name", &abi))
            return false;
        if (!spelling_equals(source, &abi, "\"c\""))
            return declaration_error(source, abi, "expected \"c\" in a function type");
        node->abi = ABI_C;
    }

    size_t capacity = 0;
    if (!expect_token(parser, TOKEN_FN, "expected 'fn' in function type") ||
        !parse_type_inputs(parser, node, &capacity, false)) return false;
    node->ordinary_count = node->input_count;

    if (!expect_token(parser, TOKEN_ARROW, "expected '->' after input types") ||
        !parse_type(parser, TYPE_AFTER_ARROW, "expected a result type", &node->child))
        return false;
    node->last = type_node(&parser->program->types, node->child)->last;

    if (!at_with(parser)) return true;
    // Both the returned function and the enclosing function could own this list.
    if (position == TYPE_AFTER_ARROW) {
        return declaration_error(source, parser->current,
            "ambiguous 'with': put parentheses around the returned function type, "
            "including 'with' if it belongs to that type");
    }
    return advance_token(parser) && parse_type_inputs(parser, node, &capacity, true);
}

static bool parse_parenthesised_type(Parser *parser, TypeSyntax *node) {
    if (!advance_token(parser)) return false;
    if (parser->current.kind == TOKEN_RIGHT_PAREN) {
        node->kind = TYPE_SYNTAX_UNIT;
        node->last = parser->current;
        return advance_token(parser);
    }

    TypeSyntaxIndex first;
    if (!parse_type(parser, TYPE_INDEPENDENT, "expected a type", &first)) return false;
    if (parser->current.kind != TOKEN_COMMA) {
        node->kind = TYPE_SYNTAX_GROUP;
        node->child = first;
        return take_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after type", &node->last);
    }

    node->kind = TYPE_SYNTAX_TUPLE;
    size_t capacity = 0;
    if (!append_tuple_element(&node->tuple, &capacity, first)) return false;
    while (parser->current.kind == TOKEN_COMMA) {
        if (!advance_token(parser)) return false;
        if (parser->current.kind == TOKEN_RIGHT_PAREN) break;
        TypeSyntaxIndex next;
        if (!parse_type(parser, TYPE_INDEPENDENT, "expected a tuple element type", &next) ||
            !append_tuple_element(&node->tuple, &capacity, next)) return false;
    }
    return take_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after tuple type", &node->last);
}

static bool parse_type(Parser *parser, TypePosition position,
                       const char *message, TypeSyntaxIndex *index) {
    Token first = parser->current;
    TypeSyntax node = {.first = first, .last = first};
    bool ok;
    if (first.kind == TOKEN_LEFT_PAREN) {
        ok = parse_parenthesised_type(parser, &node);
    } else if (first.kind == TOKEN_FN || first.kind == TOKEN_UNSAFE ||
               is_abi_word(parser->lexer.source, first)) {
        ok = parse_function_type(parser, position, &node);
    } else {
        node.kind = TYPE_SYNTAX_NAME;
        if (parser->impl_id && spelling_equals(parser->lexer.source, &first, "Self"))
            node.self_impl = parser->impl_id;
        ok = expect_token(parser, TOKEN_IDENTIFIER, message);
        while (ok && parser->current.kind == TOKEN_DOT && !at_expression_boundary(parser)) {
            TypeSyntaxIndex prefix;
            if (!append_type(&parser->program->types, node, &prefix)) return false;
            node.kind = TYPE_SYNTAX_QUALIFIED;
            node.child = prefix;
            ok = advance_token(parser) &&
                 take_token(parser, TOKEN_IDENTIFIER, "expected a type name after '.'", &node.last);
        }
        if (ok && parser->current.kind == TOKEN_LEFT_BRACKET && !at_expression_boundary(parser)) {
            TypeSyntaxIndex owner;
            if (!append_type(&parser->program->types, node, &owner)) return false;
            node = (TypeSyntax){.kind = TYPE_SYNTAX_APPLY, .first = first,
                                .last = node.last, .child = owner};
            ok = parse_type_argument_list(parser, &node.arguments, &node.argument_count);
        }
    }

    // Completed children belong to the collection even if the parent fails.
    if (ok && append_type(&parser->program->types, node, index)) return true;
    free(node.arguments);
    free(node.tuple.elements);
    free(node.inputs);
    return false;
}

// Child links are indices because growing the array can move all its nodes.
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

static bool parse_block(Parser *parser, Block *block);

// A block inside parentheses restores statement boundaries until its closing brace.
static bool parse_block_expression(Parser *parser, size_t *index) {
    Expression node = {
        .kind = EXPR_BLOCK,
        .token = parser->current,
    };

    if (node.token.kind == TOKEN_UNSAFE) {
        node.block.is_unsafe = true;
        if (!advance_token(parser)) return false;
    }

    bool saved = parser->ignore_line_breaks;
    parser->ignore_line_breaks = false;
    bool ok = parse_block(parser, &node.block);
    parser->ignore_line_breaks = saved;

    if (ok) {
        ok = append_expression(parser->expressions, node, index);
    }

    if (!ok) {
        free(node.block.statements);
    }

    return ok;
}

static bool parse_condition(Parser *parser, size_t *index, const char *message) {
    bool saved = parser->before_body;
    parser->before_body = true;
    bool ok = parse_expression(parser, PREC_LOWEST, index, message);
    parser->before_body = saved;
    return ok;
}

static bool parse_if(Parser *parser, size_t *index) {
    Expression node = {
        .kind = EXPR_IF,
        .token = parser->current,
    };

    if (!advance_token(parser)) {
        return false;
    }

    if (!parse_condition(parser, &node.condition_index, "expected a condition after 'if'")) {
        return false;
    }

    Token next = parser->current;
    if (next.kind != TOKEN_LEFT_BRACE) {
        fprintf(stderr, "%s:%zu:%zu: expected '{' after if condition\n",
                parser->lexer.source->path, next.line, next.column);
        return false;
    }

    if (!parse_block_expression(parser, &node.then_index)) {
        return false;
    }

    if (parser->current.kind == TOKEN_ELSE) {
        node.has_else = true;

        if (!advance_token(parser)) {
            return false;
        }

        Token branch = parser->current;
        if (branch.kind == TOKEN_IF) {
            if (!parse_if(parser, &node.else_index)) {
                return false;
            }
        } else if (branch.kind == TOKEN_LEFT_BRACE) {
            if (!parse_block_expression(parser, &node.else_index)) {
                return false;
            }
        } else {
            fprintf(stderr, "%s:%zu:%zu: expected '{' or 'if' after 'else'\n",
                    parser->lexer.source->path, branch.line, branch.column);
            return false;
        }
    }

    return append_expression(parser->expressions, node, index);
}

// A name followed by '=' labels either kind of argument. Look ahead on
// a copy so that an unlabelled name still begins the type or expression.
static bool parse_argument_label(Parser *parser, Token *label) {
    if (parser->current.kind != TOKEN_IDENTIFIER) return true;
    Lexer lookahead = parser->lexer;
    Token next;
    if (!next_token(&lookahead, &next)) return false;
    if (next.kind == TOKEN_COLON) {
        fprintf(stderr, "%s:%zu:%zu: use '=' instead of ':' after an argument name\n",
                parser->lexer.source->path, next.line, next.column);
        return false;
    }
    if (next.kind != TOKEN_ASSIGN) return true;
    *label = parser->current;
    return advance_token(parser) &&
           expect_token(parser, TOKEN_ASSIGN, "expected '=' after argument name");
}

static bool starts_inferred_literal(const Parser *parser) {
    if (parser->in_condition || parser->current.kind != TOKEN_DOT) return false;
    Lexer lookahead = parser->lexer;
    Token next;
    return next_token(&lookahead, &next) && next.kind == TOKEN_LEFT_BRACE;
}

static bool parse_argument(Parser *parser, Argument *argument) {
    if (!parse_argument_label(parser, &argument->label)) return false;
    argument->named = argument->label.length != 0;
    // Keep a leading-dot path separate from an expression like span.end.
    // Conditional imports already use .name for a different purpose.
    if (!parser->in_condition && parser->current.kind == TOKEN_DOT && !starts_inferred_literal(parser)) {
        Expression path = {.kind = EXPR_LEAF, .token = parser->current};
        if (!advance_token(parser)) return false;
        if (parser->current.kind != TOKEN_IDENTIFIER)
            return declaration_error(parser->lexer.source, parser->current, "expected a field after '.'");
        if (!parse_type(parser, TYPE_INDEPENDENT, "expected a field path", &path.target_type))
            return false;
        const TypeSyntax *part = type_node(&parser->program->types, path.target_type);
        if (part->kind != TYPE_SYNTAX_NAME && part->kind != TYPE_SYNTAX_QUALIFIED)
            return declaration_error(parser->lexer.source, path.token, "expected a field path");
        return append_expression(parser->expressions, path, &argument->value_index);
    }
    return parse_expression(parser, PREC_LOWEST, &argument->value_index,
                            "expected an argument expression");
}

static bool append_argument(Expression *node, size_t *capacity, Argument argument) {
    if (node->argument_count == *capacity) {
        if (*capacity > SIZE_MAX / sizeof(Argument) / 2) {
            fputs("too many arguments\n", stderr);
            return false;
        }
        *capacity = *capacity == 0 ? 8 : *capacity * 2;
        Argument *items = realloc(node->arguments, *capacity * sizeof(Argument));
        if (!items) {
            perror("realloc");
            return false;
        }
        node->arguments = items;
    }
    node->arguments[node->argument_count] = argument;
    node->argument_count++;
    return true;
}

static bool parse_arguments(Parser *parser, Expression *call, size_t *capacity) {
    if (!expect_token(parser, TOKEN_LEFT_PAREN, "expected '(' before arguments")) {
        return false;
    }

    while (parser->current.kind != TOKEN_RIGHT_PAREN) {
        Argument argument = {0};
        if (!parse_argument(parser, &argument)) return false;

        if (!append_argument(call, capacity, argument)) return false;

        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
    }

    return expect_token(parser, TOKEN_RIGHT_PAREN, "expected ',' or ')' after argument");
}

static bool is_name_expression(const Expression *node) {
    return node->kind == EXPR_MEMBER ||
           (node->kind == EXPR_LEAF && node->token.kind == TOKEN_IDENTIFIER);
}

// In choose[T] we declare T. In choose[i32] we supply a type for that slot.
// Both spellings append to the parameter's own list. Resolution waits
// for the module table, so a path can name an imported trait or alias.
static bool parse_bounds(Parser *parser, TypeParameter *parameter) {
    if (!expect_token(parser, TOKEN_COLON, "expected ':' before a trait bound")) return false;
    for (;;) {
        TypeSyntaxIndex path;
        if (!parse_type(parser, TYPE_INDEPENDENT, "expected a trait name", &path)) return false;
        if (parameter->bound_count == parameter->bound_capacity) {
            Bound *items = grow_type_array(parameter->bounds, &parameter->bound_capacity,
                                           sizeof *items);
            if (!items) return false;
            parameter->bounds = items;
        }
        parameter->bounds[parameter->bound_count++] = (Bound){.path = path};
        if (parser->current.kind != TOKEN_PLUS) return true;
        if (!advance_token(parser)) return false;
    }
}

static bool same_name(const Source *source, Token a, Token b);

static bool parse_where(Parser *parser, Function *fn) {
    const Source *source = parser->lexer.source;
    if (parser->current.kind != TOKEN_IDENTIFIER ||
        !spelling_equals(source, &parser->current, "where")) return true;
    do {
        Token name;
        if (!advance_token(parser) ||
            !take_token(parser, TOKEN_IDENTIFIER, "expected a type parameter after 'where'",
                        &name)) return false;
        size_t i = 0;
        while (i < fn->type_parameter_count &&
               !same_name(source, fn->type_parameters[i].name, name)) i++;
        if (i == fn->type_parameter_count)
            return declaration_error(source, name, "unknown type parameter in where clause");
        if (!parse_bounds(parser, &fn->type_parameters[i])) return false;
    } while (parser->current.kind == TOKEN_COMMA);
    return true;
}

// The declaration and reference own their lists, including partially parsed
// ones on failure. Only the type indices refer into the program's type nodes.
static bool parse_type_parameter_list(Parser *parser, TypeParameter **params, size_t *count) {
    if (!advance_token(parser)) return false;
    size_t capacity = 0;
    for (;;) {
        TypeParameter parameter = {.default_type = NO_TYPE_SYNTAX};
        if (!take_token(parser, TOKEN_IDENTIFIER, "expected a type parameter name",
                        &parameter.name)) return false;
        if (*count == capacity) {
            TypeParameter *items = grow_type_array(*params, &capacity, sizeof *items);
            if (!items) return false;
            *params = items;
        }
        (*params)[(*count)++] = parameter;
        TypeParameter *slot = &(*params)[(*count) - 1];
        if (parser->current.kind == TOKEN_COLON && !parse_bounds(parser, slot)) return false;
        if (parser->current.kind == TOKEN_ASSIGN) {
            if (!advance_token(parser) ||
                !parse_type(parser, TYPE_INDEPENDENT, "expected a default type",
                            &slot->default_type)) return false;
        }
        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
        if (parser->current.kind == TOKEN_RIGHT_BRACKET) break;
    }
    return expect_token(parser, TOKEN_RIGHT_BRACKET, "expected ',' or ']' after type parameter");
}

static bool parse_type_parameters(Parser *parser, Function *function) {
    if (function->is_anonymous)
        return declaration_error(parser->lexer.source, parser->current,
                                 "anonymous functions cannot declare type parameters");
    return parse_type_parameter_list(parser, &function->type_parameters,
                                     &function->type_parameter_count);
}

static bool parse_type_argument_list(Parser *parser, TypeArgument **args, size_t *count) {
    if (!advance_token(parser)) return false;
    size_t capacity = 0;
    for (;;) {
        TypeArgument argument = {0};
        if (!parse_argument_label(parser, &argument.label) ||
            !parse_type(parser, TYPE_INDEPENDENT, "expected a type argument",
                        &argument.type)) return false;
        if (*count == capacity) {
            TypeArgument *items = grow_type_array(*args, &capacity, sizeof *items);
            if (!items) return false;
            *args = items;
        }
        (*args)[(*count)++] = argument;
        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
        if (parser->current.kind == TOKEN_RIGHT_BRACKET) break;
    }
    return expect_token(parser, TOKEN_RIGHT_BRACKET, "expected ',' or ']' after type argument");
}

static bool parse_type_arguments(Parser *parser, Expression *name) {
    if (parser->in_condition)
        return declaration_error(parser->lexer.source, parser->current,
                                 "type arguments are unavailable in import conditions");
    if (!is_name_expression(name) || name->type_argument_count)
        return declaration_error(parser->lexer.source, parser->current,
                                 "expected a name without type arguments before '['");
    return parse_type_argument_list(parser, &name->type_arguments, &name->type_argument_count);
}

static bool parse_call(Parser *parser, size_t callee, size_t *index) {
    const Expression *left = &parser->expressions->nodes[callee];
    // Copy the diagnostic token before parsing arguments can move the array.
    Expression call = {
        .kind = EXPR_CALL,
        .token = is_name_expression(left) ? left->token : parser->current,
        .callee_index = callee,
    };
    bool saved = parser->ignore_line_breaks;
    parser->ignore_line_breaks = true;
    size_t capacity = 0;
    bool ok = parse_arguments(parser, &call, &capacity);
    parser->ignore_line_breaks = saved;
    call.ordinary_argument_count = call.argument_count;

    // A completed call may end the statement before a new with block.
    if (ok && !parser->in_condition && !at_expression_boundary(parser) && at_with(parser)) {
        Token token = parser->current;
        parser->ignore_line_breaks = true;
        ok = advance_token(parser) && parse_arguments(parser, &call, &capacity);
        parser->ignore_line_breaks = saved;
        if (ok && call.argument_count == call.ordinary_argument_count) {
            fprintf(stderr, "%s:%zu:%zu: expected at least one contextual argument\n",
                    parser->lexer.source->path, token.line, token.column);
            ok = false;
        }
    }

    if (ok) ok = append_expression(parser->expressions, call, index);
    if (!ok) free(call.arguments);
    return ok;
}

static bool parse_provider_block(Parser *parser, size_t *index);

static bool starts_provider(TokenKind kind) {
    return kind == TOKEN_LET || kind == TOKEN_VAR || kind == TOKEN_CONST;
}

static bool parse_anonymous_function(Parser *parser, size_t *index);

static bool parse_parenthesised_expression(Parser *parser, size_t *index, bool pattern);

// Patterns share the tuple punctuation, but only names may appear at the leaves.
static bool parse_element(Parser *parser, size_t *index, bool pattern, const char *message) {
    if (!pattern) return parse_expression(parser, PREC_LOWEST, index, message);
    if (parser->current.kind == TOKEN_LEFT_PAREN)
        return parse_parenthesised_expression(parser, index, true);
    Expression leaf = {.kind = EXPR_LEAF};
    return take_token(parser, TOKEN_IDENTIFIER, "expected a name or tuple pattern", &leaf.token)
        && append_expression(parser->expressions, leaf, index);
}

static bool parse_parenthesised_expression(Parser *parser, size_t *index, bool pattern) {
    Token open = parser->current;
    if (!advance_token(parser)) return false;
    if (parser->current.kind == TOKEN_RIGHT_PAREN) {
        Expression unit = {.kind = EXPR_UNIT, .token = open};
        return advance_token(parser) && append_expression(parser->expressions, unit, index);
    }

    size_t first;
    if (!parse_element(parser, &first, pattern, "expected an expression after '('"))
        return false;
    if (parser->current.kind != TOKEN_COMMA) {
        *index = first;
        return expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after expression");
    }

    Expression node = {.kind = EXPR_TUPLE, .token = open};
    size_t capacity = 0;
    bool ok = append_tuple_element(&node.tuple, &capacity, first);
    while (ok && parser->current.kind == TOKEN_COMMA) {
        ok = advance_token(parser);
        if (!ok || parser->current.kind == TOKEN_RIGHT_PAREN) break;
        size_t next;
        ok = parse_element(parser, &next, pattern, "expected a tuple element")
          && append_tuple_element(&node.tuple, &capacity, next);
    }

    if (ok && expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after tuple") &&
        append_expression(parser->expressions, node, index)) return true;
    free(node.tuple.elements);
    return false;
}

static bool parse_primary(Parser *parser, size_t *index, const char *expected) {
    const Source *source = parser->lexer.source;
    Token token = parser->current;
    if (token.kind == TOKEN_FN) return parse_anonymous_function(parser, index);

    // Preserve unsafe blocks and ordinary uses of the identifier abi.
    if (token.kind == TOKEN_UNSAFE || is_abi_word(source, token)) {
        Lexer lookahead = parser->lexer;
        Token next;
        if (!next_token(&lookahead, &next)) return false;
        if (token.kind == TOKEN_UNSAFE) {
            if (next.kind == TOKEN_FN || is_abi_word(source, next))
                return parse_anonymous_function(parser, index);
        } else if (next.kind == TOKEN_STRING) {
            return parse_anonymous_function(parser, index);
        }
    }

    // Keep with(6) available as an ordinary function call.
    if (!parser->in_condition && at_with(parser)) {
        Lexer lookahead = parser->lexer;
        Token next;
        if (!next_token(&lookahead, &next)) return false;
        if (next.kind == TOKEN_LEFT_PAREN) {
            if (!next_token(&lookahead, &next)) return false;
            if (starts_provider(next.kind)) return parse_provider_block(parser, index);
        }
    }
    if (parser->in_condition && token.kind == TOKEN_DOT) {
        Token key;
        if (!advance_token(parser) ||
            !take_token(parser, TOKEN_IDENTIFIER, "expected a name after '.'", &key)) {
            return false;
        }
        // Keep the identifier's span and mark it as a symbolic value.
        key.kind = TOKEN_DOT;
        Expression leaf = {.kind = EXPR_LEAF, .token = key};
        return append_expression(parser->expressions, leaf, index);
    }
    switch (token.kind) {
    case TOKEN_IF:
        return parse_if(parser, index);
    case TOKEN_INTEGER:
    case TOKEN_TRUE:
    case TOKEN_FALSE:
    case TOKEN_IDENTIFIER: {
        if (!advance_token(parser)) return false;
        Expression leaf = {.kind = EXPR_LEAF, .token = token};
        return append_expression(parser->expressions, leaf, index);
    }

    case TOKEN_LEFT_PAREN: {
        bool saved = parser->ignore_line_breaks;
        parser->ignore_line_breaks = true;

        bool ok = parse_parenthesised_expression(parser, index, false);
        parser->ignore_line_breaks = saved;
        return ok;
    }

    case TOKEN_UNSAFE:
    case TOKEN_LEFT_BRACE:
        return parse_block_expression(parser, index);

    default:
        fprintf(stderr, "%s:%zu:%zu: %s\n", parser->lexer.source->path,
                token.line, token.column, expected);
        return false;
    }
}

// A position has one decimal spelling. It is never a typed integer expression.
static bool read_tuple_position(const Source *source, Token token, size_t *position) {
    const unsigned char *digits = source->bytes + token.start;
    size_t value = 0;
    for (size_t i = 0; i < token.length; i++) {
        if (!is_ascii_digit(digits[i]))
            return declaration_error(source, token, "tuple position must contain only decimal digits");
        size_t digit = digits[i] - '0';
        if (value > (SIZE_MAX - digit) / 10)
            return declaration_error(source, token, "tuple position is too large");
        value = value * 10 + digit;
    }
    if (token.length > 1 && digits[0] == '0')
        return declaration_error(source, token, "tuple position cannot have a leading zero");
    *position = value;
    return true;
}

static bool parse_member(Parser *parser, size_t base, size_t *index) {
    if (!advance_token(parser)) return false;
    Token token = parser->current;
    Expression member = {.kind = EXPR_MEMBER, .token = token, .base_index = base};
    if (token.kind == TOKEN_INTEGER) {
        member.kind = EXPR_PROJECT;
        if (!read_tuple_position(parser->lexer.source, token, &member.position)) return false;
    } else if (token.kind != TOKEN_IDENTIFIER) {
        return declaration_error(parser->lexer.source, token,
                                 "expected a member name or tuple position after '.'");
    }
    return advance_token(parser) && append_expression(parser->expressions, member, index);
}

// A shorthand label has two roles. Keep its spelling for the field and
// give its value a separate name expression in the caller's scope.
static bool parse_fields(Parser *parser, Expression *literal) {
    size_t capacity = 0;
    if (!advance_token(parser)) return false;
    while (parser->current.kind != TOKEN_RIGHT_BRACE) {
        Argument field = {.named = true};
        if (!take_token(parser, TOKEN_IDENTIFIER, "expected a field name", &field.label))
            return false;
        if (parser->current.kind == TOKEN_ASSIGN) {
            if (!advance_token(parser) ||
                !parse_expression(parser, PREC_LOWEST, &field.value_index,
                                  "expected a field value after '='")) return false;
        } else if (parser->current.kind == TOKEN_COMMA || parser->current.kind == TOKEN_RIGHT_BRACE) {
            Expression name = {.kind = EXPR_LEAF, .token = field.label};
            if (!append_expression(parser->expressions, name, &field.value_index)) return false;
        } else {
            return declaration_error(parser->lexer.source, parser->current,
                                     "expected '=', ',' or '}' after field name");
        }
        if (!append_argument(literal, &capacity, field)) return false;
        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
    }
    return expect_token(parser, TOKEN_RIGHT_BRACE, "expected ',' or '}' after field value");
}

static bool parse_structure_literal(Parser *parser, size_t path, size_t *index) {
    Expression literal = {.kind = EXPR_STRUCT, .base_index = path,
                          .token = path == SIZE_MAX ? parser->current
                                                     : parser->expressions->nodes[path].token};
    if (path == SIZE_MAX && !advance_token(parser)) return false;
    bool saved = parser->ignore_line_breaks;
    parser->ignore_line_breaks = true;
    bool ok = parse_fields(parser, &literal);
    parser->ignore_line_breaks = saved;
    if (ok) ok = append_expression(parser->expressions, literal, index);
    if (!ok) free(literal.arguments);
    return ok;
}

static bool parse_postfix_chain(Parser *parser, size_t *index, const char *expected,
                                bool before_body) {
    bool path = parser->current.kind == TOKEN_IDENTIFIER;
    if (starts_inferred_literal(parser)) {
        if (!parse_structure_literal(parser, SIZE_MAX, index)) return false;
    } else if (!parse_primary(parser, index, expected)) return false;
    path = path && parser->expressions->nodes[*index].kind == EXPR_LEAF;

    // A leading dot continues a chain. A new line starting with '(' does not.
    while (!at_expression_boundary(parser) || parser->current.kind == TOKEN_DOT) {
        size_t left = *index;
        switch (parser->current.kind) {
        case TOKEN_DOT:
            if (!parse_member(parser, left, index)) return false;
            if (parser->expressions->nodes[*index].kind != EXPR_MEMBER) path = false;
            break;
        case TOKEN_LEFT_BRACKET: {
            // Parsing types can grow TypeNodes but never the expression array.
            bool saved = parser->ignore_line_breaks;
            parser->ignore_line_breaks = true;
            bool ok = parse_type_arguments(parser, &parser->expressions->nodes[left]);
            parser->ignore_line_breaks = saved;
            if (!ok) return false;
            break;
        }
        case TOKEN_LEFT_PAREN:
            if (!parse_call(parser, left, index)) return false;
            path = false;
            break;
        case TOKEN_LEFT_BRACE:
            if (!path || before_body || parser->in_condition) return true;
            if (!parse_structure_literal(parser, left, index)) return false;
            path = false;
            break;
        default:
            return true;
        }
    }
    return true;
}

// The restriction belongs to this chain. Parentheses, arguments and
// blocks parsed inside it get their own expression context.
static bool parse_postfix(Parser *parser, size_t *index, const char *expected) {
    bool before_body = parser->before_body;
    parser->before_body = false;
    bool ok = parse_postfix_chain(parser, index, expected, before_body);
    parser->before_body = before_body;
    return ok;
}

static bool parse_prefix(Parser *parser, size_t *index, const char *expected) {
    Token token = parser->current;
    switch (token.kind) {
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

    default:
        return parse_postfix(parser, index, expected);
    }
}

static bool parse_cast(Parser *parser, size_t *index, const char *expected) {
    size_t operand;
    if (!parse_prefix(parser, &operand, expected)) {
        return false;
    }

    while (!at_expression_boundary(parser) &&
        parser->current.kind == TOKEN_AS) {
        Token keyword = parser->current;
        if (!advance_token(parser)) {
            return false;
        }

        TypeSyntaxIndex type;
        if (!parse_type(parser, TYPE_INDEPENDENT, "expected a type after 'as'", &type)) {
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

// Consume operators at or above the requested precedence. Raising the
// minimum on the right leaves the next equal-precedence operator for this
// loop, so a - b - c groups as (a - b) - c.
static bool parse_expression(Parser *parser, int minimum, size_t *index,
                             const char *expected) {
    size_t left;
    if (!parse_cast(parser, &left, expected)) {
        return false;
    }

    while (!at_expression_boundary(parser)) {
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
            !at_expression_boundary(parser) &&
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

static bool append_statement(Block *block, Statement statement) {
    if (block->count == block->capacity) {
        if (block->capacity > SIZE_MAX / sizeof statement / 2) {
            fputs("block is too large\n", stderr);
            return false;
        }

        size_t capacity = block->capacity == 0 ? 8 : block->capacity * 2;
        Statement *statements = realloc(block->statements,
                                        capacity * sizeof statement);

        if (statements == NULL) {
            perror("realloc");
            return false;
        }

        block->statements = statements;
        block->capacity = capacity;
    }

    block->statements[block->count] = statement;
    block->count++;
    return true;
}

static bool parse_declaration(Parser *parser, Statement *statement, bool allow_pattern) {
    statement->kind = STMT_DECLARATION;
    statement->keyword = parser->current;

    if (!advance_token(parser)) {
        return false;
    }

    if (allow_pattern && parser->current.kind == TOKEN_LEFT_PAREN) {
        if (!parse_parenthesised_expression(parser, &statement->target_index, true)) return false;
        const Expression *target = &parser->expressions->nodes[statement->target_index];
        statement->has_pattern = target->kind != EXPR_LEAF;
        statement->name = target->token; // A grouped name is still a single binding.
    } else if (!take_token(parser, TOKEN_IDENTIFIER, "expected a name", &statement->name)) {
        return false;
    }

    if (parser->current.kind == TOKEN_COLON) {
        statement->has_type = true;

        if (!advance_token(parser)) {
            return false;
        }

        if (!parse_type(parser, TYPE_INDEPENDENT, "expected a type after ':'", &statement->type)) {
            return false;
        }
    }

    return expect_token(parser, TOKEN_ASSIGN, "expected '=' in declaration")
        && parse_expression(parser, PREC_LOWEST, &statement->value_index,
                            "expected an initial value after '='");
}

// Store the providers and body in one block, in declaration order.
static bool parse_providers(Parser *parser, Block *block) {
    if (!advance_token(parser) ||
        !expect_token(parser, TOKEN_LEFT_PAREN, "expected '(' after 'with'")) return false;

    for (;;) {
        if (!starts_provider(parser->current.kind)) {
            Token at = parser->current;
            fprintf(stderr, "%s:%zu:%zu: expected 'let', 'var' or 'const' for a provider\n",
                    parser->lexer.source->path, at.line, at.column);
            return false;
        }
        Statement provider = {.is_contextual = true};
        if (!parse_declaration(parser, &provider, false) || !append_statement(block, provider)) {
            return false;
        }
        block->provider_count++;
        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
        if (parser->current.kind == TOKEN_RIGHT_PAREN) break;
    }
    return expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after providers");
}

static bool parse_provider_block(Parser *parser, size_t *index) {
    Expression node = {.kind = EXPR_BLOCK, .token = parser->current};
    bool saved = parser->ignore_line_breaks;
    parser->ignore_line_breaks = true;
    bool ok = parse_providers(parser, &node.block);
    parser->ignore_line_breaks = false;
    if (ok) ok = parse_block(parser, &node.block);
    parser->ignore_line_breaks = saved;
    if (ok) ok = append_expression(parser->expressions, node, index);
    if (!ok) free(node.block.statements);
    return ok;
}

static bool is_assignment_operator(TokenKind kind) {
    switch (kind) {
    case TOKEN_ASSIGN:
    case TOKEN_PLUS_ASSIGN:
    case TOKEN_MINUS_ASSIGN:
    case TOKEN_STAR_ASSIGN:
    case TOKEN_SLASH_ASSIGN:
    case TOKEN_PERCENT_ASSIGN:
    case TOKEN_BIT_AND_ASSIGN:
    case TOKEN_BIT_OR_ASSIGN:
    case TOKEN_BIT_XOR_ASSIGN:
    case TOKEN_SHIFT_LEFT_ASSIGN:
    case TOKEN_SHIFT_RIGHT_ASSIGN:
        return true;

    default:
        return false;
    }
}

// A closing brace takes priority over a line break. The last expression
// supplies the block result even when the brace is on the following line.
// We already parsed the left side as an expression. Only now do we know
// that its parentheses describe destinations.
static bool assignment_pattern(const Parser *parser, size_t index) {
    const Expression *node = &parser->expressions->nodes[index];
    if (node->kind == EXPR_UNIT) return true;
    if (node->kind == EXPR_LEAF && node->token.kind == TOKEN_IDENTIFIER) return true;
    if (node->kind != EXPR_TUPLE) {
        const char *message = node->kind == EXPR_PROJECT || node->kind == EXPR_MEMBER
            ? "cannot assign to a field in a pattern. Assign the whole tuple instead"
            : "expected a name, '_' or nested pattern in assignment";
        return declaration_error(parser->lexer.source, node->token, message);
    }
    for (size_t i = 0; i < node->tuple.count; i++)
        if (!assignment_pattern(parser, node->tuple.elements[i])) return false;
    return true;
}

static bool parse_expression_entry(Parser *parser, Statement *statement) {
    Token start = parser->current;
    size_t expression_index;

    if (!parse_expression(parser, PREC_LOWEST, &expression_index,
                          "expected a statement or expression")) {
        return false;
    }

    Token next = parser->current;

    if (next.kind == TOKEN_SEMICOLON || next.kind == TOKEN_RIGHT_BRACE) {
        if (next.kind == TOKEN_SEMICOLON) {
            statement->kind = STMT_DISCARD;
        } else {
            statement->kind = STMT_RESULT;
        }

        statement->value_index = expression_index;
        return true;
    }

    if (next.kind == TOKEN_EOF) {
        fprintf(stderr, "%s:%zu:%zu: expected '}' after block\n",
                parser->lexer.source->path, next.line, next.column);
        return false;
    }

    if (at_expression_boundary(parser)) {
        if (is_assignment_operator(next.kind)) {
            fprintf(stderr,
                    "%s:%zu:%zu: put the assignment operator on the same line as its target\n",
                    parser->lexer.source->path, next.line, next.column);
            return false;
        }

        statement->kind = STMT_EXPRESSION;
        statement->value_index = expression_index;
        return true;
    }

    if (!is_assignment_operator(next.kind)) {
        fprintf(stderr,
                "%s:%zu:%zu: expected a newline, ';' or '}' after expression\n",
                parser->lexer.source->path, next.line, next.column);
        return false;
    }

    const Expression *target = &parser->expressions->nodes[expression_index];

    if (target->kind == EXPR_TUPLE || target->kind == EXPR_UNIT) {
        if (next.kind != TOKEN_ASSIGN)
            return declaration_error(parser->lexer.source, next,
                                     "an assignment pattern requires '='");
        if (!assignment_pattern(parser, expression_index)) return false;
        statement->has_pattern = true;
    } else {
        // A field assignment still needs a binding at the root.
        while (target->kind == EXPR_PROJECT || target->kind == EXPR_MEMBER)
            target = &parser->expressions->nodes[target->base_index];
        if (!is_name_expression(target)) {
            fprintf(stderr,
                    "%s:%zu:%zu: expected a name or a field of a binding on the left of an assignment\n",
                    parser->lexer.source->path, start.line, start.column);
            return false;
        }
    }

    statement->kind = STMT_ASSIGNMENT;
    statement->target_index = expression_index;
    statement->assignment_operator = next;

    return advance_token(parser)
        && parse_expression(parser, PREC_LOWEST, &statement->value_index,
                            "expected a value after assignment operator");
}

static bool parse_while(Parser *parser, Statement *statement) {
    statement->kind = STMT_WHILE;
    statement->keyword = parser->current;

    if (!advance_token(parser)) {
        return false;
    }

    if (!parse_condition(parser, &statement->condition_index, "expected a condition after 'while'")) {
        return false;
    }

    Token next = parser->current;
    if (next.kind != TOKEN_LEFT_BRACE) {
        fprintf(stderr, "%s:%zu:%zu: expected '{' after while condition\n",
                parser->lexer.source->path, next.line, next.column);
        return false;
    }

    return parse_block_expression(parser, &statement->body_index);
}

static bool parse_statement(Parser *parser, Statement *statement) {
    Token token = parser->current;

    switch (token.kind) {
    case TOKEN_CONST:
    case TOKEN_LET:
    case TOKEN_VAR:
        return parse_declaration(parser, statement, true);
    case TOKEN_ELSE:
        fprintf(stderr, "%s:%zu:%zu: 'else' has no matching 'if' here\n",
                parser->lexer.source->path, token.line, token.column);
        return false;
    case TOKEN_WHILE:
        return parse_while(parser, statement);
    case TOKEN_BREAK:
        statement->kind = STMT_BREAK;
        statement->keyword = token;
        return advance_token(parser);

    case TOKEN_CONTINUE:
        statement->kind = STMT_CONTINUE;
        statement->keyword = token;
        return advance_token(parser);
    case TOKEN_RETURN:
        statement->kind = STMT_RETURN;
        statement->keyword = token;

        return advance_token(parser)
            && parse_expression(parser, PREC_LOWEST,
                                &statement->value_index,
                                "expected an expression after 'return'");

    default:
        return parse_expression_entry(parser, statement);
    }
}

static bool parse_block(Parser *parser, Block *block) {
    const char *message = "expected '{' before function body";
    if (block->is_unsafe) message = "expected '{' after 'unsafe'";
    if (block->provider_count) message = "expected '{' after providers";
    if (!expect_token(parser, TOKEN_LEFT_BRACE, message)) return false;

    while (parser->current.kind != TOKEN_RIGHT_BRACE &&
           parser->current.kind != TOKEN_EOF) {

        if (parser->current.kind == TOKEN_SEMICOLON) {
            if (!advance_token(parser)) {
                return false;
            }
            continue;
        }

        Statement statement = {0};

        if (!parse_statement(parser, &statement)) {
            return false;
        }

        if (!append_statement(block, statement)) {
            return false;
        }

        Token next = parser->current;

        if (!parser->line_break_before &&
            next.kind != TOKEN_SEMICOLON &&
            next.kind != TOKEN_RIGHT_BRACE &&
            next.kind != TOKEN_EOF) {
            fprintf(stderr,
                    "%s:%zu:%zu: expected a newline or ';' between statements\n",
                    parser->lexer.source->path, next.line, next.column);
            return false;
        }
    }

    return expect_token(parser, TOKEN_RIGHT_BRACE,
                        "expected '}' after block");
}

static bool append_parameter(Function *function, Parameter parameter) {
    if (function->parameter_count == function->parameter_capacity) {
        size_t capacity = function->parameter_capacity;
        if (capacity > SIZE_MAX / sizeof(Parameter) / 2) {
            fputs("too many parameters\n", stderr);
            return false;
        }

        capacity = capacity == 0 ? 8 : capacity * 2;
        Parameter *parameters = realloc(function->parameters, capacity * sizeof(Parameter));
        if (parameters == NULL) {
            perror("realloc");
            return false;
        }
        function->parameters = parameters;
        function->parameter_capacity = capacity;
    }

    function->parameters[function->parameter_count] = parameter;
    function->parameter_count++;
    return true;
}

static bool parse_parameter(Parser *parser, Function *function, bool ordinary) {
    Parameter parameter = {0};
    if (parser->current.kind == TOKEN_VAR) {
        parameter.is_mutable = true;
        if (!advance_token(parser)) return false;
    }

    if (!take_token(parser, TOKEN_IDENTIFIER, "expected a parameter name", &parameter.name))
        return false;

    bool receiver = (function->impl_id || function->is_requirement) && !function->is_anonymous &&
                    spelling_equals(parser->lexer.source, &parameter.name, "self");
    if (receiver) {
        if (!ordinary || function->parameter_count != 0)
            return declaration_error(parser->lexer.source, parameter.name,
                                     "self must be the first ordinary parameter");
        function->is_method = true;
    }
    if ((receiver || function->is_anonymous) && parser->current.kind != TOKEN_COLON) {
        parameter.type = NO_TYPE_SYNTAX;
    } else if (!expect_token(parser, TOKEN_COLON, "expected ':' after parameter name") ||
               !parse_type(parser, TYPE_INDEPENDENT, "expected a parameter type", &parameter.type)) {
        return false;
    }

    if (parser->current.kind == TOKEN_ASSIGN) {
        if (receiver)
            return declaration_error(parser->lexer.source, parser->current,
                                     "self cannot have a default");
        if (function->is_anonymous)
            return declaration_error(parser->lexer.source, parser->current,
                                     "anonymous functions cannot declare parameter defaults");
        parameter.has_default = true;
        if (!advance_token(parser) ||
            !parse_expression(parser, PREC_LOWEST, &parameter.default_index,
                              "expected a default expression")) {
            return false;
        }
    }

    return append_parameter(function, parameter);
}

static bool parse_parameters(Parser *parser, Function *function, bool ordinary) {
    Token *ellipsis = ordinary && !function->is_anonymous ? &function->ellipsis : NULL;
    if (!expect_token(parser, TOKEN_LEFT_PAREN, "expected '(' before parameters")) {
        return false;
    }

    if (ordinary && function->implementation == IMPL_INTRINSIC &&
        parser->current.kind == TOKEN_DOT) {
        if (!advance_token(parser)) return false;
        if (parser->current.kind != TOKEN_IDENTIFIER ||
            !spelling_equals(parser->lexer.source, &parser->current, "path"))
            return declaration_error(parser->lexer.source, parser->current, "expected '.path'");
        function->takes_path = true;
        return advance_token(parser) &&
               expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after '.path'");
    }

    bool saved = parser->ignore_line_breaks;
    parser->ignore_line_breaks = true;

    while (parser->current.kind != TOKEN_RIGHT_PAREN) {
        if (ellipsis && parser->current.kind == TOKEN_ELLIPSIS) {
            *ellipsis = parser->current;
            if (!advance_token(parser)) return false;
            if (parser->current.kind == TOKEN_COMMA && !advance_token(parser)) return false;
            parser->ignore_line_breaks = saved;
            return expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after '...'");
        }

        if (!parse_parameter(parser, function, ordinary)) return false;
        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
    }

    parser->ignore_line_breaks = saved;
    return expect_token(parser, TOKEN_RIGHT_PAREN, "expected ',' or ')' after parameter");
}

static bool parse_context_parameters(Parser *parser, Function *function) {
    function->ordinary_parameter_count = function->parameter_count;
    if (!at_with(parser)) return true;

    Token token = parser->current;
    if (!advance_token(parser) || !parse_parameters(parser, function, false)) return false;
    if (function->parameter_count == function->ordinary_parameter_count) {
        fprintf(stderr, "%s:%zu:%zu: expected at least one contextual parameter\n",
                parser->lexer.source->path, token.line, token.column);
        return false;
    }
    return true;
}

static bool parse_members(Parser *parser, Import *item) {
    if (!advance_token(parser)) return false; // Consume '{'.

    for (;;) {
        ImportMember member;
        if (!take_token(parser, TOKEN_IDENTIFIER,
                        "expected an imported name", &member.name)) return false;
        member.local = member.name;
        if (parser->current.kind == TOKEN_AS) {
            if (!advance_token(parser) ||
                !take_token(parser, TOKEN_IDENTIFIER,
                            "expected a local name after 'as'", &member.local)) return false;
        }
        if (!append_member(item, member)) return false;

        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
        if (parser->current.kind == TOKEN_RIGHT_BRACE) break;
    }
    return expect_token(parser, TOKEN_RIGHT_BRACE, "expected ',' or '}' after imported name");
}

static bool parse_import(Parser *parser, Import *item) {
    item->is_public = parser->current.kind == TOKEN_PUB;
    if (item->is_public && !advance_token(parser)) return false;

    if (!expect_token(parser, TOKEN_IMPORT, "expected 'import'") ||
        !take_token(parser, TOKEN_STRING, "expected a quoted import path",
                    &item->path)) return false;

    if (item->path.length == 2) {
        fprintf(stderr, "%s:%zu:%zu: empty import path\n",
                parser->lexer.source->path, item->path.line, item->path.column);
        return false;
    }

    item->kind = IMPORT_NAMESPACE;
    switch (parser->current.kind) {
    case TOKEN_AS:
        return advance_token(parser) &&
               take_token(parser, TOKEN_IDENTIFIER,
                          "expected a namespace after 'as'", &item->alias);
    case TOKEN_STAR:
        item->kind = IMPORT_ALL;
        return advance_token(parser);
    case TOKEN_LEFT_BRACE:
        item->kind = IMPORT_SELECTED;
        return parse_members(parser, item);
    default:
        return true;
    }
}

static bool evaluate_condition(Compilation *c, Parser *parser,
                               bool active, bool *result);

static bool parse_import_header(Compilation *c, Parser *parser,
                                Module *module, bool active);

static bool parse_import_block(Compilation *c, Parser *parser,
                               Module *module, bool active) {
    return expect_token(parser, TOKEN_LEFT_BRACE, "expected '{' to open import block")
        && parse_import_header(c, parser, module, active)
        && expect_token(parser, TOKEN_RIGHT_BRACE, "expected an import, 'if' or '}'");
}

static bool parse_conditional_import(Compilation *c, Parser *parser,
                                     Module *module, bool active) {
    bool selected;
    if (!expect_token(parser, TOKEN_IF, "expected 'if'") ||
        !evaluate_condition(c, parser, active, &selected)) return false;

    if (!parse_import_block(c, parser, module, active && selected)) return false;
    if (parser->current.kind != TOKEN_ELSE) return true;
    if (!advance_token(parser)) return false;

    bool remaining = active && !selected;
    if (parser->current.kind == TOKEN_IF) {
        return parse_conditional_import(c, parser, module, remaining);
    }
    return parse_import_block(c, parser, module, remaining);
}

static bool parse_import_header(Compilation *c, Parser *parser,
                                Module *module, bool active) {
    for (;;) {
        if (parser->current.kind == TOKEN_IF) {
            if (!parse_conditional_import(c, parser, module, active)) return false;
            continue;
        }
        if (parser->current.kind == TOKEN_PUB) {
            Lexer lookahead = parser->lexer;
            Token next;
            if (!next_token(&lookahead, &next)) return false;
            if (next.kind != TOKEN_IMPORT) return true;
        } else if (parser->current.kind != TOKEN_IMPORT) {
            return true;
        }

        if (active) {
            Import *item = begin_import(module);
            if (!item || !parse_import(parser, item)) return false;
        } else {
            // A selector list may allocate memory even on a syntax error.
            Import ignored = {0};
            bool ok = parse_import(parser, &ignored);
            free(ignored.members);
            if (!ok) return false;
        }
    }
}

// Both a quoted module name and an option value supply a bounded range.
static bool valid_module_name(const unsigned char *name, size_t length) {
    size_t i = 0;
    for (;;) {
        if (i == length || !is_word_start(name[i])) return false;
        i++;
        while (i < length && is_word_continue(name[i])) i++;
        if (i == length) return true;
        if (name[i] != '.') return false;
        i++;
    }
}

static bool is_external_ava(const Function *fn) {
    return fn->implementation == IMPL_EXTERNAL && fn->abi == ABI_AVA;
}

static bool parse_function_prefix(Parser *parser, Function *function) {
    const Source *source = parser->lexer.source;

    Token first = parser->current;
    if (first.kind == TOKEN_IMPORT) {
        fprintf(stderr, "%s:%zu:%zu: imports must precede declarations\n",
                source->path, first.line, first.column);
        return false;
    }

    if (first.kind == TOKEN_UNSAFE) {
        function->is_unsafe = true;
        if (!advance_token(parser)) return false;
        first = parser->current;
    }

    bool imports = first.kind == TOKEN_IDENTIFIER &&
                   spelling_equals(source, &first, "extern");
    bool exports = first.kind == TOKEN_IDENTIFIER &&
                   spelling_equals(source, &first, "export");
    bool specifies_abi = is_abi_word(source, first);

    if (imports || exports || specifies_abi) {
        if (imports && !function->is_unsafe) {
            fprintf(stderr, "%s:%zu:%zu: expected 'unsafe' before 'extern'\n",
                    source->path, first.line, first.column);
            return false;
        }
        if (!advance_token(parser) ||
            !take_token(parser, TOKEN_STRING, "expected a quoted ABI name",
                        &function->abi_name)) return false;

        Token abi = function->abi_name;
        if (imports && spelling_equals(source, &abi, "\"ava\"")) {
            function->implementation = IMPL_EXTERNAL;
            function->abi = ABI_AVA;
        } else if (spelling_equals(source, &abi, "\"c\"")) {
            function->implementation = imports ? IMPL_EXTERNAL : IMPL_SOURCE;
            function->abi = ABI_C;
            function->requests_c_export = exports;
        } else {
            if (specifies_abi)
                return declaration_error(source, abi, "expected \"c\" after 'abi'");
            fprintf(stderr, "%s:%zu:%zu: unsupported ABI for %s\n",
                    source->path, abi.line, abi.column, imports ? "extern" : "export");
            return false;
        }
    } else if (first.kind == TOKEN_IDENTIFIER &&
               (spelling_equals(source, &first, "builtin") ||
                spelling_equals(source, &first, "intrinsic"))) {
        function->implementation = IMPL_INTRINSIC;
        if (!advance_token(parser) ||
            !take_token(parser, TOKEN_STRING, "expected a quoted intrinsic name",
                        &function->intrinsic_name)) return false;

        Token name = function->intrinsic_name;
        if (name.length == 2) {
            fprintf(stderr, "%s:%zu:%zu: empty intrinsic name\n",
                    source->path, name.line, name.column);
            return false;
        }
    }

    return true;
}

static bool parse_function(Parser *parser, Function *function) {
    const Source *source = parser->lexer.source;
    parser->expressions = &function->expressions;
    Token keyword = parser->current;
    if (!expect_token(parser, TOKEN_FN, "expected 'fn'")) return false;
    if (function->is_anonymous) {
        function->name = keyword;
    } else if (!take_token(parser, TOKEN_IDENTIFIER, "expected a function name", &function->name)) {
        return false;
    }

    if (is_external_ava(function)) {
        function->external_name = function->name;
        if (parser->current.kind == TOKEN_AS) {
            if (!advance_token(parser) ||
                !take_token(parser, TOKEN_IDENTIFIER, "expected a local name after 'as'",
                            &function->name)) return false;
        }
    }

    if (parser->current.kind == TOKEN_LEFT_BRACKET) {
        bool saved = parser->ignore_line_breaks;
        parser->ignore_line_breaks = true;
        bool ok = parse_type_parameters(parser, function);
        parser->ignore_line_breaks = saved;
        if (!ok) return false;
    }
    if (!parse_parameters(parser, function, true)) return false;
    if (function->is_anonymous && parser->current.kind != TOKEN_ARROW) {
        function->return_type = NO_TYPE_SYNTAX;
    } else if (!expect_token(parser, TOKEN_ARROW, "expected '->' before return type") ||
               !parse_type(parser, TYPE_AFTER_ARROW, "expected a return type", &function->return_type)) {
        return false;
    }
    if (!parse_context_parameters(parser, function) || !parse_where(parser, function)) return false;

    if (function->is_requirement) {
        if (function->type_parameter_count || function->ellipsis.kind == TOKEN_ELLIPSIS)
            return declaration_error(source, function->name, "expected a fixed trait requirement");
        if (parser->current.kind == TOKEN_LEFT_BRACE)
            return declaration_error(source, parser->current, "put the method body in an impl");
        if (parser->current.kind != TOKEN_RIGHT_BRACE && !parser->line_break_before)
            return declaration_error(source, parser->current, "expected a newline after requirement");
        return true;
    }

    if (function->implementation == IMPL_SOURCE)
        return parse_block(parser, &function->body);

    const char *kind = function->implementation == IMPL_EXTERNAL ? "external" : "intrinsic";

    Token next = parser->current;
    if (next.kind == TOKEN_LEFT_BRACE) {
        fprintf(stderr, "%s:%zu:%zu: an %s declaration cannot have a body\n",
                source->path, next.line, next.column, kind);
        return false;
    }
    if (is_external_ava(function) && next.kind == TOKEN_RIGHT_BRACE) return true;
    if (next.kind != TOKEN_EOF && !parser->line_break_before) {
        fprintf(stderr, "%s:%zu:%zu: expected a newline after %s declaration\n",
                source->path, next.line, next.column, kind);
        return false;
    }
    return true;
}

static bool parse_anonymous_function(Parser *parser, size_t *index) {
    if (parser->in_condition)
        return declaration_error(parser->lexer.source, parser->current,
                                 "anonymous functions are not allowed in import conditions");

    Function function = {.module_id = parser->module_id, .is_anonymous = true,
                         .impl_id = parser->impl_id};
    Expressions *outer = parser->expressions;
    bool saved = parser->ignore_line_breaks;
    parser->ignore_line_breaks = false;
    bool ok = parse_function_prefix(parser, &function) && parse_function(parser, &function);
    parser->expressions = outer;
    parser->ignore_line_breaks = saved;

    // Nested functions may have claimed earlier indices while we parsed this body.
    Expression node = {
        .kind = EXPR_ANONYMOUS_FUNCTION,
        .token = function.name,
        .function_index = parser->program->count,
    };
    if (!ok || !append_function(parser->program, &function)) {
        free_function(&function);
        return false;
    }
    // The program owns the body even if appending the expression fails.
    return append_expression(outer, node, index);
}

static bool parse_structure(Parser *parser, bool is_public, Token module);
static bool parse_impl(Parser *parser, const Function *external);

static bool parse_ava_group(Parser *parser, Program *program, const Function *header) {
    const Source *source = parser->lexer.source;
    if (header->is_public)
        return declaration_error(source, header->abi_name, "put 'pub' on each public function");

    Token word = parser->current;
    if (word.kind != TOKEN_IDENTIFIER || !spelling_equals(source, &word, "module"))
        return declaration_error(source, word, "expected 'module' after extern \"ava\"");

    Token module;
    if (!advance_token(parser) ||
        !take_token(parser, TOKEN_STRING, "expected a quoted module name", &module))
        return false;
    if (!valid_module_name(source->bytes + module.start + 1, module.length - 2))
        return declaration_error(source, module, "invalid module name");
    if (!expect_token(parser, TOKEN_LEFT_BRACE, "expected '{' after module name"))
        return false;

    while (parser->current.kind != TOKEN_RIGHT_BRACE) {
        if (parser->current.kind == TOKEN_EOF)
            return declaration_error(source, parser->current, "expected '}' after declarations");

        // Each member has its own visibility, safety and expression storage.
        Function member = {
            .module_id = header->module_id,
            .implementation = IMPL_EXTERNAL,
            .abi = ABI_AVA,
            .abi_name = header->abi_name,
            .external_module = module
        };
        member.is_public = parser->current.kind == TOKEN_PUB;
        if (member.is_public && !advance_token(parser)) return false;
        if (parser->current.kind == TOKEN_IDENTIFIER &&
            spelling_equals(source, &parser->current, "struct")) {
            if (!parse_structure(parser, member.is_public, module)) return false;
            continue;
        }
        if (!member.is_public && parser->current.kind == TOKEN_IDENTIFIER &&
            spelling_equals(source, &parser->current, "impl")) {
            if (!parse_impl(parser, &member)) return false;
            continue;
        }
        member.is_unsafe = parser->current.kind == TOKEN_UNSAFE;
        if (member.is_unsafe && !advance_token(parser)) return false;

        if (!parse_function(parser, &member) || !append_function(program, &member)) {
            free_function(&member);
            return false;
        }
    }
    return advance_token(parser);
}

// Module discovery ===========================================================

static void free_libraries(LibraryRoots *roots) {
    for (size_t i = 0; i < roots->count; i++) {
        free(roots->items[i].name);
        free(roots->items[i].path);
    }
    free(roots->items);
}

static const char *find_library(const LibraryRoots *roots,
                                const char *name, size_t length) {
    for (size_t i = 0; i < roots->count; i++) {
        const LibraryRoot *root = &roots->items[i];
        if (strlen(root->name) == length &&
            memcmp(root->name, name, length) == 0) {
            return root->path;
        }
    }
    return NULL;
}

static bool add_library(LibraryRoots *roots, const char *name,
                        size_t length, const char *directory) {
    if (length == 0 || !is_word_start(name[0])) {
        fputs("invalid library name\n", stderr);
        return false;
    }
    for (size_t i = 1; i < length; i++) {
        if (!is_word_continue(name[i])) {
            fputs("invalid library name\n", stderr);
            return false;
        }
    }
    if (find_library(roots, name, length)) {
        fputs("duplicate library root '", stderr);
        fwrite(name, 1, length, stderr);
        fputs("'\n", stderr);
        return false;
    }

    if (roots->count == roots->capacity) {
        if (roots->capacity > SIZE_MAX / sizeof(LibraryRoot) / 2) {
            fputs("too many libraries\n", stderr);
            return false;
        }
        size_t capacity = roots->capacity ? roots->capacity * 2 : 4;
        LibraryRoot *items = realloc(roots->items, capacity * sizeof *items);
        if (!items) {
            perror("realloc");
            return false;
        }
        roots->items = items;
        roots->capacity = capacity;
    }

    char *path = realpath(directory, NULL);
    if (!path) {
        perror(directory);
        return false;
    }
    struct stat info;
    if (stat(path, &info) != 0) {
        perror(path);
        free(path);
        return false;
    }
    if (!S_ISDIR(info.st_mode)) {
        fprintf(stderr, "%s: expected a library directory\n", path);
        free(path);
        return false;
    }

    char *copy = strndup(name, length);
    if (!copy) {
        perror("strndup");
        free(path);
        return false;
    }
    roots->items[roots->count++] = (LibraryRoot){copy, path};
    return true;
}

// Locate the compiler running on the host, even when invoked through a link.
static char *executable_path(void) {
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(NULL, &size);
    if (!size) return NULL;
    char *path = malloc(size);
    if (!path) {
        perror("malloc");
        return NULL;
    }
    if (_NSGetExecutablePath(path, &size) != 0) {
        free(path);
        return NULL;
    }
    char *canonical = realpath(path, NULL);
    free(path);
    return canonical;
#elif defined(__linux__)
    return realpath("/proc/self/exe", NULL);
#else
    return NULL;
#endif
}

static char *join_path(const char *parent, const char *child) {
    size_t a = strlen(parent);
    size_t b = strlen(child);
    if (a > SIZE_MAX - b - 2) {
        fputs("library path too long\n", stderr);
        return NULL;
    }
    char *path = malloc(a + b + 2);
    if (!path) {
        perror("malloc");
        return NULL;
    }
    memcpy(path, parent, a);
    path[a] = '/';
    memcpy(path + a + 1, child, b + 1);
    return path;
}

static char *default_library_root(void) {
    char *path = executable_path();
    if (!path) {
        fputs("cannot locate ava, specify --lib-root DIR\n", stderr);
        return NULL;
    }

    // realpath returned an absolute path. Remove the executable name.
    *strrchr(path, '/') = '\0';
    char *last = strrchr(path, '/');
    if (last && string_equals(last + 1, "bin")) *last = '\0';
    char *root = join_path(path, "lib");
    free(path);
    return root;
}

// Register only the bundled directories present in this installation.
static bool register_bundled(LibraryRoots *roots, const char *root) {
    static const char *names[] = {"core", "std", "os", "arch"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        char *path = join_path(root, names[i]);
        if (!path) return false;
        struct stat info;
        bool ok = true;
        if (stat(path, &info) == 0) {
            ok = add_library(roots, names[i], strlen(names[i]), path);
        } else if (errno != ENOENT) {
            perror(path);
            ok = false;
        }
        free(path);
        if (!ok) return false;
    }
    return true;
}

static bool configure_libraries(Compilation *compilation) {
    if (compilation->lib_root) {
        struct stat info;
        if (stat(compilation->lib_root, &info) != 0) {
            perror(compilation->lib_root);
            return false;
        }
        if (!S_ISDIR(info.st_mode)) {
            fprintf(stderr, "%s: expected a library directory\n", compilation->lib_root);
            return false;
        }
        return register_bundled(&compilation->libraries, compilation->lib_root);
    }

    char *root = default_library_root();
    if (!root) return false;
    bool ok = register_bundled(&compilation->libraries, root);
    free(root);
    return ok;
}

static void free_compilation(Compilation *compilation) {
    free(compilation->build.names);
    free_libraries(&compilation->libraries);
    for (TypeId i = 1; i < FIRST_DYNAMIC; i++)
        free(compilation->primitives[i].members.items);
    free_program(&compilation->program);
    free_type_table(&compilation->types);
    Modules *modules = &compilation->modules;
    free_sources(&compilation->sources);
    for (size_t i = 0; i < modules->count; i++) {
        free_module(&modules->items[i]);
        free(modules->items[i].canonical_path);
    }
    free(modules->items);
    free(modules->order.items);
}

static bool push_module_id(ModuleIds *ids, size_t id) {
    if (ids->count == ids->capacity) {
        if (ids->capacity > SIZE_MAX / sizeof(size_t) / 2) {
            fputs("too many module IDs\n", stderr);
            return false;
        }
        size_t capacity = ids->capacity == 0 ? 8 : ids->capacity * 2;
        size_t *items = realloc(ids->items, capacity * sizeof(size_t));
        if (!items) {
            perror("realloc");
            return false;
        }
        ids->items = items;
        ids->capacity = capacity;
    }
    ids->items[ids->count++] = id;
    return true;
}

// Keep the current token and the cursor immediately AFTER it.
static bool read_header(Compilation *c, Module *module) {
    const Sources *sources = &c->sources;
    Parser parser = {
        .program = &c->program,
        .lexer = {
            .source = &sources->items[module->source_id],
            .source_id = module->source_id,
            .line = 1,
            .column = 1,
        },
    };
    if (!advance_token(&parser) || !parse_import_header(c, &parser, module, true)) return false;

    module->resume = (ResumePoint){
        .position = parser.lexer.position,
        .line = parser.lexer.line,
        .column = parser.lexer.column,
        .current = parser.current,
        .line_break_before = parser.line_break_before,
    };
    return true;
}

// A generated interface is ordinary Ava source with a versioned first line.
#define AVA_ABI_NAME "ava_v1"
#define INTERFACE_MARKER "// ava-interface"
#define INTERFACE_PREFIX(version) INTERFACE_MARKER " format=" version " abi=" AVA_ABI_NAME " target="

// Existing scalar and callback signatures keep their original spelling.
static const char *const interface_prefixes[] = {
    [INTERFACE_SCALARS]   = INTERFACE_PREFIX("1"),
    [INTERFACE_CALLBACKS] = INTERFACE_PREFIX("2"),
    [INTERFACE_TUPLES]    = INTERFACE_PREFIX("3"),
    [INTERFACE_STRUCTURES] = INTERFACE_PREFIX("4")
};

static bool check_interface_header(const Source *file, const Target *target) {
    const unsigned char *bytes = file->bytes;
    size_t marker = sizeof INTERFACE_MARKER - 1;
    if (file->length < marker || memcmp(bytes, INTERFACE_MARKER, marker) != 0)
        return true;

    if (file->length > marker && is_word_continue(bytes[marker])) return true;

    size_t end = marker;
    while (end < file->length && bytes[end] != '\n' && bytes[end] != '\r') end++;

    size_t length = strlen(target->name);
    size_t count = sizeof interface_prefixes / sizeof interface_prefixes[0];
    for (size_t i = 0; i < count; i++) {
        const char *prefix = interface_prefixes[i];
        size_t n = strlen(prefix);
        if (end == n + length && memcmp(bytes, prefix, n) == 0 &&
            memcmp(bytes + n, target->name, length) == 0) return true;
    }

    fprintf(stderr, "%s:1:1: error: incompatible or malformed Ava interface header\n",
            file->path);
    for (size_t i = 0; i < count; i++) {
        fprintf(stderr, "%s%s%s\n", i ? "      or: " : "expected: ",
                interface_prefixes[i], target->name);
    }
    return false;
}

// Takes ownership of canonical_path even on failure. The root keeps its
// command-line spelling for diagnostics. Imported sources borrow their path.
static bool start_module(Compilation *compilation, ModuleIds *stack,
                         char *canonical_path, const char *root_path) {
    struct stat info;
    if (stat(canonical_path, &info) != 0) {
        perror(canonical_path);
        free(canonical_path);
        return false;
    }
    bool folder = S_ISDIR(info.st_mode);
    if (!S_ISREG(info.st_mode) && (!folder || root_path)) {
        fprintf(stderr, "%s: expected %s\n", canonical_path,
                root_path ? "a regular file" : "a regular file or directory");
        free(canonical_path);
        return false;
    }

    Modules *modules = &compilation->modules;
    if (modules->count == modules->capacity) {
        if (modules->capacity > SIZE_MAX / sizeof(Module) / 2) {
            free(canonical_path);
            fputs("too many modules\n", stderr);
            return false;
        }
        size_t capacity = modules->capacity == 0 ? 4 : modules->capacity * 2;
        Module *items = realloc(modules->items, capacity * sizeof(Module));
        if (!items) {
            perror("realloc");
            free(canonical_path);
            return false;
        }
        modules->items = items;
        modules->capacity = capacity;
    }

    size_t id = modules->count++;
    Module *module = &modules->items[id];
    *module = (Module){
        .kind = folder ? MODULE_FOLDER : MODULE_FILE,
        .canonical_path = canonical_path,
        .state = MODULE_VISITING,
        .source_id = SIZE_MAX,
    };
    if (folder) {
        return read_folder(canonical_path, &module->members)
            && push_module_id(stack, id);
    }
    const char *path = root_path ? root_path : canonical_path;
    return load_source(&compilation->sources, path, &module->source_id)
        && check_interface_header(&compilation->sources.items[module->source_id],
                                  compilation->target)
        && read_header(compilation, module)
        && push_module_id(stack, id);
}

// A quoted path is a slice of source bytes without a terminating NUL.
static char *resolve_import(const LibraryRoots *roots, const Source *source,
                            const char *parent, Token at) {
    const char *name = (const char *)source->bytes + at.start + 1;
    size_t length = at.length - 2;
    if (!length || name[0] == '/' || memchr(name, '\0', length)) {
        fprintf(stderr, "%s:%zu:%zu: invalid import path\n",
                source->path, at.line, at.column);
        return NULL;
    }

    // A leading . or .. component refers to the importing file's directory.
    const char *slash = memchr(name, '/', length);
    size_t first = slash ? (size_t)(slash - name) : length;
    bool local = (first == 1 && name[0] == '.') ||
                 (first == 2 && memcmp(name, "..", 2) == 0);
    const char *base = parent;
    size_t prefix, skip = 0;
    if (local) {
        prefix = (size_t)(strrchr(parent, '/') - parent);
    } else {
        base = find_library(roots, name, first);
        if (!base) {
            fprintf(stderr, "%s:%zu:%zu: error: unknown library '",
                    source->path, at.line, at.column);
            fwrite(name, 1, first, stderr);
            fputs("'\nhelp: use ./ for a local import or configure --library NAME=PATH\n",
                  stderr);
            return NULL;
        }
        if (!slash) {
            // The loader takes ownership of the returned path.
            char *copy = strdup(base);
            if (!copy) perror("strdup");
            return copy;
        }
        prefix = strlen(base);
        skip = first + 1;
    }

    size_t rest = length - skip;
    if (prefix > SIZE_MAX - rest - 2) {
        fputs("import path too long\n", stderr);
        return NULL;
    }
    char *path = malloc(prefix + rest + 2);
    if (!path) {
        perror("malloc");
        return NULL;
    }
    memcpy(path, base, prefix);
    path[prefix] = '/';
    memcpy(path + prefix + 1, name + skip, rest);
    path[prefix + rest + 1] = '\0';

    char *canonical = realpath(path, NULL);
    if (!canonical) {
        int error = errno;
        fprintf(stderr, "%s:%zu:%zu: cannot resolve import ", source->path,
                at.line, at.column);
        fwrite(name, 1, length, stderr);
        fprintf(stderr, ": %s\n", strerror(error));
    }
    free(path);
    return canonical;
}

static const char *module_path(const Compilation *compilation, size_t id) {
    const Module *module = &compilation->modules.items[id];
    if (module->kind == MODULE_FOLDER) return module->canonical_path;
    return compilation->sources.items[module->source_id].path;
}

static void report_cycle(const Compilation *compilation, const ModuleIds *stack,
                         const Token *at, size_t target) {
    if (at) {
        fprintf(stderr, "%s:%zu:%zu: circular import\n",
                compilation->sources.items[at->source_id].path, at->line, at->column);
    } else {
        fprintf(stderr, "%s: circular folder membership\n",
                module_path(compilation, stack->items[stack->count - 1]));
    }
    bool in_cycle = false;
    for (size_t i = 0; i < stack->count; i++) {
        size_t id = stack->items[i];
        if (id == target) in_cycle = true;
        if (!in_cycle) continue;
        const Module *module = &compilation->modules.items[id];
        fprintf(stderr, "    %s %s\n", module_path(compilation, id),
                module->kind == MODULE_FOLDER ? "contains" : "imports");
    }
    fprintf(stderr, "    %s\n", module_path(compilation, target));
}

// Both kinds of edge lead to a canonical path and a place to save the ID.
// Only an explicit import has a source token.
static bool follow_dependency(Compilation *compilation, ModuleIds *stack,
                              Module *parent, size_t index) {
    char *path;
    size_t *destination;
    const Token *at = NULL;
    if (parent->kind == MODULE_FOLDER) {
        FolderMember *member = &parent->members.items[index];
        path = realpath(member->path, NULL);
        if (!path) {
            perror(member->path);
            return false;
        }
        destination = &member->module_id;
    } else {
        Import *edge = &parent->imports[index];
        at = &edge->path;
        const Source *source = &compilation->sources.items[parent->source_id];
        path = resolve_import(&compilation->libraries, source,
                              parent->canonical_path, *at);
        if (!path) return false;
        destination = &edge->target_module;
    }

    Modules *modules = &compilation->modules;
    for (size_t id = 0; id < modules->count; id++) {
        Module *target = &modules->items[id];
        if (!string_equals(path, target->canonical_path)) continue;
        free(path);
        if (target->state == MODULE_VISITING) {
            report_cycle(compilation, stack, at, id);
            return false;
        }
        *destination = id;
        return true;
    }

    // Save the edge before start_module can move the module table.
    *destination = modules->count;
    return start_module(compilation, stack, path, NULL);
}

static size_t dependency_count(const Module *module) {
    return module->kind == MODULE_FOLDER ? module->members.count : module->count;
}

static bool discover_root(Compilation *compilation, const char *root_path, bool folder) {
    char *path = realpath(root_path, NULL);
    if (!path) {
        perror(root_path);
        return false;
    }

    ModuleIds stack = {0};
    Modules *modules = &compilation->modules;
    bool ok = start_module(compilation, &stack, path, folder ? NULL : root_path);
    while (ok && stack.count != 0) {
        size_t id = stack.items[stack.count - 1];
        Module *module = &modules->items[id];
        if (module->next_dependency < dependency_count(module)) {
            size_t index = module->next_dependency++;
            ok = follow_dependency(compilation, &stack, module, index);
        } else {
            module->state = MODULE_COMPLETE;
            stack.count--;
            ok = push_module_id(&modules->order, id);
        }
    }
    free(stack.items);
    return ok;
}

// Finish the application first. An explicit import may already have loaded core.
static bool discover_core(Compilation *compilation) {
    const char *path = find_library(&compilation->libraries, "core", 4);
    if (!path) {
        char *root = compilation->lib_root ? NULL : default_library_root();
        if (!root && !compilation->lib_root) return false;
        fprintf(stderr, "error: missing core library at %s/core\n"
                        "help: use --lib-root DIR or --no-prelude\n",
                root ? root : compilation->lib_root);
        free(root);
        return false;
    }

    Modules *modules = &compilation->modules;
    size_t id = 0;
    while (id < modules->count && !string_equals(path, modules->items[id].canonical_path)) {
        id++;
    }
    if (id == modules->count && !discover_root(compilation, path, true)) return false;
    compilation->core_id = id;
    compilation->has_core = true;
    return true;
}

static void print_modules(const Compilation *compilation) {
    if (compilation->has_core) printf("automatic core: module %zu\n", compilation->core_id);
    const Modules *modules = &compilation->modules;
    for (size_t id = 0; id < modules->count; id++) {
        const Module *module = &modules->items[id];
        bool folder = module->kind == MODULE_FOLDER;
        printf("%zu  %s  %s\n", id, folder ? "folder" : "file",
               module_path(compilation, id));
        for (size_t j = 0; j < dependency_count(module); j++) {
            if (folder) printf("    contains %zu\n", module->members.items[j].module_id);
            else printf("    imports %zu\n", module->imports[j].target_module);
        }
    }
}

// The caller has consumed any pub and left const as the current token.
static bool parse_module_constant(Parser *parser, ModuleConstant *constant) {
    parser->expressions = &constant->scope.expressions;
    if (!parse_declaration(parser, &constant->declaration, false)) return false;
    constant->scope.name = constant->declaration.name;

    Token next = parser->current;
    if (next.kind == TOKEN_SEMICOLON) return advance_token(parser);
    if (next.kind == TOKEN_EOF || parser->line_break_before ||
        (parser->impl_id && next.kind == TOKEN_RIGHT_BRACE)) return true;

    fprintf(stderr, "%s:%zu:%zu: expected a newline or ';' after module constant\n",
            parser->lexer.source->path, next.line, next.column);
    return false;
}

// Publish the zeroed entry first. free_program owns even a partial declaration.
static bool parse_structure(Parser *parser, bool is_public, Token module) {
    Program *program = parser->program;
    if (program->structure_count == program->structure_capacity) {
        Structure *items = grow_type_array(program->structures,
                                          &program->structure_capacity, sizeof *items);
        if (!items) return false;
        program->structures = items;
    }
    Structure *decl = &program->structures[program->structure_count++];
    *decl = (Structure){.module_id = parser->module_id, .is_public = is_public};
    if (!advance_token(parser) ||
        !take_token(parser, TOKEN_IDENTIFIER, "expected a structure name", &decl->name))
        return false;
    if (module.length) {
        decl->external_module = module;
        decl->external_name = decl->name;
        if (parser->current.kind == TOKEN_AS) {
            if (!advance_token(parser) ||
                !take_token(parser, TOKEN_IDENTIFIER, "expected a local type name", &decl->name))
                return false;
            while (parser->current.kind == TOKEN_COMMA) {
                if (decl->alias_count == decl->alias_capacity) {
                    Token *more = grow_type_array(decl->aliases, &decl->alias_capacity, sizeof *more);
                    if (!more) return false;
                    decl->aliases = more;
                }
                if (!advance_token(parser) ||
                    !take_token(parser, TOKEN_IDENTIFIER, "expected another type name",
                                &decl->aliases[decl->alias_count])) return false;
                decl->alias_count++;
            }
        }
    }
    if (parser->current.kind == TOKEN_LEFT_BRACKET &&
        !parse_type_parameter_list(parser, &decl->type_parameters, &decl->type_parameter_count))
        return false;
    if (!expect_token(parser, TOKEN_LEFT_BRACE, "expected '{' after structure name"))
        return false;

    decl->defaults.module_id = parser->module_id;
    decl->defaults.external_module = module;
    decl->defaults.name = decl->name;
    parser->expressions = &decl->defaults.expressions;
    while (parser->current.kind != TOKEN_RIGHT_BRACE) {
        Field field = {.is_public = parser->current.kind == TOKEN_PUB};
        if (field.is_public && !advance_token(parser)) return false;
        if (!take_token(parser, TOKEN_IDENTIFIER, "expected a field name", &field.name) ||
            !expect_token(parser, TOKEN_COLON, "expected ':' after field name") ||
            !parse_type(parser, TYPE_INDEPENDENT, "expected a field type", &field.type))
            return false;
        if (parser->current.kind == TOKEN_ASSIGN) {
            field.has_default = true;
            if (!advance_token(parser) ||
                !parse_expression(parser, PREC_LOWEST, &field.default_index,
                                  "expected a field default")) return false;
        }
        if (decl->field_count == decl->field_capacity) {
            Field *fields = grow_type_array(decl->fields, &decl->field_capacity, sizeof *fields);
            if (!fields) return false;
            decl->fields = fields;
        }
        decl->fields[decl->field_count++] = field;
        if (parser->current.kind != TOKEN_COMMA) break;
        if (!advance_token(parser)) return false;
    }
    return expect_token(parser, TOKEN_RIGHT_BRACE, "expected ',' or '}' after field declaration");
}

// Module and associated declarations share the same storage. An impl adds
// an owner to each declaration, without creating another function index.
static bool parse_trait(Parser *parser, bool is_public, Token role);

static bool parse_definition(Parser *parser, bool is_public) {
    Program *program = parser->program;
    const Source *source = parser->lexer.source;
    Token first = parser->current;
    if (first.kind == TOKEN_CONST) {
        ModuleConstant constant = {.is_public = is_public};
        constant.scope.module_id = parser->module_id;
        constant.scope.impl_id = parser->impl_id;
        if (parser->impl_id)
            constant.scope.external_module = program->impls[parser->impl_id - 1].external_module;
        if (!parse_module_constant(parser, &constant) ||
            !append_module_constant(program, &constant)) {
            free_function(&constant.scope);
            return false;
        }
        return true;
    }
    if (parser->impl_id && first.kind != TOKEN_FN && first.kind != TOKEN_UNSAFE)
        return declaration_error(source, first, "expected 'const' or 'fn' in impl");
    if (first.kind == TOKEN_LET || first.kind == TOKEN_VAR)
        return declaration_error(source, first, "module bindings must use 'const'");

    Function function = {.module_id = parser->module_id, .is_public = is_public,
                         .impl_id = parser->impl_id};
    if (!parse_function_prefix(parser, &function)) return false;
    if (function.implementation == IMPL_INTRINSIC && parser->current.kind == TOKEN_IDENTIFIER &&
        spelling_equals(source, &parser->current, "trait")) {
        if (first.kind != TOKEN_IDENTIFIER || !spelling_equals(source, &first, "builtin"))
            return declaration_error(source, first, "expected 'builtin' before the trait role");
        return parse_trait(parser, is_public, function.intrinsic_name);
    }
    if (parser->impl_id && (function.implementation != IMPL_SOURCE || function.abi != ABI_AVA))
        return declaration_error(source, first, "expected an Ava function body in impl");
    if (is_external_ava(&function)) return parse_ava_group(parser, program, &function);
    if (!parse_function(parser, &function) || !append_function(program, &function)) {
        free_function(&function);
        return false;
    }
    return true;
}

// An impl may precede its structure. Keep the written name until imports
// and declarations have been collected, even for an empty block.
static bool parse_trait(Parser *parser, bool is_public, Token role) {
    Program *program = parser->program;
    const Source *source = parser->lexer.source;
    if (program->trait_count == program->trait_capacity) {
        Trait *items = grow_type_array(program->traits, &program->trait_capacity, sizeof *items);
        if (!items) return false;
        program->traits = items;
    }
    Trait *trait = &program->traits[program->trait_count++];
    *trait = (Trait){.module_id = parser->module_id, .is_public = is_public, .role = role,
                     .first_lambda = program->count};
    if (!advance_token(parser) ||
        !take_token(parser, TOKEN_IDENTIFIER, "expected a trait name", &trait->name) ||
        !expect_token(parser, TOKEN_LEFT_BRACE, "expected '{' after the trait name")) return false;
    while (parser->current.kind != TOKEN_RIGHT_BRACE) {
        if (parser->current.kind == TOKEN_EOF)
            return declaration_error(source, parser->current, "expected '}' to close trait");
        if (trait->count == trait->capacity) {
            Function *items = grow_type_array(trait->requirements, &trait->capacity, sizeof *items);
            if (!items) return false;
            trait->requirements = items;
        }
        Function *fn = &trait->requirements[trait->count++];
        *fn = (Function){.module_id = parser->module_id, .is_requirement = true,
                         .is_unsafe = parser->current.kind == TOKEN_UNSAFE};
        if (fn->is_unsafe && !advance_token(parser)) return false;
        if (!parse_function(parser, fn)) return false;
    }
    trait->lambda_count = program->count - trait->first_lambda;
    return advance_token(parser);
}

static bool append_impl(Program *program, ImplBlock block) {
    if (program->impl_count == program->impl_capacity) {
        ImplBlock *items = grow_type_array(program->impls, &program->impl_capacity, sizeof *items);
        if (!items) return false;
        program->impls = items;
    }
    program->impls[program->impl_count++] = block;
    return true;
}

// Keep the trait path unresolved. The declaration can follow the request,
// or arrive through a qualified import or a local alias.
static bool parse_derive(Parser *parser, ImplBlock *request) {
    const Source *source = parser->lexer.source;
    request->derive = parser->current;
    request->module_id = parser->module_id;
    if (!advance_token(parser)) return false;
    if (parser->current.kind != TOKEN_IDENTIFIER ||
        !spelling_equals(source, &parser->current, "derive"))
        return declaration_error(source, parser->current, "expected 'derive' after '@'");
    if (!advance_token(parser) ||
        !expect_token(parser, TOKEN_LEFT_PAREN, "expected '(' after 'derive'") ||
        !parse_type(parser, TYPE_INDEPENDENT, "expected a trait in @derive", &request->trait_path) ||
        !expect_token(parser, TOKEN_RIGHT_PAREN, "expected ')' after the trait")) return false;
    if (parser->current.kind == TOKEN_AT)
        return declaration_error(source, parser->current, "only one @derive request is supported");
    return true;
}

static bool parse_impl(Parser *parser, const Function *external) {
    Program *program = parser->program;
    ImplBlock block = {.module_id = parser->module_id, .trait_path = NO_TYPE_SYNTAX};
    if (external) block.external_module = external->external_module;
    if (!advance_token(parser) || !append_impl(program, block)) return false;
    ImplBlock *slot = &program->impls[program->impl_count - 1];
    if (parser->current.kind == TOKEN_LEFT_BRACKET) {
        if (external)
            return declaration_error(parser->lexer.source, parser->current,
                                     "external generic impls are unavailable");
        if (!parse_type_parameter_list(parser, &slot->parameters, &slot->count)) return false;
        block = *slot;
    }
    if (!parse_type(parser, TYPE_INDEPENDENT, "expected a type after 'impl'", &block.target))
        return false;
    if (parser->current.kind == TOKEN_IDENTIFIER &&
        spelling_equals(parser->lexer.source, &parser->current, "for")) {
        if (external)
            return declaration_error(parser->lexer.source, parser->current,
                                     "external trait implementations are unavailable");
        block.trait_path = block.target;
        if (!advance_token(parser) ||
            !parse_type(parser, TYPE_INDEPENDENT, "expected a type after 'for'", &block.target))
            return false;
    }
    if (!expect_token(parser, TOKEN_LEFT_BRACE, "expected '{' after the impl type")) return false;
    *slot = block;
    parser->impl_id = program->impl_count;
    while (parser->current.kind != TOKEN_RIGHT_BRACE) {
        if (parser->current.kind == TOKEN_EOF)
            return declaration_error(parser->lexer.source, parser->current,
                                     "expected '}' to close impl");
        bool is_public = parser->current.kind == TOKEN_PUB;
        if (block.trait_path != NO_TYPE_SYNTAX && (is_public || parser->current.kind == TOKEN_CONST))
            return declaration_error(parser->lexer.source, parser->current,
                                     "expected a trait function without 'pub'");
        if (is_public && !advance_token(parser)) return false;
        if (!external || parser->current.kind == TOKEN_CONST) {
            if (!parse_definition(parser, is_public)) return false;
            continue;
        }
        Function fn = *external;
        fn.impl_id = parser->impl_id;
        fn.is_public = is_public;
        fn.is_unsafe = parser->current.kind == TOKEN_UNSAFE;
        if (fn.is_unsafe && !advance_token(parser)) return false;
        if (!parse_function(parser, &fn) || !append_function(program, &fn)) {
            free_function(&fn);
            return false;
        }
    }
    parser->impl_id = 0;
    return advance_token(parser);
}

static bool parse_declarations(Compilation *compilation, size_t module_id) {
    Module *module = &compilation->modules.items[module_id];
    module->first_constant = compilation->program.constant_count;
    const Sources *sources = &compilation->sources;
    Program *program = &compilation->program;
    const ResumePoint *resume = &module->resume;
    Parser parser = {
        .program = program,
        .module_id = module_id,
        .lexer = {
            .source = &sources->items[module->source_id],
            .source_id = module->source_id,
            .position = resume->position,
            .line = resume->line,
            .column = resume->column,
        },
        .current = resume->current,
        .line_break_before = resume->line_break_before,
    };

    while (parser.current.kind != TOKEN_EOF) {
        ImplBlock request = {0};
        if (parser.current.kind == TOKEN_AT && !parse_derive(&parser, &request)) return false;
        bool is_public = parser.current.kind == TOKEN_PUB;
        if (is_public && !advance_token(&parser)) return false;

        Token first = parser.current;
        if (first.kind == TOKEN_IDENTIFIER &&
            spelling_equals(parser.lexer.source, &first, "struct")) {
            if (!parse_structure(&parser, is_public, (Token){0})) return false;
            if (request.derive.length) {
                Structure *decl = &program->structures[program->structure_count - 1];
                TypeSyntax target = {.kind = TYPE_SYNTAX_NAME, .first = decl->name, .last = decl->name};
                if (!append_type(&program->types, target, &request.target) ||
                    !append_impl(program, request)) return false;
                decl->derive_impl = program->impl_count;
            }
            continue;
        }
        if (request.derive.length)
            return declaration_error(parser.lexer.source, first, "expected a structure after @derive");
        if (first.kind == TOKEN_IDENTIFIER &&
            spelling_equals(parser.lexer.source, &first, "trait")) {
            if (!parse_trait(&parser, is_public, (Token){0})) return false;
            continue;
        }
        if (first.kind == TOKEN_IDENTIFIER &&
            spelling_equals(parser.lexer.source, &first, "impl")) {
            if (is_public)
                return declaration_error(parser.lexer.source, first,
                                         "put 'pub' on individual impl members");
            if (!parse_impl(&parser, NULL)) return false;
            continue;
        }
        if (!parse_definition(&parser, is_public)) return false;
    }
    module->constant_count = program->constant_count - module->first_constant;
    return true;
}

// Name resolution and type checking ==========================================
//
// The function keeps all declarations. ActiveBindings tracks the names and
// permissions in scope, enclosing loops and required constant calculations.

typedef struct ScopeLink ScopeLink;

typedef struct PendingResult {
    Expression *node;
    bool directly_negated; // The magnitude of -128 can fit an i8 here.
    struct PendingResult *next;
} PendingResult;

typedef struct {
    Expression *target; // Only a destination can supply a context for a new function.
    TypeId type;        // Type established at this position so far.
    Token first;
    size_t parent;
    size_t children;
    size_t count;
    Expression *integer;
    PendingResult *pending;
} ResultPosition;

typedef struct {
    ResultPosition *positions; // Index zero means no position.
    size_t count;
    size_t capacity;
    size_t root; // Only returns from this function contribute to this root.
    PendingResult *pending; // One stable array shared by all positions.
    size_t pending_count;
} ResultInference;

static void free_inference(ResultInference *results) {
    free(results->positions);
    free(results->pending);
}

typedef struct {
    size_t *indices;
    size_t count;
    size_t loop_depth;
    size_t constant_depth;
    const Statement *constant;
    bool allow_unsafe;
    const Function *default_owner;
    Compilation *compilation;
    const ScopeLink *outer;
    ResultInference results;
} ActiveBindings;

// Borrow the enclosing scope only while its checker is paused.
struct ScopeLink {
    const Bindings *bindings;
    const ActiveBindings *active;
    const ScopeLink *outer;
};

static bool in_required_initialiser(const ActiveBindings *active) {
    return active->constant != NULL || active->default_owner != NULL;
}

// Allow one place for each possible name, including discards. Even () needs
// space in the initialiser list when it introduces no name.
static size_t pattern_capacity(const Expressions *expressions, size_t index) {
    const Expression *node = &expressions->nodes[index];
    if (node->kind != EXPR_TUPLE) return 1;
    size_t count = 0;
    for (size_t i = 0; i < node->tuple.count; i++)
        count += pattern_capacity(expressions, node->tuple.elements[i]);
    return count;
}

static size_t count_declarations(const Expressions *expressions, const Block *block) {
    size_t count = 0;
    for (size_t i = 0; i < block->count; i++) {
        const Statement *s = &block->statements[i];
        if (s->kind != STMT_DECLARATION) continue;
        count += s->has_pattern ? pattern_capacity(expressions, s->target_index) : 1;
    }
    return count;
}

static size_t count_bindings(const Function *function) {
    const Expressions *expressions = &function->expressions;
    size_t count = function->parameter_count + count_declarations(expressions, &function->body);
    for (size_t i = 0; i < expressions->count; i++) {
        const Expression *node = &expressions->nodes[i];
        if (node->kind == EXPR_BLOCK)
            count += count_declarations(expressions, &node->block);
    }
    return count;
}

// Give each binding a permanent index. Only the stack of visible indices
// shrinks when a block ends, so resolved uses still identify the same binding.
static size_t add_binding(Bindings *bindings, ActiveBindings *active, Binding binding) {
    size_t index = bindings->count;
    bindings->items[index] = binding;
    bindings->count++;

    active->indices[active->count] = index;
    active->count++;
    return index;
}

static size_t record_binding(Bindings *bindings, ActiveBindings *active,
                             const Statement *statement, Token name, TypeId type, size_t first) {
    Binding binding = {
        .name = name,
        .keyword = statement->keyword,
        .is_contextual = statement->is_contextual,
        .type = type,
        .is_mutable = statement->keyword.kind == TOKEN_VAR,
        .calculation = statement->calculation,
        .first = first
    };
    return add_binding(bindings, active, binding);
}

static void bind_parameters(Function *function, ActiveBindings *active) {
    // Parameters come first, so parameter i also has binding index i.
    for (size_t i = 0; i < function->parameter_count; i++) {
        const Parameter *parameter = &function->parameters[i];
        Binding binding = {
            .name = parameter->name,
            .type = parameter->type_kind,
            .is_parameter = true,
            .is_contextual = i >= function->ordinary_parameter_count,
            .is_mutable = parameter->is_mutable,
        };
        add_binding(&function->bindings, active, binding);
    }
}

static bool same_name(const Source *source, Token left, Token right) {
    if (left.length != right.length) {
        return false;
    }

    const unsigned char *left_bytes = &source->bytes[left.start];
    const unsigned char *right_bytes = &source->bytes[right.start];
    return memcmp(left_bytes, right_bytes, left.length) == 0;
}

// Search from the innermost declaration outwards to implement shadowing.
static bool find_binding(const Source *source, const Bindings *bindings,
                         const ActiveBindings *active, Token name,
                         size_t *binding_index) {
    size_t remaining = active->count;

    while (remaining > 0) {
        remaining--;
        size_t index = active->indices[remaining];
        if (same_name(source, name, bindings->items[index].name)) {
            *binding_index = index;
            return true;
        }
    }

    return false;
}

typedef enum {
    USE_VALUE,
    USE_CALLEE,
    USE_PREFIX
} NameUse;

static void name_location(const Sources *sources, Token at, const char *message);
static bool resolve_module_name(const Function *scope, const ActiveBindings *active,
                                const Expression *node, NameUse use,
                                const ModuleName **result);

// Until checking finishes, the queue occupies the indices immediately
// following the parsed functions. No checker holds a pointer across append.
static const Function *checked_function(const Program *p, size_t index) {
    if (index < p->count) return &p->functions[index];
    return p->instances[index - p->count].body;
}

static bool request_instance(Compilation *c, const Function *caller,
                             Expression *name, size_t declaration, size_t *index);

static bool reject_type_arguments(const Source *source, const Expression *name) {
    return declaration_error(source, name->token, "only generic functions take type arguments");
}

static const ModuleName *name_prefix(const Function *, const ActiveBindings *, const Expression *);
static bool resolve_member_owner(Compilation *c, const Function *scope, const ModuleName *base,
                                 const Expression *path, TypeId *id);

static bool apply_constant(Compilation *, const Function *, Expression *, size_t);
static const ModuleConstant *constant_at(const Program *p, size_t i) {
    return i < p->constant_count ? &p->constants[i] : p->pending_constants[i - p->constant_count];
}

static bool resolve_name(const Source *source, Function *scope,
                         const ActiveBindings *active, Expression *node, NameUse use) {
    Token name = node->token;
    if (node->kind == EXPR_LEAF) {
        const Bindings *bindings = &scope->bindings;
        if (find_binding(source, bindings, active, name, &node->binding_index)) {
            if (node->type_argument_count) return reject_type_arguments(source, node);
            node->type = bindings->items[node->binding_index].type;
            if (node->type != TYPE_UNKNOWN) return true;

            fprintf(stderr, "%s:%zu:%zu: error: cannot infer the type of '",
                    source->path, name.line, name.column);
            fwrite(&source->bytes[name.start], 1, name.length, stderr);
            fputs("' because its initialiser always exits\n", stderr);
            return false;
        }
    }

    const ModuleName *entry;
    if (!resolve_module_name(scope, active, node, use, &entry)) return false;
    if (entry->kind == NAME_FUNCTION) {
        const Program *program = &active->compilation->program;
        if (program->functions[entry->target].owner_count) {
            const Expression *path = &scope->expressions.nodes[node->base_index];
            const ModuleName *base = name_prefix(scope, active, path);
            if (!base || !resolve_member_owner(active->compilation, scope, base, path,
                                               &node->member_owner)) return false;
        }
        size_t index = entry->target;
        if (is_layout_query(program->functions[index].intrinsic_kind)) {
            if (use != USE_CALLEE)
                return declaration_error(source, name,
                                         "call a layout query directly or wrap it in an Ava function");
        } else if (program->functions[index].type_parameter_count) {
            // A partial list needs the call's arguments or the expected
            // type at this occurrence of the function name.
            size_t required = program->functions[index].type_parameter_count;
            if (!program->functions[index].owner_count && node->type_argument_count >= required &&
                !request_instance(active->compilation, scope, node, entry->target, &index))
                return false;
        } else {
            if (node->type_argument_count) return reject_type_arguments(source, node);
            node->type = program->functions[index].signature_id;
        }
        node->is_function_ref = true;
        node->function_index = index;
    } else {
        if (node->type_argument_count) return reject_type_arguments(source, node);
        node->is_module_constant = true;
        node->constant_index = entry->target;
    }
    return true;
}

static bool check_declaration_name(const Source *source, const Bindings *bindings,
                                   const ActiveBindings *active, size_t scope_start,
                                   Token name) {
    for (size_t i = scope_start; i < active->count; i++) {
        size_t index = active->indices[i];
        Token previous = bindings->items[index].name;
        if (same_name(source, name, previous)) {
            fprintf(stderr, "%s:%zu:%zu: error: '",
                    source->path, name.line, name.column);
            fwrite(&source->bytes[name.start], 1, name.length, stderr);
            fputs("' is already declared in this block\n", stderr);
            fprintf(stderr, "%s:%zu:%zu: note: previous declaration is here\n",
                    source->path, previous.line, previous.column);
            return false;
        }
    }

    return true;
}

static bool check_assignment_name(const Source *source, Function *function,
                                  const ActiveBindings *active, Expression *target) {
    if (!resolve_name(source, function, active, target, USE_VALUE)) return false;
    if (target->is_function_ref)
        return declaration_error(source, target->token, "cannot assign to a function declaration");
    if (target->is_module_constant) {
        const Compilation *c = active->compilation;
        const ModuleConstant *constant = constant_at(&c->program, target->constant_index);
        name_location(&c->sources, target->token, constant->scope.impl_id
                      ? "error: cannot assign to an associated constant\n"
                      : "error: cannot assign to a module constant\n");
        name_location(&c->sources, constant->declaration.name, "note: constant declared here\n");
        return false;
    }

    const Binding *binding = &function->bindings.items[target->binding_index];
    if (binding->is_mutable) return true;

    Token name = target->token;
    if (binding->is_parameter) {
        fprintf(stderr, "%s:%zu:%zu: error: cannot assign to parameter '",
                source->path, name.line, name.column);
        fwrite(&source->bytes[name.start], 1, name.length, stderr);
        fputs("'\n", stderr);
        fprintf(stderr, "%s:%zu:%zu: note: parameter declared here\n",
                source->path, binding->name.line, binding->name.column);
        fputs("help: add 'var' before the parameter name or use a local variable\n", stderr);
        return false;
    }

    Token keyword = binding->keyword;
    fprintf(stderr, "%s:%zu:%zu: error: cannot assign to immutable binding '",
            source->path, name.line, name.column);
    fwrite(&source->bytes[name.start], 1, name.length, stderr);
    fputs("'\n", stderr);

    fprintf(stderr, "%s:%zu:%zu: note: declared here using '",
            source->path, keyword.line, keyword.column);
    fwrite(&source->bytes[keyword.start], 1, keyword.length, stderr);
    fputs("'\n", stderr);
    fputs("help: use 'var' if you intend to reassign this name\n", stderr);
    return false;
}

static unsigned digit_value(unsigned char byte) {
    if (is_ascii_digit(byte)) {
        return byte - '0';
    }
    if (byte >= 'a' && byte <= 'f') {
        return 10 + (byte - 'a');
    }
    return 10 + (byte - 'A');
}

static bool read_integer_magnitude(const Source *source, Expression *node) {
    Token token = node->token;
    Lexer cursor = {
        .source = source, .source_id = token.source_id, .position = token.start,
        .line = token.line, .column = token.column,
    };
    unsigned base = read_integer_base(&cursor);
    size_t end = token.start + token.length;
    uint64_t value = 0;

    for (size_t i = cursor.position; i < end; i++) {
        unsigned char byte = source->bytes[i];
        if (byte == '_') {
            continue;
        }
        if (!is_digit_in_base(byte, base)) {
            break;
        }

        unsigned digit = digit_value(byte);
        // Check before multiplying. Once the accumulator wraps we lose the evidence.
        if (value > (UINT64_MAX - digit) / base) {
            fprintf(stderr, "%s:%zu:%zu: error: integer magnitude exceeds 64 bits\n",
                    source->path, token.line, token.column);
            return false;
        }
        value = value * base + digit;
    }

    uint64_t limit = UINT64_MAX;
    switch (node->type) {
    case TYPE_U8:  limit = UINT8_MAX;  break;
    case TYPE_U16: limit = UINT16_MAX; break;
    case TYPE_U32: limit = UINT32_MAX; break;
    default: break;
    }
    if (value > limit) {
        fprintf(stderr, "%s:%zu:%zu: error: integer literal is too large for '%s'\n",
                source->path, token.line, token.column, type_names[node->type]);
        return false;
    }

    node->magnitude = value;
    return true;
}

static bool check_integer_literal(const Source *source, Expression *literal,
                                  bool directly_negated) {
    if (literal->token.suffix_type != TYPE_UNKNOWN) {
        literal->type = literal->token.suffix_type;
    } else if (literal->type == TYPE_UNKNOWN) {
        literal->type = TYPE_I32;
    }
    if (!literal->has_magnitude && !read_integer_magnitude(source, literal)) {
        return false;
    }

    uint64_t limit;
    switch (literal->type) {
    case TYPE_I8:  limit = INT8_MAX;  break;
    case TYPE_I16: limit = INT16_MAX; break;
    case TYPE_I32: limit = INT32_MAX; break;
    case TYPE_I64: limit = INT64_MAX; break;
    default: return true;
    }

    if (directly_negated) {
        // For -128i8 the unsigned magnitude can be one larger than INT8_MAX.
        limit++;
    }
    if (literal->magnitude > limit) {
        Token token = literal->token;
        fprintf(stderr, "%s:%zu:%zu: error: integer literal is out of range for '%s'\n",
                source->path, token.line, token.column, type_names[literal->type]);
        return false;
    }
    return true;
}

static bool is_shift(TokenKind kind) {
    return kind == TOKEN_SHIFT_LEFT || kind == TOKEN_SHIFT_RIGHT ||
           kind == TOKEN_SHIFT_LEFT_ASSIGN || kind == TOKEN_SHIFT_RIGHT_ASSIGN;
}

static bool takes_matching_integers(TokenKind kind) {
    switch (kind) {
    case TOKEN_PLUS:    case TOKEN_PLUS_ASSIGN:
    case TOKEN_MINUS:   case TOKEN_MINUS_ASSIGN:
    case TOKEN_STAR:    case TOKEN_STAR_ASSIGN:
    case TOKEN_SLASH:   case TOKEN_SLASH_ASSIGN:
    case TOKEN_PERCENT: case TOKEN_PERCENT_ASSIGN:
    case TOKEN_BIT_AND: case TOKEN_BIT_AND_ASSIGN:
    case TOKEN_BIT_OR:  case TOKEN_BIT_OR_ASSIGN:
    case TOKEN_BIT_XOR: case TOKEN_BIT_XOR_ASSIGN:
        return true;
    default:
        return false;
    }
}

static bool check_integer_operands(const Source *source, Token op,
                                   TypeId left, TypeId right) {
    const char *spelling = (const char *)&source->bytes[op.start];
    int length = (int)op.length;

    if ((left != TYPE_UNKNOWN && !is_integer(left)) ||
        (right != TYPE_UNKNOWN && !is_integer(right))) {
        fprintf(stderr, "%s:%zu:%zu: error: '%.*s' requires integer operands\n",
                source->path, op.line, op.column, length, spelling);
        return false;
    }
    if (left != TYPE_UNKNOWN && right != TYPE_UNKNOWN && left != right) {
        fprintf(stderr, "%s:%zu:%zu: error: '%.*s' has operands of different types: '%s' and '%s'\n",
                source->path, op.line, op.column, length, spelling,
                type_names[left], type_names[right]);
        return false;
    }
    return true;
}

static Expression *unsuffixed_integer(Function *function, size_t index) {
    Expression *node = &function->expressions.nodes[index];
    if (node->kind == EXPR_LEAF && node->token.kind == TOKEN_INTEGER &&
        node->token.suffix_type == TYPE_UNKNOWN) {
        return node;
    }
    return NULL;
}

static const Statement *block_result(const Block *block) {
    if (block->count == 0) {
        return NULL;
    }

    const Statement *last = &block->statements[block->count - 1];
    if (last->kind == STMT_RESULT) {
        return last;
    }
    return NULL;
}

// Unit is a value. Only paths that leave the expression cannot supply
// a result to its caller.
typedef enum {
    FLOW_VALUE,
    FLOW_EXITS
} ValueFlow;

static ValueFlow expression_flow(const Function *function, size_t index);

// Follow statements until control leaves the block or a final expression
// determines its result. The checker still checks unreachable statements.
static ValueFlow block_flow(const Function *function, const Block *block) {
    for (size_t i = 0; i < block->count; i++) {
        const Statement *statement = &block->statements[i];

        switch (statement->kind) {
        case STMT_RETURN:
        case STMT_BREAK:
        case STMT_CONTINUE:
            return FLOW_EXITS;

        case STMT_RESULT:
            return expression_flow(function, statement->value_index);

        case STMT_WHILE:
            // The condition runs even when the body runs zero times.
            if (expression_flow(function, statement->condition_index) == FLOW_EXITS) {
                return FLOW_EXITS;
            }
            break;

        case STMT_DECLARATION:
        case STMT_ASSIGNMENT:
        case STMT_DISCARD:
        case STMT_EXPRESSION:
            if (expression_flow(function, statement->value_index) == FLOW_EXITS) {
                return FLOW_EXITS;
            }
            break;
        }
    }

    // Reaching the end without a final expression supplies unit.
    return FLOW_VALUE;
}

static ValueFlow expression_flow(const Function *function, size_t index) {
    const Expression *node = &function->expressions.nodes[index];

    switch (node->kind) {
    case EXPR_TUPLE:
        for (size_t i = 0; i < node->tuple.count; i++) {
            ValueFlow flow = expression_flow(function, node->tuple.elements[i]);
            if (flow != FLOW_VALUE) return flow;
        }
        return FLOW_VALUE;
    case EXPR_PROJECT:
    case EXPR_MEMBER:
        return expression_flow(function, node->base_index);

    case EXPR_STRUCT:
    case EXPR_CALL: {
        ValueFlow flow = FLOW_VALUE;
        if (node->kind == EXPR_CALL) {
            flow = expression_flow(function, node->callee_index);
            if (flow != FLOW_VALUE) return flow;
        }
        for (size_t i = 0; i < node->argument_count; i++) {
            flow = expression_flow(function, node->arguments[i].value_index);
            if (flow != FLOW_VALUE) return flow;
        }
        return FLOW_VALUE;
    }

    case EXPR_ANONYMOUS_FUNCTION:
    case EXPR_UNIT:
    case EXPR_LEAF:
        return FLOW_VALUE;

    case EXPR_UNARY:
    case EXPR_CAST:
        return expression_flow(function, node->operand);

    case EXPR_BINARY: {
        ValueFlow left = expression_flow(function, node->left);
        if (left != FLOW_VALUE) {
            return left;
        }

        ValueFlow right = expression_flow(function, node->right);
        bool short_circuits = node->token.kind == TOKEN_AND || node->token.kind == TOKEN_OR;
        if (short_circuits && right == FLOW_EXITS) {
            // Skipping the right operand also gives a Boolean result.
            return FLOW_VALUE;
        }
        return right;
    }

    case EXPR_BLOCK:
        return block_flow(function, &node->block);

    case EXPR_IF:
        if (expression_flow(function, node->condition_index) == FLOW_EXITS) {
            return FLOW_EXITS;
        }
        // A missing else always leaves a path to the next expression.
        if (node->has_else &&
            expression_flow(function, node->then_index) == FLOW_EXITS &&
            expression_flow(function, node->else_index) == FLOW_EXITS) {
            return FLOW_EXITS;
        }
        return FLOW_VALUE;
    }

    abort();
}

// Can this expression still take its integer type from context? In 1 + x
// we may have to check x first, even though execution evaluates 1 first.
static bool needs_integer_type(Function *function, size_t index) {
    Expression *literal = unsuffixed_integer(function, index);
    if (literal != NULL) {
        return literal->type == TYPE_UNKNOWN;
    }

    const Expression *node = &function->expressions.nodes[index];
    if (node->kind == EXPR_UNARY && node->token.kind != TOKEN_NOT) {
        return needs_integer_type(function, node->operand);
    }
    if (node->kind == EXPR_IF && node->has_else) {
        ValueFlow then_flow = expression_flow(function, node->then_index);
        ValueFlow else_flow = expression_flow(function, node->else_index);

        if (then_flow == FLOW_EXITS) {
            return else_flow == FLOW_VALUE
                && needs_integer_type(function, node->else_index);
        }
        if (else_flow == FLOW_EXITS) {
            return then_flow == FLOW_VALUE
                && needs_integer_type(function, node->then_index);
        }

        return then_flow == FLOW_VALUE && else_flow == FLOW_VALUE
            && needs_integer_type(function, node->then_index)
            && needs_integer_type(function, node->else_index);
    }
    if (node->kind == EXPR_BLOCK) {
        const Statement *result = block_result(&node->block);
        return result != NULL && expression_flow(function, index) == FLOW_VALUE
            && needs_integer_type(function, result->value_index);
    }
    if (node->kind == EXPR_BINARY && is_shift(node->token.kind)) {
        return needs_integer_type(function, node->left);
    }
    if (node->kind == EXPR_BINARY && takes_matching_integers(node->token.kind)) {
        return needs_integer_type(function, node->left)
            && needs_integer_type(function, node->right);
    }
    return false;
}

static void supply_integer_type(Function *function, size_t index, TypeId type) {
    Expression *literal = unsuffixed_integer(function, index);
    if (literal != NULL) {
        literal->type = type;
        return;
    }

    const Expression *node = &function->expressions.nodes[index];
    if (node->kind == EXPR_UNARY && node->token.kind != TOKEN_NOT) {
        supply_integer_type(function, node->operand, type);
        return;
    }
    if (node->kind == EXPR_IF) {
        if (expression_flow(function, node->then_index) == FLOW_VALUE) {
            supply_integer_type(function, node->then_index, type);
        }
        if (expression_flow(function, node->else_index) == FLOW_VALUE) {
            supply_integer_type(function, node->else_index, type);
        }
        return;
    }
    if (node->kind == EXPR_BLOCK) {
        const Statement *result = block_result(&node->block);
        supply_integer_type(function, result->value_index, type);
        return;
    }
    supply_integer_type(function, node->left, type);
    if (!is_shift(node->token.kind)) {
        supply_integer_type(function, node->right, type);
    }
}

static bool visit_block(const Source *source, Function *function,
                        ActiveBindings *active, Block *block, TypeId expected,
                        size_t position);

static bool visit_expected_expression(const Source *source, Function *function,
                                      ActiveBindings *active, size_t index,
                                      TypeId expected, const char *role);

static bool check_shift(const Source *source, Function *function, ActiveBindings *active,
                        Token op, TypeId value_type, size_t count_index) {
    if (value_type != TYPE_UNKNOWN && !is_integer(value_type)) {
        fprintf(stderr, "%s:%zu:%zu: error: shift requires an integer value\n",
                source->path, op.line, op.column);
        return false;
    }
    return visit_expected_expression(source, function, active, count_index,
                                     TYPE_USIZE, "the shift count");
}

static TypeId operand_value_type(const Function *function, size_t index) {
    if (expression_flow(function, index) == FLOW_EXITS) {
        return TYPE_UNKNOWN;
    }
    return function->expressions.nodes[index].type;
}

static bool check_comparison_operands(const Source *source, Function *function,
                                      ActiveBindings *active, Expression *node) {
    size_t first = node->left;
    size_t second = node->right;
    if (needs_integer_type(function, first) && !needs_integer_type(function, second)) {
        first = node->right;
        second = node->left;
    }

    if (!visit_expected_expression(source, function, active, first,
                                   TYPE_UNKNOWN, "a comparison operand")) {
        return false;
    }
    TypeId first_type = operand_value_type(function, first);
    if (!visit_expected_expression(source, function, active, second,
                                   first_type, "a comparison operand")) {
        return false;
    }
    return true;
}

// Module tables are complete before checking any function body.
static bool same_spelling(const Sources *sources, Token a, Token b);

// All child types already have IDs. Role tokens may come from different files.
static bool same_signature(const Sources *sources, const Signature *a, const Signature *b) {
    if (a->abi != b->abi || a->is_unsafe != b->is_unsafe ||
        a->result != b->result || a->ordinary_count != b->ordinary_count ||
        a->count != b->count) return false;

    for (size_t i = 0; i < a->count; i++) {
        if (a->parameters[i] != b->parameters[i]) return false;
    }
    for (size_t i = 0; i < a->count - a->ordinary_count; i++) {
        if (!same_spelling(sources, a->roles[i], b->roles[i])) return false;
    }
    return true;
}

// Reserve the entry and any new description before publishing either.
// A structure already has its description in Program.
static bool reserve_type(TypeTable *table, TypeKind kind) {
    if (table->count > UINT32_MAX - FIRST_DYNAMIC) {
        fputs("too many types\n", stderr);
        return false;
    }
    if (table->count == table->capacity) {
        TypeEntry *items = grow_type_array(table->entries, &table->capacity, sizeof *items);
        if (!items) return false;
        table->entries = items;
    }
    if (kind == KIND_FUNCTION && table->signature_count == table->signature_capacity) {
        Signature *items = grow_type_array(table->signatures, &table->signature_capacity,
                                           sizeof *items);
        if (!items) return false;
        table->signatures = items;
    }
    if (kind == KIND_TUPLE && table->tuple_count == table->tuple_capacity) {
        AggregateType *items = grow_type_array(table->tuples, &table->tuple_capacity, sizeof *items);
        if (!items) return false;
        table->tuples = items;
    }
    return true;
}

// The caller resolves aliases and orders arguments. No fields are needed here.
static bool intern_structure(TypeTable *table, size_t declaration,
                             const TypeId *arguments, size_t count, TypeId *id) {
    if (declaration > UINT32_MAX || count > SIZE_MAX / sizeof *arguments) {
        fputs("structure type is too large\n", stderr);
        return false;
    }
    for (size_t i = 0; i < table->count; i++) {
        const TypeEntry *entry = &table->entries[i];
        if (entry->kind != KIND_STRUCTURE || entry->index != declaration ||
            entry->argument_count != count) continue;
        if (count && memcmp(entry->arguments, arguments, count * sizeof *arguments)) continue;
        *id = FIRST_DYNAMIC + (TypeId)i;
        return true;
    }

    TypeId *copy = NULL;
    if (count) {
        copy = malloc(count * sizeof *copy);
        if (!copy) {
            perror("malloc");
            return false;
        }
        memcpy(copy, arguments, count * sizeof *copy);
    }
    if (!reserve_type(table, KIND_STRUCTURE)) {
        free(copy);
        return false;
    }
    *id = FIRST_DYNAMIC + (TypeId)table->count;
    table->entries[table->count++] = (TypeEntry){
        .kind = KIND_STRUCTURE, .index = (uint32_t)declaration,
        .arguments = copy, .argument_count = count
    };
    return true;
}

static bool duplicate_name(const Source *source, const char *kind,
                           Token name, Token previous);

// A generic declaration has an open application over its own parameters.
static bool reserve_structures(Compilation *c) {
    TypeTable *table = &c->types;
    for (size_t i = 0; i < c->program.structure_count; i++) {
        Structure *decl = &c->program.structures[i];
        if (decl->type_parameter_count) {
            const Source *source = &c->sources.items[decl->name.source_id];
            if (decl->external_module.length)
                return declaration_error(source, decl->name, "external generic structures are not supported yet");
            size_t count = decl->type_parameter_count;
            decl->embedded = calloc(count, sizeof *decl->embedded);
            if (!decl->embedded) { perror("calloc"); return false; }
            decl->scope = (TypeScope){.count = count, .first = FIRST_DYNAMIC + (TypeId)table->count};
            for (size_t j = 0; j < count; j++) {
                TypeParameter *param = &decl->type_parameters[j];
                if (j && param->default_type == NO_TYPE_SYNTAX &&
                    decl->type_parameters[j - 1].default_type != NO_TYPE_SYNTAX)
                    return declaration_error(source, param->name, "required type parameter after a default");
                if (lookup_type(source, param->name) != TYPE_UNKNOWN)
                    return declaration_error(source, param->name, "a type parameter cannot name a primitive type");
                for (size_t k = 0; k < j; k++) {
                    Token prior = decl->type_parameters[k].name;
                    if (same_name(source, param->name, prior))
                        return duplicate_name(source, "type parameter", param->name, prior);
                }
                if (!reserve_type(table, KIND_PARAMETER)) return false;
                table->entries[table->count++] = (TypeEntry){.kind = KIND_PARAMETER, .parameter = param};
            }
            TypeId *args = calloc(count, sizeof *args);
            if (!args) { perror("calloc"); return false; }
            for (size_t j = 0; j < count; j++) args[j] = decl->scope.first + (TypeId)j;
            bool ok = intern_structure(table, i, args, count, &decl->id);
            free(args);
            if (!ok) return false;
            continue;
        }
        // Keep both descriptions for comparison after resolving field types.
        if (decl->external_module.length) {
            for (size_t j = 0; j < i; j++) {
                const Structure *older = &c->program.structures[j];
                if (same_spelling(&c->sources, decl->external_module, older->external_module) &&
                    same_spelling(&c->sources, decl->external_name, older->external_name)) {
                    decl->id = older->id;
                    break;
                }
            }
            if (decl->id) continue;
        }
        if (!intern_structure(table, i, NULL, 0, &decl->id)) return false;
    }
    return true;
}

static const Structure *structure_for(const Compilation *c, TypeId id) {
    const TypeEntry *entry = type_entry(&c->types, id);
    if (!entry || entry->kind != KIND_STRUCTURE) return NULL;
    return &c->program.structures[entry->index];
}

// Each interning function consumes its candidate, even on a match or failure.
static bool intern_signature(Compilation *c, Signature candidate, TypeId *id) {
    TypeTable *table = &c->types;
    for (size_t i = 0; i < table->count; i++) {
        TypeId existing = FIRST_DYNAMIC + (TypeId)i;
        const Signature *s = signature_for(table, existing);
        if (s && same_signature(&c->sources, s, &candidate)) {
            free_signature(&candidate);
            *id = existing;
            return true;
        }
    }
    if (!reserve_type(table, KIND_FUNCTION)) {
        free_signature(&candidate);
        return false;
    }
    *id = FIRST_DYNAMIC + (TypeId)table->count;
    TypeEntry entry = {.kind = KIND_FUNCTION, .index = (uint32_t)table->signature_count};
    table->signatures[table->signature_count++] = candidate;
    table->entries[table->count++] = entry;
    return true;
}

// Interning a tuple can precede resolution of a structure it contains.
// Finish those plans after checking containment and recording all fields.
static bool plan_components(TypeTable *table, AggregateType *shape) {
    // An empty record has no ranges. Every other completed plan has one per child.
    if (shape->ranges || !shape->count) return true;
    for (size_t i = 0; i < shape->count; i++) {
        const TypeEntry *entry = type_entry(table, shape->elements[i]);
        if (!entry || entry->kind == KIND_FUNCTION) continue;
        if (entry->kind == KIND_PARAMETER) return true; // Shape awaits substitution.
        if (entry->kind == KIND_STRUCTURE && !table->structure_shapes) return true;
        AggregateType *child = entry->kind == KIND_TUPLE ? &table->tuples[entry->index]
            : entry->argument_count ? entry->application : &table->structure_shapes[entry->index];
        if (!child || (entry->argument_count && entry->planning != STRUCT_COMPLETE))
            return true;
        if (!plan_components(table, child)) return false;
        // An unresolved structure can be nested several tuples deep.
        if (child->count && !child->ranges) return true;
    }
    shape->ranges = calloc(shape->count, sizeof *shape->ranges);
    if (!shape->ranges) {
        perror("calloc");
        return false;
    }
    size_t first = 0;
    for (size_t i = 0; i < shape->count; i++) {
        TypeId type = shape->elements[i];
        const AggregateType *child = aggregate_for(table, type);
        size_t count = type == TYPE_UNIT ? 0 : 1;
        if (child) count = child->component_count;
        if (count > SIZE_MAX - first) {
            fputs("aggregate has too many components\n", stderr);
            return false;
        }
        shape->ranges[i] = (ComponentRange){.first = first, .count = count};
        first += count;
    }
    shape->component_count = first;
    return true;
}

static bool intern_tuple(TypeTable *table, AggregateType candidate, TypeId *id) {
    if (!candidate.count) {
        free(candidate.elements);
        *id = TYPE_UNIT;
        return true;
    }
    // A missing expectation cannot become part of a checked type.
    for (size_t i = 0; i < candidate.count; i++) {
        TypeId child = candidate.elements[i];
        if (child == TYPE_UNKNOWN || (child >= FIRST_DYNAMIC && !type_entry(table, child))) {
            fputs("invalid tuple element type\n", stderr);
            free(candidate.elements);
            return false;
        }
        const TypeEntry *entry = type_entry(table, child);
        const AggregateType *nested = tuple_for(table, child);
        if (child != TYPE_UNIT && (!nested || nested->needs_test))
            candidate.needs_test = true;
        if ((entry && entry->kind == KIND_STRUCTURE) || (nested && nested->calls_equality))
            candidate.calls_equality = true;
    }
    for (size_t i = 0; i < table->count; i++) {
        TypeId existing = FIRST_DYNAMIC + (TypeId)i;
        const AggregateType *tuple = tuple_for(table, existing);
        if (!tuple || tuple->count != candidate.count) continue;
        size_t j = 0;
        while (j < tuple->count && tuple->elements[j] == candidate.elements[j]) j++;
        if (j == tuple->count) {
            free(candidate.elements);
            *id = existing;
            return true;
        }
    }
    if (!reserve_type(table, KIND_TUPLE) || !plan_components(table, &candidate)) {
        free(candidate.ranges);
        free(candidate.elements);
        return false;
    }
    *id = FIRST_DYNAMIC + (TypeId)table->count;
    TypeEntry entry = {.kind = KIND_TUPLE, .index = (uint32_t)table->tuple_count};
    table->tuples[table->tuple_count++] = candidate;
    table->entries[table->count++] = entry;
    return true;
}

// Reconstruct the checked spelling. Group a function result when either
// function has a context, so the printed type can be read back unambiguously.
static void write_checked_type(FILE *out, const Compilation *c, TypeId id);

static void write_result_type(FILE *out, const Compilation *c, TypeId id,
                              bool outer_context) {
    const Signature *result = signature_for(&c->types, id);
    bool group = result && (outer_context || result->ordinary_count < result->count);
    if (group) fputc('(', out);
    write_checked_type(out, c, id);
    if (group) fputc(')', out);
}

static void write_checked_type(FILE *out, const Compilation *c, TypeId id) {
    if (id > TYPE_UNKNOWN && id < FIRST_DYNAMIC) {
        fputs(type_names[id], out);
        return;
    }
    const TypeEntry *entry = type_entry(&c->types, id);
    if (entry && entry->kind == KIND_PARAMETER) {
        if (entry->parameter->is_self) {
            fputs("Self", out);
            return;
        }
        Token name = entry->parameter->name;
        fwrite(c->sources.items[name.source_id].bytes + name.start, 1, name.length, out);
        return;
    }
    const Structure *decl = structure_for(c, id);
    if (decl) {
        Token name = decl->interface_name.length ? decl->interface_name : decl->name;
        fwrite(c->sources.items[name.source_id].bytes + name.start, 1, name.length, out);
        if (entry->argument_count) {
            fputc('[', out);
            for (size_t i = 0; i < entry->argument_count; i++) {
                if (i) fputs(", ", out);
                write_checked_type(out, c, entry->arguments[i]);
            }
            fputc(']', out);
        }
        return;
    }
    const AggregateType *tuple = tuple_for(&c->types, id);
    if (tuple) {
        fputc('(', out);
        for (size_t i = 0; i < tuple->count; i++) {
            if (i) fputs(", ", out);
            write_checked_type(out, c, tuple->elements[i]);
        }
        if (tuple->count == 1) fputc(',', out);
        fputc(')', out);
        return;
    }
    const Signature *s = signature_for(&c->types, id);
    if (!s) {
        fputs("<unknown>", out);
        return;
    }
    if (s->is_unsafe) fputs("unsafe ", out);
    if (s->abi == ABI_C) fputs("abi \"c\" ", out);
    fputs("fn(", out);
    for (size_t i = 0; i < s->ordinary_count; i++) {
        if (i) fputs(", ", out);
        write_checked_type(out, c, s->parameters[i]);
    }
    fputs(") -> ", out);
    write_result_type(out, c, s->result, s->ordinary_count < s->count);
    if (s->ordinary_count == s->count) return;

    fputs(" with (", out);
    for (size_t i = s->ordinary_count; i < s->count; i++) {
        if (i != s->ordinary_count) fputs(", ", out);
        Token role = s->roles[i - s->ordinary_count];
        const Source *source = &c->sources.items[role.source_id];
        fwrite(source->bytes + role.start, 1, role.length, out);
        fputs(": ", out);
        write_checked_type(out, c, s->parameters[i]);
    }
    fputc(')', out);
}

static const ModuleName *find_module_name(const Sources *sources,
                                          const Module *module, Token name);

static bool call_error(const Sources *sources, Token at, const char *message, Token name) {
    const Source *file = &sources->items[at.source_id];
    const Source *spelling = &sources->items[name.source_id];
    fprintf(stderr, "%s:%zu:%zu: error: %s '", file->path, at.line, at.column, message);
    fwrite(&spelling->bytes[name.start], 1, name.length, stderr);
    fputs("'\n", stderr);
    return false;
}

// An enclosing local hides the module name even when we cannot capture it.
static bool check_capture(const ActiveBindings *active, Token name) {
    const Sources *sources = &active->compilation->sources;
    const Source *source = &sources->items[name.source_id];
    for (const ScopeLink *scope = active->outer; scope; scope = scope->outer) {
        size_t index;
        if (find_binding(source, scope->bindings, scope->active, name, &index)) {
            call_error(sources, name, "anonymous function cannot capture", name);
            name_location(sources, scope->bindings->items[index].name,
                          "note: enclosing binding declared here\n");
            return false;
        }
    }
    return true;
}

// Only unqualified names can fall back to the automatic core.
static const ModuleName *visible_name(const Compilation *c, size_t module_id,
                                      Token name, bool qualified) {
    const ModuleName *entry = find_module_name(&c->sources, &c->modules.items[module_id], name);
    if (!entry && !qualified && c->has_core) {
        entry = find_module_name(&c->sources, &c->modules.items[c->core_id], name);
        if (entry && !entry->is_public) entry = NULL;
    }
    return entry;
}

static bool is_type_name(const ModuleName *entry) {
    return entry->kind == NAME_STRUCTURE || entry->kind == NAME_PRIMITIVE;
}

static TypeId owner_type(const Compilation *c, const ModuleName *owner) {
    if (owner->kind == NAME_PRIMITIVE) return (TypeId)owner->target;
    return c->program.structures[owner->target].id;
}

static const ModuleName *associated_name(const Sources *sources, const TypeMembers *members,
                                          Token name) {
    for (size_t i = 0; i < members->count; i++) {
        const ModuleName *member = &members->items[i];
        if (same_spelling(sources, member->name, name)) return member;
    }
    return NULL;
}

static const ModuleName *type_member(const Compilation *c, TypeId type, Token name) {
    if (type < FIRST_DYNAMIC)
        return associated_name(&c->sources, &c->primitives[type].members, name);
    const Structure *decl = structure_for(c, type);
    if (!decl) return NULL;
    for (size_t i = 0; i < decl->members.count; i++) {
        const ModuleName *member = &decl->members.items[i];
        if (member->exact_owner && member->exact_owner != type) continue;
        if (same_spelling(&c->sources, member->name, name)) return member;
    }
    return NULL;
}

// Self is local to the enclosing impl, including its nested function bodies.
static const ModuleName *scope_name(const Compilation *c, const Function *scope, Token name) {
    if (scope->impl_id && spelling_equals(&c->sources.items[name.source_id], &name, "Self"))
        return c->program.impls[scope->impl_id - 1].owner;
    return visible_name(c, scope->module_id, name, false);
}

// An existing module alias such as i32 keeps its meaning in expressions.
static const ModuleName *qualifier_name(const Compilation *c, const Function *scope, Token name) {
    const ModuleName *entry = scope_name(c, scope, name);
    if (entry) return entry;
    TypeId type = lookup_type(&c->sources.items[name.source_id], name);
    return type == TYPE_UNKNOWN ? NULL : &c->primitives[type].qualifier;
}

// Classify a prefix without executing it. A namespace can lead to another
// namespace or to a type. Selecting a constant from a type yields a value.
static const ModuleName *name_prefix(const Function *scope, const ActiveBindings *active,
                                     const Expression *node) {
    const Compilation *c = active->compilation;
    if (node->kind == EXPR_MEMBER) {
        const Expression *left = &scope->expressions.nodes[node->base_index];
        const ModuleName *prefix = name_prefix(scope, active, left);
        if (!prefix || prefix->kind != NAME_NAMESPACE) return NULL;
        return visible_name(c, prefix->target, node->token, true);
    }
    if (node->kind != EXPR_LEAF || node->token.kind != TOKEN_IDENTIFIER) return NULL;
    const Source *source = &c->sources.items[node->token.source_id];
    size_t binding;
    if (find_binding(source, &scope->bindings, active, node->token, &binding)) return NULL;
    return qualifier_name(c, scope, node->token);
}

static bool selects_from_value(const Function *scope, const ActiveBindings *active,
                          const Expression *node) {
    if (node->kind != EXPR_MEMBER) return false;
    const Expression *base = &scope->expressions.nodes[node->base_index];
    const ModuleName *prefix = name_prefix(scope, active, base);
    return !prefix || (prefix->kind != NAME_NAMESPACE && prefix->kind != NAME_TRAIT &&
                       !is_type_name(prefix));
}

// Written types and literal heads follow the same path. A prefix must
// name a module, and only the first name can use a private binding.
static const ModuleName *type_step(const Compilation *c, size_t module_id, Token name,
                                   const ModuleName *prefix, Token preceding) {
    const Sources *sources = &c->sources;
    bool qualified = prefix != NULL;
    if (qualified) {
        if (prefix->kind != NAME_NAMESPACE) {
            call_error(sources, preceding, "expected a namespace, found", preceding);
            return NULL;
        }
        module_id = prefix->target;
    }
    const ModuleName *entry = visible_name(c, module_id, name, qualified);
    if (!entry) {
        call_error(sources, name, "unknown type", name);
        return NULL;
    }
    if (qualified && !entry->is_public) {
        call_error(sources, name, "private name", name);
        name_location(sources, entry->site, "note: bound privately here\n");
        return NULL;
    }
    return entry;
}

static const ModuleName *type_path(const Compilation *c, size_t module_id,
                                   const TypeSyntax *node) {
    if (node->kind == TYPE_SYNTAX_NAME && node->self_impl)
        return c->program.impls[node->self_impl - 1].owner;
    if (node->kind != TYPE_SYNTAX_QUALIFIED)
        return type_step(c, module_id, node->first, NULL, (Token){0});
    const TypeSyntax *left = type_node(&c->program.types, node->child);
    const ModuleName *prefix = type_path(c, module_id, left);
    if (!prefix) return NULL;
    return type_step(c, module_id, node->last, prefix, left->last);
}

static const ModuleName *literal_path(const Compilation *c, const Function *scope,
                                      const Expression *node) {
    if (node->kind == EXPR_LEAF) {
        const ModuleName *entry = scope_name(c, scope, node->token);
        if (!entry) call_error(&c->sources, node->token, "unknown type", node->token);
        return entry;
    }
    const Expression *left = &scope->expressions.nodes[node->base_index];
    const ModuleName *prefix = literal_path(c, scope, left);
    if (!prefix) return NULL;
    return type_step(c, scope->module_id, node->token, prefix, left->token);
}

// Several core files can contribute to a primitive. Privacy follows the
// individual declaration, just as it does for a normal file module.
static bool check_member_access(const Sources *sources, Token at, const ModuleName *entry) {
    if (entry->is_public || at.source_id == entry->site.source_id) return true;
    call_error(sources, at, "private associated name", at);
    name_location(sources, entry->site, "note: member declared here\n");
    return false;
}

// A namespace crosses a module boundary. Check access to each member
// where it was declared, including a member reached through Self.
static bool resolve_module_name(const Function *scope, const ActiveBindings *active,
                                const Expression *node, NameUse use,
                                const ModuleName **result) {
    const Compilation *c = active->compilation;
    const Sources *sources = &c->sources;
    const Module *modules = c->modules.items;
    Token name = node->token;
    const ModuleName *entry;

    if (node->kind == EXPR_MEMBER) {
        const Expression *left = &scope->expressions.nodes[node->base_index];
        const ModuleName *base;
        if (!resolve_module_name(scope, active, left, USE_PREFIX, &base)) return false;
        if (base->kind == NAME_TRAIT)
            return call_error(sources, name, "expected a trait function, found", name);
        if (is_type_name(base)) {
            TypeId owner;
            if (!resolve_member_owner(active->compilation, scope, base, left, &owner)) return false;
            entry = type_member(c, owner, name);
            if (!entry) return call_error(sources, name, "unknown associated name", name);
            if (!check_member_access(sources, name, entry)) return false;
        } else {
            entry = find_module_name(sources, &modules[base->target], name);
            if (!entry) return call_error(sources, name, "unknown member", name);
            if (!entry->is_public) {
                call_error(sources, name, "private name", name);
                name_location(sources, entry->site, "note: bound privately here\n");
                return false;
            }
        }
    } else if (node->kind == EXPR_LEAF && name.kind == TOKEN_IDENTIFIER) {
        const Source *source = &sources->items[name.source_id];
        size_t binding;
        // resolve_name already searched local bindings for values and calls.
        if (use == USE_PREFIX &&
            find_binding(source, &scope->bindings, active, name, &binding)) {
            call_error(sources, name, "cannot use local binding as a namespace", name);
            name_location(sources, scope->bindings.items[binding].name,
                          "note: local binding declared here\n");
            return false;
        }
        if (!check_capture(active, name)) return false;

        entry = use == USE_PREFIX ? qualifier_name(c, scope, name) : scope_name(c, scope, name);
        if (!entry) {
            // Parameters are absent from a default's scope. Use their names
            // only to explain a failed lookup after trying visible declarations.
            const Function *owner = active->default_owner;
            if (owner) {
                for (size_t i = 0; i < owner->parameter_count; i++) {
                    if (same_name(source, name, owner->parameters[i].name))
                        return call_error(sources, name, "a default cannot read parameter", name);
                }
            }
            const char *message = "unknown name";
            if (use == USE_PREFIX) message = "unknown namespace";
            if (use == USE_CALLEE) message = "unknown function";
            return call_error(sources, name, message, name);
        }
    } else if (node->kind == EXPR_CALL) {
        return call_error(sources, name, "cannot access members of the result of", name);
    } else {
        return call_error(sources, name, "expected a function or namespace name, found", name);
    }

    if (entry->kind == NAME_TRAIT) {
        if (use != USE_PREFIX)
            return call_error(sources, name, "expected a value, found trait", name);
        *result = entry;
        return true;
    }
    if (use == USE_PREFIX && node->type_argument_count && entry->kind != NAME_STRUCTURE)
        return reject_type_arguments(&sources->items[name.source_id], node);
    if (is_type_name(entry) && use == USE_PREFIX) {
        *result = entry;
        return true;
    }
    if (is_type_name(entry)) {
        const char *message = "expected a value, found type";
        if (use == USE_CALLEE)
            message = entry->kind == NAME_STRUCTURE
                ? "cannot call a structure, use braces to construct" : "cannot call a primitive type";
        return call_error(sources, name, message, name);
    }
    if (use == USE_PREFIX && entry->kind != NAME_NAMESPACE) {
        if (entry->kind == NAME_CONSTANT) {
            const ModuleConstant *constant = &c->program.constants[entry->target];
            call_error(sources, name, "cannot use module constant as a namespace", name);
            name_location(sources, constant->declaration.name, "note: constant declared here\n");
            return false;
        }
        return call_error(sources, name, "cannot use function as a namespace", name);
    }
    if (use != USE_PREFIX && entry->kind == NAME_NAMESPACE) {
        const char *message = use == USE_CALLEE
            ? "cannot call namespace" : "cannot use namespace as a value";
        return call_error(sources, name, message, name);
    }
    *result = entry;
    return true;
}

// The receiver precedes the first count written arguments.
static bool supplied(const Expression *call, size_t count, size_t parameter_index) {
    if (call->has_receiver && parameter_index == 0) return true;
    for (size_t i = 0; i < count; i++) {
        if (call->arguments[i].parameter_index == parameter_index) return true;
    }
    return false;
}

// Only providers in this function are eligible. Skip ordinary locals.
static bool find_provider(const Function *caller, const ActiveBindings *active,
                          Token name, size_t *index) {
    const Sources *sources = &active->compilation->sources;
    for (size_t i = active->count; i > 0; i--) {
        size_t candidate = active->indices[i - 1];
        const Binding *binding = &caller->bindings.items[candidate];
        if (binding->is_contextual && same_spelling(sources, binding->name, name)) {
            *index = candidate;
            return true;
        }
    }
    return false;
}

static void note_context_parameter(const Compilation *c, const Parameter *parameter) {
    Token name = parameter->name;
    fprintf(stderr, "%s:%zu:%zu: note: contextual parameter requires '",
            c->sources.items[name.source_id].path, name.line, name.column);
    write_checked_type(stderr, c, parameter->type_kind);
    fputs("' here\n", stderr);
}

static bool check_syscall_word(const Source *source, Function *caller,
                               ActiveBindings *active, Argument *argument) {
    size_t index = argument->value_index;
    if (!visit_expected_expression(source, caller, active, index,
                                   TYPE_UNKNOWN, "a system call argument")) return false;
    if (expression_flow(caller, index) == FLOW_EXITS) return true;

    const Expression *value = &caller->expressions.nodes[index];
    Token at = value->token;
    TypeId type = value->type;
    if (!is_integer(type)) {
        fprintf(stderr, "%s:%zu:%zu: error: expected an integer system call argument\n",
                source->path, at.line, at.column);
        return false;
    }
    if (value_width(type) > LINUX_X64_WORD_BITS) {
        fprintf(stderr, "%s:%zu:%zu: error: '%s' is wider than one system call word\n",
                source->path, at.line, at.column, type_names[type]);
        return false;
    }

    // Convert only the result. The expression keeps its original arithmetic type.
    argument->word_type = is_signed_integer(type) ? TYPE_I64 : TYPE_USIZE;
    return true;
}

static Function *trait_requirement(const Sources *sources, const Trait *trait, Token name) {
    for (size_t i = 0; i < trait->count; i++)
        if (same_spelling(sources, trait->requirements[i].name, name))
            return &trait->requirements[i];
    return NULL;
}

// A bound can supply a header even when there is no concrete target yet.
static const Function *checked_callee(const Compilation *c, const Expression *call) {
    if (call->bound_trait)
        return trait_requirement(&c->sources, call->bound_trait, call->token);
    return checked_function(&c->program, call->function_index);
}

// The role tokens in a shared signature can come from another file.
// Only a direct call has a particular declaration to point to.
static void note_context_requirement(const Compilation *c, const Function *caller,
                                     const Expression *call, size_t slot, TypeId required) {
    if (call->is_indirect) {
        TypeId type = caller->expressions.nodes[call->callee_index].type;
        name_location(&c->sources, call->token, "note: function value has type '");
        write_checked_type(stderr, c, type);
        fputs("'\n", stderr);
    } else {
        const Function *fn = checked_callee(c, call);
        Parameter parameter = call_header(fn)->parameters[slot];
        parameter.type_kind = required; // The caller may have substituted another type.
        note_context_parameter(c, &parameter);
    }
}

// Select each override or provider once, using only names and positions.
// During inference their types supply evidence for the eventual signature.
static bool match_context_arguments(const Source *source, Function *caller,
                                    ActiveBindings *active, Expression *call, Signature sig) {
    const Compilation *c = active->compilation;
    const Sources *sources = &c->sources;
    size_t first = sig.ordinary_count;
    size_t next = first;
    bool saw_named = false;

    // Explicit arguments stay in source order, even if their slots are reversed.
    for (size_t i = call->ordinary_argument_count; i < call->argument_count; i++) {
        Argument *arg = &call->arguments[i];
        Token at = caller->expressions.nodes[arg->value_index].token;
        size_t slot;
        if (arg->named) {
            saw_named = true;
            at = arg->label;
            slot = first;
            while (slot < sig.count && !same_spelling(sources, at, sig.roles[slot - first]))
                slot++;
            if (slot == sig.count)
                return call_error(sources, at, "unknown contextual parameter", at);
        } else {
            if (saw_named) {
                if (call->is_indirect)
                    return declaration_error(source, at, "positional argument after named argument");
                return call_error(sources, at, "positional argument after named argument in call to",
                                  call->token);
            }
            if (next == sig.count) {
                if (call->is_indirect)
                    return declaration_error(source, at, "too many contextual arguments");
                return call_error(sources, at, "too many contextual arguments for", call->token);
            }
            slot = next++;
        }
        if (supplied(call, i, slot))
            return call_error(sources, at, "duplicate argument for", sig.roles[slot - first]);
        arg->parameter_index = slot;
    }

    // Record the provider's binding now. Lowering will read it after all
    // explicit argument expressions have run.
    for (size_t slot = first; slot < sig.count; slot++) {
        if (supplied(call, call->argument_count, slot)) continue;
        Token role = sig.roles[slot - first];
        size_t index;
        if (!find_provider(caller, active, role, &index)) {
            if (!call->is_indirect) {
                const Function *fn = checked_callee(c, call);
                if (call_header(fn)->parameters[slot].has_default) continue;
            }
            call_error(sources, call->token, "missing contextual argument for", role);
            note_context_requirement(c, caller, call, slot, sig.parameters[slot]);
            return false;
        }

        if (!call->forwarded) {
            call->forwarded = calloc(sig.count - first, sizeof *call->forwarded);
            if (!call->forwarded) {
                perror("calloc");
                return false;
            }
        }
        call->forwarded[call->forwarded_count++] = (ForwardedArgument){
            .parameter_index = slot, .binding_index = index
        };
    }
    return true;
}

// Fixed signatures already tell us the type required at each position.
static bool check_context_arguments(const Source *source, Function *caller,
                                    ActiveBindings *active, Expression *call, Signature sig) {
    if (!match_context_arguments(source, caller, active, call, sig)) return false;
    const Compilation *c = active->compilation;
    const Sources *sources = &c->sources;
    for (size_t i = call->ordinary_argument_count; i < call->argument_count; i++) {
        Argument arg = call->arguments[i];
        if (!visit_expected_expression(source, caller, active, arg.value_index,
                                       sig.parameters[arg.parameter_index], "the argument"))
            return false;
    }
    for (size_t i = 0; i < call->forwarded_count; i++) {
        ForwardedArgument arg = call->forwarded[i];
        size_t slot = arg.parameter_index;
        Token role = sig.roles[slot - sig.ordinary_count];
        const Binding *binding = &caller->bindings.items[arg.binding_index];
        if (binding->type != sig.parameters[slot]) {
            call_error(sources, call->token, "incompatible context for", role);
            fprintf(stderr, "%s:%zu:%zu: note: provider has type '",
                    source->path, binding->name.line, binding->name.column);
            write_checked_type(stderr, c, binding->type);
            fputs("'\n", stderr);
            note_context_requirement(c, caller, call, slot, sig.parameters[slot]);
            return false;
        }
    }
    return true;
}

// Match positions and labels without checking expressions or reordering them.
static bool match_ordinary_arguments(const Function *caller,
                                     const Compilation *c, Expression *call,
                                     const Function *callee) {
    const Sources *sources = &c->sources;
    size_t end = callee->ordinary_parameter_count;
    size_t next = call->has_receiver ? 1 : 0;
    bool saw_named = false;
    for (size_t i = 0; i < call->ordinary_argument_count; i++) {
        Argument *argument = &call->arguments[i];
        Token at = caller->expressions.nodes[argument->value_index].token;
        size_t slot;
        if (argument->named) {
            saw_named = true;
            at = argument->label;
            slot = 0;
            while (slot < end && !same_spelling(sources, at, callee->parameters[slot].name)) {
                slot++;
            }
            if (slot == end) return call_error(sources, at, "unknown parameter", at);
        } else {
            if (saw_named) {
                return call_error(sources, at, "positional argument after named argument in call to",
                                  call->token);
            }
            if (next == end && callee->intrinsic_kind == INTRINSIC_LINUX_SYSCALL) {
                if (i - end >= LINUX_X64_MAX_WORDS) {
                    return call_error(sources, at, "at most six words may follow the number in",
                                      call->token);
                }
                argument->parameter_index = SIZE_MAX;
                continue;
            }
            if (next == end) return call_error(sources, at, "too many arguments for", call->token);
            slot = next++;
        }

        const Parameter *parameter = &callee->parameters[slot];
        if (supplied(call, i, slot)) {
            return call_error(sources, at, "duplicate argument for", parameter->name);
        }
        argument->parameter_index = slot;
    }

    for (size_t i = 0; i < end; i++) {
        const Parameter *parameter = &callee->parameters[i];
        if (!supplied(call, call->ordinary_argument_count, i) && !parameter->has_default)
            return call_error(sources, call->token, "missing argument for", parameter->name);
    }
    return true;
}

static bool infer_call(const Source *source, Function *caller, ActiveBindings *active,
                       Expression *call, TypeId expected);

static bool check_direct_call(const Source *source, Function *caller,
                              ActiveBindings *active, Expression *call, TypeId expected,
                              const Argument *checked) {
    Compilation *c = active->compilation;
    const Sources *sources = &c->sources;
    const Function *callee = checked_callee(c, call);
    if (callee->is_unsafe && !active->allow_unsafe) {
        call_error(sources, call->token, "call to unsafe function", call->token);
        Token name = callee->name;
        fprintf(stderr, "%s:%zu:%zu: note: function declared unsafe here\n",
                sources->items[name.source_id].path, name.line, name.column);
        fputs("help: verify the safety requirements before using an unsafe block\n",
              stderr);
        return false;
    }

    if (!match_ordinary_arguments(caller, c, call, call_header(callee))) return false;
    Expression *name = &caller->expressions.nodes[call->callee_index];
    bool infer = is_template(callee) && !name->type;
    if (infer) {
        if (!infer_call(source, caller, active, call, expected)) return false;
        callee = checked_callee(c, call);
    }

    // For an abstract call the declaration supplies labels and defaults,
    // while the reference supplies the signature after substitution.
    Signature applied = {0};
    if (is_template(callee)) {
        TypeId type = caller->expressions.nodes[call->callee_index].type;
        const Signature *sig = signature_for(&active->compilation->types, type);
        if (!sig) return declaration_error(source, call->token, "missing generic signature");
        applied = *sig; // A nested argument can grow the signature table.
    }
    call->type = is_template(callee) ? applied.result : callee->result_kind;
    // Inference has already checked both lists and selected the providers.
    if (infer) return true;
    size_t end = callee->ordinary_parameter_count;
    for (size_t i = 0; i < call->ordinary_argument_count; i++) {
        Argument *arg = &call->arguments[i];
        size_t slot = arg->parameter_index;
        if (slot == SIZE_MAX) {
            if (!check_syscall_word(source, caller, active, arg)) return false;
            continue;
        }
        TypeId type = is_template(callee) ? applied.parameters[slot]
                                          : callee->parameters[slot].type_kind;
        if (arg == checked) continue; // Already matched to infer the trait's Self.
        if (!visit_expected_expression(source, caller, active, arg->value_index,
                                       type, "the argument")) return false;
    }

    // A variadic builtin has no fixed signature and takes no context.
    if (end == callee->parameter_count) {
        if (call->ordinary_argument_count == call->argument_count) return true;
        const Argument *arg = &call->arguments[call->ordinary_argument_count];
        if (arg->named)
            return call_error(sources, arg->label, "unknown contextual parameter", arg->label);
        Token at = caller->expressions.nodes[arg->value_index].token;
        return call_error(sources, at, "too many contextual arguments for", call->token);
    }
    if (is_template(callee))
        return check_context_arguments(source, caller, active, call, applied);
    const Signature *sig = signature_for(&active->compilation->types, callee->signature_id);
    if (!sig) return declaration_error(source, call->token, "missing function signature");
    return check_context_arguments(source, caller, active, call, *sig);
}

static bool check_module_constant(Compilation *compilation,
                                  ModuleConstant *constant, Token use, size_t depth);

static bool infer_reference(Compilation *c, const Function *caller,
                            Expression *name, TypeId expected);

static const ModuleName *trait_prefix(const Function *fn, const ActiveBindings *active,
                                      const Expression *node) {
    if (node->kind != EXPR_MEMBER) return NULL;
    const ModuleName *prefix = name_prefix(fn, active, &fn->expressions.nodes[node->base_index]);
    return prefix && prefix->kind == NAME_TRAIT ? prefix : NULL;
}

// Recognise a type parameter used as a qualifier, including T.zero().
// A local binding of the same spelling still denotes a value.
static const TypeParameter *parameter_prefix(const Function *fn, const ActiveBindings *active,
                                             const Expression *node, TypeId *type) {
    if (node->kind != EXPR_MEMBER || !fn->type_scope.count) return NULL;
    const Expression *base = &fn->expressions.nodes[node->base_index];
    if (base->kind != EXPR_LEAF || base->token.kind != TOKEN_IDENTIFIER) return NULL;
    const Compilation *c = active->compilation;
    size_t binding;
    if (find_binding(&c->sources.items[base->token.source_id], &fn->bindings,
                     active, base->token, &binding)) return NULL;
    for (size_t i = 0; i < fn->type_scope.count; i++) {
        TypeId id = fn->type_scope.first + (TypeId)i;
        const TypeParameter *p = type_entry(&c->types, id)->parameter;
        if (p->is_self || !same_spelling(&c->sources, base->token, p->name)) continue;
        if (type) *type = fn->type_scope.arguments ? fn->type_scope.arguments[i] : id;
        return p;
    }
    return NULL;
}

static bool select_trait_function(const Source *source, Function *caller, ActiveBindings *active,
                                  Expression *node, Expression *call, TypeId expected);

// A named function can be called directly or used as a value. A module
// constant has to be checked before we know whether its value is callable.
static bool check_named_expression(const Source *source, Function *scope,
                                   ActiveBindings *active, Expression *node, NameUse use,
                                   TypeId expected) {
    if (use == USE_VALUE && trait_prefix(scope, active, node))
        return select_trait_function(source, scope, active, node, NULL, expected);
    if (!resolve_name(source, scope, active, node, use)) return false;
    Compilation *c = active->compilation;
    if (node->is_function_ref && use == USE_VALUE) {
        const Function *decl = checked_function(&c->program, node->function_index);
        if (!node->type && decl->type_parameter_count &&
            !infer_reference(c, scope, node, expected)) return false;
        if (node->type == TYPE_UNKNOWN) {
            call_error(&c->sources, node->token,
                       "cannot take a function value of variadic builtin", node->token);
            fputs("help: wrap the operation in a function with a fixed signature\n", stderr);
            return false;
        }
        const Function *fn = checked_function(&c->program, node->function_index);
        BodyPlan plan = implementation_plan(fn->implementation, fn->intrinsic_kind);
        if (plan != BODY_LOCAL && plan != BODY_EXTERNAL)
            return call_error(&c->sources, node->token,
                              "no callable implementation for", node->token);
    }
    if (node->is_module_constant) {
        ModuleConstant *constant = &c->program.constants[node->constant_index];
        if (constant->scope.owner_count)
            return apply_constant(c, scope, node, active->constant_depth);
        if (constant->scope.result_kind == TYPE_UNKNOWN &&
            !check_module_constant(c, constant, node->token, active->constant_depth)) {
            return false;
        }
        node->type = constant->scope.result_kind;
    }
    return true;
}

// Copy the header. Checking an argument can grow the signature table, but
// the input arrays owned by each entry stay in place.
static bool prepare_shape(Compilation *c, TypeId id, size_t depth);

static bool check_indirect_call(const Source *source, Function *caller,
                                ActiveBindings *active, Expression *call, Signature sig) {
    call->is_indirect = true;
    call->type = sig.result;
    if (sig.is_unsafe && !active->allow_unsafe)
        return declaration_error(source, call->token,
                                 "calling an unsafe function value requires an unsafe block");
    if (sig.ordinary_count == sig.count && call->ordinary_argument_count < call->argument_count)
        return declaration_error(source, call->token,
                                 "this function type has no contextual parameters");

    // A stored callback needs only an address. Calling it is the point at
    // which we need storage for its actual inputs and result.
    if (!prepare_shape(active->compilation, sig.result, 0)) return false;
    for (size_t i = 0; i < sig.count; i++)
        if (!prepare_shape(active->compilation, sig.parameters[i], 0)) return false;
    for (size_t i = 0; i < call->ordinary_argument_count; i++) {
        Argument *arg = &call->arguments[i];
        if (arg->named)
            return declaration_error(source, arg->label,
                                     "ordinary arguments through a function value must be positional");
        if (i >= sig.ordinary_count) {
            Token at = caller->expressions.nodes[arg->value_index].token;
            return declaration_error(source, at, "too many arguments for function value");
        }
        arg->parameter_index = i;
        if (!visit_expected_expression(source, caller, active, arg->value_index,
                                       sig.parameters[i], "the argument")) return false;
    }
    if (call->ordinary_argument_count < sig.ordinary_count) {
        Token at = call->token;
        fprintf(stderr, "%s:%zu:%zu: error: function value expects %zu ordinary %s, got %zu\n",
                source->path, at.line, at.column, sig.ordinary_count,
                sig.ordinary_count == 1 ? "argument" : "arguments", call->ordinary_argument_count);
        return false;
    }
    return check_context_arguments(source, caller, active, call, sig);
}

static bool check_projection(const Source *source, Function *function,
                             ActiveBindings *active, Expression *node, Expression *call);

// Resolve the expression before deciding which argument rules apply.
static bool check_layout_query(Compilation *c, Function *caller, Expression *call,
                               const Function *fn);

static bool check_call(const Source *source, Function *caller,
                       ActiveBindings *active, Expression *call, TypeId expected) {
    Expression *callee = &caller->expressions.nodes[call->callee_index];
    if (trait_prefix(caller, active, callee) || parameter_prefix(caller, active, callee, NULL))
        return select_trait_function(source, caller, active, callee, call, expected);
    if (selects_from_value(caller, active, callee)) {
        if (!check_projection(source, caller, active, callee, call)) return false;
        if (call->has_receiver) return check_direct_call(source, caller, active, call, expected, NULL);
    } else if (is_name_expression(callee)) {
        if (!check_named_expression(source, caller, active, callee, USE_CALLEE, TYPE_UNKNOWN)) return false;
        if (callee->is_function_ref) {
            call->function_index = callee->function_index;
            const Function *fn = checked_function(&active->compilation->program, call->function_index);
            if (is_layout_query(fn->intrinsic_kind))
                return check_layout_query(active->compilation, caller, call, fn);
            return check_direct_call(source, caller, active, call, expected, NULL);
        }
    } else if (!visit_expected_expression(source, caller, active, call->callee_index,
                                          TYPE_UNKNOWN, "the callee")) {
        return false;
    }

    const Compilation *c = active->compilation;
    const Signature *sig = signature_for(&c->types, callee->type);
    if (sig) return check_indirect_call(source, caller, active, call, *sig);

    Token at = call->token;
    fprintf(stderr, "%s:%zu:%zu: error: cannot call a value of type '",
            source->path, at.line, at.column);
    write_checked_type(stderr, c, callee->type);
    fputs("'\n", stderr);
    if (callee->is_module_constant) {
        const ModuleConstant *constant = constant_at(&c->program, callee->constant_index);
        name_location(&c->sources, constant->declaration.name, "note: constant declared here\n");
    } else if (callee->kind == EXPR_LEAF && callee->token.kind == TOKEN_IDENTIFIER) {
        Token name = caller->bindings.items[callee->binding_index].name;
        name_location(&c->sources, name, "note: local binding declared here\n");
    }
    return false;
}

static const TypeSyntax *ungroup_type(const TypeNodes *types, TypeSyntaxIndex index) {
    const TypeSyntax *node = type_node(types, index);
    while (node->kind == TYPE_SYNTAX_GROUP) node = type_node(types, node->child);
    return node;
}

static TypeId type_from_syntax(const Source *source, const TypeSyntax *node) {
    if (node->kind == TYPE_SYNTAX_UNIT) return TYPE_UNIT;
    if (node->kind == TYPE_SYNTAX_NAME) return lookup_type(source, node->first);
    return TYPE_UNKNOWN;
}

static bool check_expected_type(const Compilation *c, Token at, TypeId expected,
                                TypeId actual, const char *role) {
    if (expected == TYPE_UNKNOWN || actual == TYPE_UNKNOWN || actual == expected)
        return true;

    const Source *source = &c->sources.items[at.source_id];
    fprintf(stderr, "%s:%zu:%zu: error: expected '", source->path, at.line, at.column);
    write_checked_type(stderr, c, expected);
    fprintf(stderr, "' as %s, found '", role);
    write_checked_type(stderr, c, actual);
    fputs("'\n", stderr);
    return false;
}

static bool check_anonymous_function(const Function *parent, const ActiveBindings *active,
                                     Expression *node, const Signature *expected);

static bool check_tuple(const Source *source, Function *function, ActiveBindings *active,
                        Expression *node, TypeId expected) {
    TypeTable *types = &active->compilation->types;
    const AggregateType *shape = tuple_for(types, expected);
    size_t count = node->tuple.count;
    if (shape && shape->count != count) {
        Token at = node->token;
        fprintf(stderr, "%s:%zu:%zu: error: expected %zu tuple element%s, found %zu\n",
                source->path, at.line, at.column, shape->count,
                shape->count == 1 ? "" : "s", count);
        return false;
    }

    // Checking a child can move the tuple table. Its element arrays stay put.
    const TypeId *hints = shape ? shape->elements : NULL;
    bool exits = false;
    for (size_t i = 0; i < count; i++) {
        size_t child = node->tuple.elements[i];
        TypeId hint = hints ? hints[i] : TYPE_UNKNOWN;
        if (!visit_expected_expression(source, function, active, child, hint,
                                       "a tuple element")) return false;
        if (expression_flow(function, child) == FLOW_EXITS) exits = true;
    }

    // Check every child, but only a completed tuple needs a type.
    if (exits) return true;
    if (hints) {
        node->type = expected;
        return true;
    }

    AggregateType tuple = {.count = count};
    tuple.elements = calloc(count, sizeof *tuple.elements);
    if (!tuple.elements) {
        perror("calloc");
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        size_t child = node->tuple.elements[i];
        tuple.elements[i] = function->expressions.nodes[child].type;
    }
    return intern_tuple(types, tuple, &node->type);
}

static size_t field_index(const Sources *sources, const Structure *decl, Token name) {
    for (size_t i = 0; i < decl->field_count; i++)
        if (same_spelling(sources, name, decl->fields[i].name)) return i;
    return SIZE_MAX;
}

static bool private_field(const Sources *sources, Token at, const Field *field) {
    call_error(sources, at, "private field", field->name);
    name_location(sources, field->name, "note: field declared here\n");
    return false;
}

static bool infer_fields(const Source *source, Function *scope, ActiveBindings *active,
                         Expression *node, const Expression *path, size_t owner, TypeId expected,
                         const TypeScope *outer);

static bool check_structure_literal(const Source *source, Function *scope,
                                    ActiveBindings *active, Expression *node, TypeId expected,
                                    const TypeScope *outer) {
    const Compilation *c = active->compilation;
    const Sources *sources = &c->sources;
    const Expression *path = NULL;
    size_t declaration;
    if (node->base_index == SIZE_MAX) {
        const TypeEntry *hint = type_entry(&c->types, expected);
        if (!hint || hint->kind != KIND_STRUCTURE)
            return declaration_error(source, node->token, "expected a known structure type for '.{'");
        declaration = hint->index;
    } else {
        path = &scope->expressions.nodes[node->base_index];
        const ModuleName *entry = literal_path(c, scope, path);
        if (!entry) return false;
        if (entry->kind != NAME_STRUCTURE)
            return call_error(sources, node->token, "expected a structure, found", node->token);
        declaration = entry->target;
    }
    const Structure *decl = &c->program.structures[declaration];
    if (path && path->type_argument_count > decl->type_parameter_count)
        return declaration_error(source, path->token, "too many structure type arguments");

    // Only a checked description in this exact external block can reconstruct
    // the owner's value. A matching header or module spelling grants nothing.
    Token owner = decl->external_module, context = scope->external_module;
    bool same_block = owner.length && context.length &&
                      owner.source_id == context.source_id && owner.start == context.start;
    bool owned = owner.length ? same_block : decl->module_id == scope->module_id && !context.length;
    if (!owned) {
        for (size_t i = 0; i < decl->field_count; i++) {
            const Field *field = &decl->fields[i];
            if (!field->is_public) {
                call_error(sources, node->token, "cannot directly construct", node->token);
                name_location(sources, field->name, "note: private field declared here\n");
                return false;
            }
        }
    }

    // Keep source order. Only the destination index comes from the declaration.
    for (size_t i = 0; i < node->argument_count; i++) {
        Argument *item = &node->arguments[i];
        size_t index = field_index(sources, decl, item->label);
        if (index == SIZE_MAX)
            return call_error(sources, item->label, "unknown field", item->label);
        if (supplied(node, i, index))
            return call_error(sources, item->label, "duplicate field", item->label);
        item->parameter_index = index;
        if (decl->type_parameter_count) continue;
        const Field *field = &decl->fields[index];
        if (!visit_expected_expression(source, scope, active, item->value_index,
                                       field->type_kind, "the field value")) {
            name_location(sources, field->name, "note: field declared here\n");
            return false;
        }
    }
    for (size_t i = 0; i < decl->field_count; i++) {
        const Field *field = &decl->fields[i];
        if (!field->has_default && !supplied(node, node->argument_count, i)) {
            call_error(sources, node->token, "missing field", field->name);
            name_location(sources, field->name, "note: field declared here\n");
            return false;
        }
    }
    if (decl->type_parameter_count) {
        if (path && scope->impl_id && spelling_equals(source, &path->token, "Self")) {
            if (path->type_argument_count) return reject_type_arguments(source, path);
            expected = scope->receiver_type;
            outer = NULL;
        }
        return infer_fields(source, scope, active, node, path, declaration, expected, outer);
    }
    node->type = decl->id;
    return true;
}

// A short call needs a visible trait. Two spellings of one trait
// still select the same implementation.
static bool active_trait(const Compilation *c, size_t module, const Trait *trait) {
    const Module *scope = &c->modules.items[module];
    for (size_t i = 0; i < scope->name_count; i++) {
        const ModuleName *name = &scope->names[i];
        if (name->kind == NAME_TRAIT && &c->program.traits[name->target] == trait) return true;
    }
    // Automatic core names participate just as explicit imports do. A
    // declaration with the same spelling can hide the short name.
    if (!c->has_core) return false;
    const ModuleName *entry = visible_name(c, module, trait->name, false);
    return entry && entry->kind == NAME_TRAIT && &c->program.traits[entry->target] == trait;
}

enum { MAX_INLINE_DEPTH = 128, MAX_APPLICATION_DEPTH = 256 };

// A closed head matches one canonical type. A uniform head matches the
// declaration with its arguments in declaration order.
static const ImplBlock *implementation_for(const Compilation *c, TypeId type, const Trait *trait) {
    const TypeEntry *entry = type_entry(&c->types, type);
    for (size_t i = 0; i < c->program.impl_count; i++) {
        const ImplBlock *block = &c->program.impls[i];
        if (!block->trait || block->trait != trait || !block->owner) continue;
        if (block->closed) {
            if (block->closed == type) return block;
        } else if (block->count || block->derive.length) {
            if (entry && entry->kind == KIND_STRUCTURE &&
                owner_type(c, block->owner) == c->program.structures[entry->index].id)
                return block;
        } else if (owner_type(c, block->owner) == type) return block;
    }
    return NULL;
}

typedef struct {
    TypeId type;
    const Trait *trait;
} MissingBound;

// No functions are queued here. During validation of a derive request,
// a parameter can acquire a condition. A concrete use must discharge it.
static bool prove(const Compilation *c, TypeId type, const Trait *trait, bool deriving,
                  size_t depth, MissingBound *missing) {
    if (missing) *missing = (MissingBound){type, trait};
    if (!trait || depth > MAX_APPLICATION_DEPTH) return false;
    const TypeEntry *entry = type_entry(&c->types, type);
    if (entry && entry->kind == KIND_PARAMETER) {
        if (deriving) return true;
        const TypeParameter *p = entry->parameter;
        for (size_t i = 0; i < p->bound_count; i++)
            if (p->bounds[i].trait == trait) return true;
        return false;
    }
    const AggregateType *fields = NULL;
    if (trait == c->types.equal_trait) {
        if (is_integer(type) || type == TYPE_BOOL || type == TYPE_UNIT) return true;
        fields = tuple_for(&c->types, type);
    }
    if (!fields) {
        const ImplBlock *block = implementation_for(c, type, trait);
        if (!block) return false;
        if (!block->derive.length || !entry || !entry->argument_count) {
            for (size_t i = 0; i < block->count; i++) {
                const TypeParameter *p = &block->parameters[i];
                for (size_t j = 0; j < p->bound_count; j++)
                    if (!prove(c, entry->arguments[i], p->bounds[j].trait, deriving,
                               depth + 1, missing)) return false;
            }
            return true;
        }
        fields = aggregate_for(&c->types, type);
        if (!fields) return false;
    }
    // A pair of identical child types needs only one proof. Both
    // values will still be compared by the generated function.
    for (size_t i = 0; i < fields->count; i++) {
        if (i && fields->elements[i] == fields->elements[i - 1]) continue;
        if (!prove(c, fields->elements[i], trait, deriving, depth + 1, missing)) return false;
    }
    return true;
}

static bool satisfies(const Compilation *c, TypeId type, const Trait *trait) {
    return prove(c, type, trait, false, 0, NULL);
}

static void explain_bound(const Compilation *c, Token at, TypeId type, const Trait *trait) {
    MissingBound miss;
    if (prove(c, type, trait, false, 0, &miss) || miss.type == type) return;
    name_location(&c->sources, at, "note: this implementation requires '");
    write_checked_type(stderr, c, miss.type);
    Token name = miss.trait->name;
    fprintf(stderr, "' to implement '%.*s'\n", (int)name.length,
            c->sources.items[name.source_id].bytes + name.start);
}

static size_t incomparable(const Compilation *c, const AggregateType *tuple, bool deriving) {
    for (size_t i = 0; i < tuple->count; i++) {
        TypeId item = tuple->elements[i];
        if (is_integer(item) || item == TYPE_BOOL || item == TYPE_UNIT) continue;
        if (!c->types.equal_trait && tuple_for(&c->types, item)) {
            const AggregateType *nested = tuple_for(&c->types, item);
            if (incomparable(c, nested, deriving) == nested->count) continue;
        }
        if (!prove(c, item, c->types.equal_trait, deriving, 0, NULL)) return i;
    }
    return tuple->count;
}

static bool concrete_method(Compilation *c, TypeId type, const Trait *trait, Token name,
                            size_t *index);
static bool prepare_comparisons(Compilation *c, TypeId type);

// Check ambiguity before reserving any bodies.
static bool visible_method(Compilation *c, size_t module, TypeId type, Token name,
                           const Trait **chosen) {
    *chosen = NULL;
    const Trait *unmet = NULL;
    for (size_t i = 0; i < c->program.trait_count; i++) {
        const Trait *trait = &c->program.traits[i];
        const Function *decl = trait_requirement(&c->sources, trait, name);
        if (!decl || !decl->is_method || !active_trait(c, module, trait)) continue;
        if (!satisfies(c, type, trait)) {
            if (implementation_for(c, type, trait)) unmet = trait;
            continue;
        }
        if (*chosen) {
            call_error(&c->sources, name, "ambiguous trait method", name);
            name_location(&c->sources, trait_requirement(&c->sources, *chosen, name)->name,
                          "note: candidate here\n");
            name_location(&c->sources, decl->name, "note: candidate here\n");
            fputs("help: qualify the call with the trait name\n", stderr);
            return false;
        }
        *chosen = trait;
    }
    if (!*chosen && unmet) {
        call_error(&c->sources, name, "unsatisfied conditions for", name);
        explain_bound(c, name, type, unmet);
        return false;
    }
    return true;
}

static bool abstract_signature(Compilation *c, const Function *fn, TypeId *arguments,
                               TypeId *result);

static const Trait *bound_member(const Compilation *c, const TypeParameter *p,
                                 Token name, bool receiver) {
    const Trait *chosen = NULL;
    for (size_t i = 0; i < p->bound_count; i++) {
        const Trait *trait = p->bounds[i].trait;
        const Function *member = trait_requirement(&c->sources, trait, name);
        if (!member || (receiver && !member->is_method)) continue;
        if (chosen) {
            call_error(&c->sources, name, "ambiguous trait method", name);
            name_location(&c->sources, trait_requirement(&c->sources, chosen, name)->name,
                          "note: candidate here\n");
            name_location(&c->sources, member->name, "note: candidate here\n");
            fputs("help: qualify the call with the trait name\n", stderr);
            return NULL;
        }
        chosen = trait;
    }
    if (!chosen) {
        call_error(&c->sources, name, "no bound provides method", name);
        name_location(&c->sources, p->name, "note: type parameter declared here\n");
    }
    return chosen;
}

// The function and all of its checked views use the same expression indices.
// Recover the original requirement before looking at concrete members.
static const Trait *selected_bound(const Program *p, const Function *fn,
                                   const Expression *node) {
    if (!fn->type_scope.arguments || fn->is_requirement) return NULL;
    const Function *pattern = fn->field_template ? fn->field_template
                                                 : &p->functions[fn->template_index];
    size_t i = (size_t)(node - fn->expressions.nodes);
    return pattern->expressions.nodes[i].bound_trait;
}

static bool select_bound(Compilation *c, Function *fn, Expression *node, Expression *call,
                         const Trait *trait, TypeId self) {
    const TypeEntry *entry = type_entry(&c->types, self);
    if (!satisfies(c, self, trait)) {
        call_error(&c->sources, node->token, entry && entry->kind == KIND_PARAMETER
                   ? "missing trait bound" : "no implementation of", trait->name);
        explain_bound(c, node->token, self, trait);
        return false;
    }
    if (is_template(fn)) {
        const Function *decl = trait_requirement(&c->sources, trait, node->token);
        if (!abstract_signature(c, decl, &self, &node->type)) return false;
        node->bound_trait = trait;
        if (call) call->bound_trait = trait;
    } else {
        size_t index;
        if (!concrete_method(c, self, trait, node->token, &index)) return false;
        node->type = checked_function(&c->program, index)->signature_id;
        node->function_index = index;
        if (call) call->function_index = index;
    }
    node->is_function_ref = true;
    return true;
}

// Reading and writing a field use the same position and type rules.
static bool set_projection_type(const Source *source, const Compilation *c,
                                size_t module_id, TypeId type, Expression *node) {
    if (node->token.kind == TOKEN_IDENTIFIER) {
        const Structure *decl = structure_for(c, type);
        if (!decl) {
            name_location(&c->sources, node->token, "error: cannot select a field from '");
            write_checked_type(stderr, c, type);
            fputs("'\n", stderr);
            return false;
        }
        size_t index = field_index(&c->sources, decl, node->token);
        if (index == SIZE_MAX)
            return call_error(&c->sources, node->token, "unknown field", node->token);
        const Field *field = &decl->fields[index];
        if (!field->is_public && (decl->external_module.length || module_id != decl->module_id))
            return private_field(&c->sources, node->token, field);

        // Preserve the written name while sharing a checked projection with tuples.
        node->kind = EXPR_PROJECT;
        node->position = index;
        const AggregateType *shape = aggregate_for(&c->types, type);
        if (!shape) return declaration_error(source, node->token, "incomplete field types");
        node->type = shape->elements[index];
        return true;
    }

    const AggregateType *tuple = tuple_for(&c->types, type);
    if (!tuple || node->position >= tuple->count) {
        Token at = node->token;
        fprintf(stderr, "%s:%zu:%zu: error: ", source->path, at.line, at.column);
        if (!tuple)
            fprintf(stderr, "cannot select .%zu from a value of type '", node->position);
        else
            fprintf(stderr, "position .%zu is out of range for '", node->position);
        write_checked_type(stderr, c, type);
        fputs("'\n", stderr);
        return false;
    }
    node->type = tuple->elements[node->position];
    return true;
}

// Check the base once. The call, when present, determines whether
// a noncallable field or a method of the same name is selected.
static bool check_projection(const Source *source, Function *function,
                             ActiveBindings *active, Expression *node, Expression *call) {
    size_t base = node->base_index;
    if (!visit_expected_expression(source, function, active, base, TYPE_UNKNOWN,
                                   "the base of a field selection")) return false;
    if (!call && expression_flow(function, base) == FLOW_EXITS) return true;

    const Compilation *c = active->compilation;
    TypeId type = function->expressions.nodes[base].type;
    const ModuleName *entry = node->kind == EXPR_MEMBER ? type_member(c, type, node->token) : NULL;
    if (node->type_argument_count && (!call || !entry || entry->kind != NAME_FUNCTION ||
        !c->program.functions[entry->target].type_parameter_count))
        return reject_type_arguments(source, node);
    if (call && node->kind == EXPR_MEMBER) {
        const Trait *trait = selected_bound(&c->program, function, node);
        const TypeEntry *entry = type_entry(&c->types, type);
        if (entry && entry->kind == KIND_PARAMETER) {
            trait = bound_member(c, entry->parameter, node->token, true);
            if (!trait) return false;
        }
        if (trait) {
            call->has_receiver = true;
            call->base_index = base;
            return select_bound(active->compilation, function, node, call, trait, type);
        }
    }
    const Structure *decl = structure_for(c, type);
    if (!entry && call && node->kind == EXPR_MEMBER &&
        (!decl || field_index(&c->sources, decl, node->token) == SIZE_MAX)) {
        const Trait *choice;
        if (!visible_method(active->compilation, function->module_id, type, node->token,
                            &choice)) return false;
        if (choice) {
            call->has_receiver = true;
            call->base_index = base;
            return select_bound(active->compilation, function, node, call, choice, type);
        }
    }
    if (!entry && call && decl && node->kind == EXPR_MEMBER &&
        field_index(&c->sources, decl, node->token) == SIZE_MAX) {
        const ModuleName *other = associated_name(&c->sources, &decl->members, node->token);
        if (other && other->exact_owner && other->kind == NAME_FUNCTION &&
            c->program.functions[other->target].is_method) {
            call_error(&c->sources, node->token, "no method for this receiver named", node->token);
            name_location(&c->sources, other->name, "note: method declared for ");
            write_checked_type(stderr, c, other->exact_owner);
            fputc('\n', stderr);
            return false;
        }
    }
    if (!entry && call && type != TYPE_UNKNOWN && type < FIRST_DYNAMIC) {
        name_location(&c->sources, node->token, "error: ");
        fprintf(stderr, "type '%s' has no method '", type_names[type]);
        const Token name = node->token;
        fwrite(&source->bytes[name.start], 1, name.length, stderr);
        fputs("'\n", stderr);
        return false;
    }
    bool method = entry && entry->kind == NAME_FUNCTION &&
                  c->program.functions[entry->target].is_method;
    if (!method || !call) {
        // Reading a field never binds a method to an instance.
        if (!entry || (decl && field_index(&c->sources, decl, node->token) != SIZE_MAX))
            return set_projection_type(source, c, function->module_id, type, node);
    }
    if (!check_member_access(&c->sources, node->token, entry))
        return false;
    if (!method)
        return call_error(&c->sources, node->token, "use the type name to access", node->token);
    if (!call) {
        call_error(&c->sources, node->token, "cannot use a bound method as a value", node->token);
        fputs("help: use the type name and pass the receiver explicitly\n", stderr);
        return false;
    }
    call->has_receiver = true;
    call->base_index = base;
    node->member_owner = type;
    node->function_index = entry->target;
    node->is_function_ref = true;
    call->function_index = entry->target;
    return true;
}

static bool check_assignment_target(const Source *source, Function *function,
                                    const ActiveBindings *active, size_t target_index) {
    Expression *target = &function->expressions.nodes[target_index];
    if (target->type_argument_count) return reject_type_arguments(source, target);
    if (target->kind != EXPR_PROJECT && !selects_from_value(function, active, target))
        return check_assignment_name(source, function, active, target);

    // Each step has its own type but writes to the same root binding.
    if (!check_assignment_target(source, function, active, target->base_index)) return false;
    const Expression *base = &function->expressions.nodes[target->base_index];
    target->binding_index = base->binding_index;
    return set_projection_type(source, active->compilation, function->module_id,
                               base->type, target);
}

static bool infer_pair(const Source *source, Function *function, ActiveBindings *active,
                       size_t first, size_t second, TypeId *type);

// Follow only expressions that can supply the result of an operand or branch.
static bool has_tuple_literal(const Function *function, size_t index) {
    const Expression *node = &function->expressions.nodes[index];
    if (node->kind == EXPR_BLOCK) {
        const Statement *last = block_result(&node->block);
        return last && has_tuple_literal(function, last->value_index);
    }
    if (node->kind == EXPR_IF && node->has_else)
        return has_tuple_literal(function, node->then_index) ||
               has_tuple_literal(function, node->else_index);
    return node->kind == EXPR_TUPLE;
}

static bool check_comparison(const Source *source, Function *function,
                             ActiveBindings *active, Expression *node) {
    Token op = node->token;
    bool equality = op.kind == TOKEN_EQUAL || op.kind == TOKEN_NOT_EQUAL;
    TypeId type = TYPE_UNKNOWN;
    const TypeTable *types = &active->compilation->types;
    if (equality && (has_tuple_literal(function, node->left) ||
                     has_tuple_literal(function, node->right))) {
        // Each side may settle a different position before literals default.
        if (!infer_pair(source, function, active, node->left, node->right, &type)) return false;
    } else {
        if (!check_comparison_operands(source, function, active, node)) return false;
        TypeId left = operand_value_type(function, node->left);
        TypeId right = operand_value_type(function, node->right);
        type = left != TYPE_UNKNOWN ? left : right;
    }

    Compilation *c = active->compilation;
    const TypeEntry *entry = type_entry(types, type);
    if (entry && entry->kind == KIND_PARAMETER) {
        if (equality && c->types.equal_trait && satisfies(c, type, c->types.equal_trait)) {
            node->bound_trait = c->types.equal_trait;
            node->type = TYPE_BOOL;
            return true;
        }
        const Sources *sources = &active->compilation->sources;
        Token parameter = entry->parameter->name;
        name_location(sources, op, "error: operator '");
        fwrite(source->bytes + op.start, 1, op.length, stderr);
        fputs(entry->parameter->bound_count ? "' is unavailable for type '"
                                           : "' is unavailable for unconstrained type '", stderr);
        write_checked_type(stderr, active->compilation, type);
        fputs("'\n", stderr);
        name_location(sources, parameter, "note: type parameter declared here\n");
        if (equality && c->types.equal_trait)
            name_location(sources, c->types.equal_trait->name, "note: equality requires this trait bound\n");
        return false;
    }
    if (structure_for(c, type)) {
        // Operator selection never performs short method lookup.
        if (!equality || !c->types.equal_trait)
            return declaration_error(source, op, "structure values cannot be compared");
        Token method = c->types.equal_trait->requirements[0].name;
        if (!satisfies(c, type, c->types.equal_trait)) {
            call_error(&c->sources, op, "no implementation of", c->types.equal_trait->name);
            explain_bound(c, op, type, c->types.equal_trait);
            name_location(&c->sources, c->types.equal_trait->role,
                          "note: the operator uses the trait declared here\n");
            return false;
        }
        if (is_template(function)) {
            node->type = TYPE_BOOL;
            node->bound_trait = c->types.equal_trait;
            return true;
        }
        if (!concrete_method(c, type, c->types.equal_trait, method, &node->function_index))
            return false;
        node->calls_equality = true;
    }
    if (signature_for(types, type))
        return declaration_error(source, op, "function values cannot be compared");
    if (!equality && !check_integer_operands(source, op,
            operand_value_type(function, node->left),
            operand_value_type(function, node->right))) return false;
    const AggregateType *tuple = tuple_for(types, type);
    if (tuple && tuple->calls_equality) node->compares_with_calls = true;
    if (tuple && incomparable(c, tuple, false) < tuple->count) {
        const AggregateType *nested = tuple;
        TypeId leaf;
        do {
            leaf = nested->elements[incomparable(c, nested, false)];
            nested = tuple_for(types, leaf);
        } while (nested);
        const char *kind = structure_for(active->compilation, leaf) ? "structure"
                         : signature_for(types, leaf) ? "function" : "unconstrained type";
        fprintf(stderr, "%s:%zu:%zu: error: cannot compare %s at tuple position ",
                source->path, op.line, op.column, kind);
        while (tuple) {
            size_t i = incomparable(c, tuple, false);
            fprintf(stderr, ".%zu", i);
            tuple = tuple_for(types, tuple->elements[i]);
        }
        fputc('\n', stderr);
        return false;
    }
    if (tuple && tuple->calls_equality && !is_template(function) &&
        !prepare_comparisons(c, type)) return false;
    node->type = TYPE_BOOL;
    return true;
}

static bool visit_expression(const Source *source, Function *function,
                             ActiveBindings *active, size_t index, TypeId expected) {
    Expression *node = &function->expressions.nodes[index];

    switch (node->kind) {
    case EXPR_ANONYMOUS_FUNCTION:
        return check_anonymous_function(function, active, node,
                                        signature_for(&active->compilation->types, expected));
    case EXPR_TUPLE:
        return check_tuple(source, function, active, node, expected);
    case EXPR_PROJECT:
        return check_projection(source, function, active, node, NULL);
    case EXPR_UNIT:
        node->type = TYPE_UNIT;
        return true;

    case EXPR_STRUCT:
        return check_structure_literal(source, function, active, node, expected, NULL);

    case EXPR_CALL:
        return check_call(source, function, active, node, expected);

    case EXPR_MEMBER:
        if (parameter_prefix(function, active, node, NULL))
            return select_trait_function(source, function, active, node, NULL, expected);
        if (selects_from_value(function, active, node))
            return check_projection(source, function, active, node, NULL);
        return check_named_expression(source, function, active, node, USE_VALUE, expected);
    case EXPR_LEAF:
        if (node->token.kind == TOKEN_DOT)
            return declaration_error(source, node->token, "only a layout offset query accepts a field path");
        if (is_name_expression(node))
            return check_named_expression(source, function, active, node, USE_VALUE, expected);
        if (node->token.kind == TOKEN_TRUE || node->token.kind == TOKEN_FALSE) {
            node->type = TYPE_BOOL;
        } else if (node->token.kind == TOKEN_INTEGER) {
            return check_integer_literal(source, node, false);
        }
        return true;

    case EXPR_UNARY: {
        Token op = node->token;
        if (op.kind == TOKEN_NOT) {
            if (!visit_expected_expression(source, function, active, node->operand,
                                           TYPE_BOOL, "the operand of 'not'")) {
                return false;
            }
            node->type = TYPE_BOOL;
            return true;
        }

        Expression *operand = &function->expressions.nodes[node->operand];
        bool is_integer_literal = operand->kind == EXPR_LEAF
                               && operand->token.kind == TOKEN_INTEGER;

        if (op.kind == TOKEN_MINUS && is_integer_literal) {
            // The magnitude in -128i8 is valid only with this minus sign.
            if (!check_integer_literal(source, operand, true)) {
                return false;
            }
        } else if (!visit_expected_expression(source, function, active, node->operand,
                                              TYPE_UNKNOWN, "the unary operand")) {
            return false;
        }

        if (expression_flow(function, node->operand) == FLOW_EXITS) {
            return true;
        }
        if (!is_integer(operand->type)) {
            char symbol = (char)source->bytes[op.start];
            fprintf(stderr, "%s:%zu:%zu: error: '%c' requires an integer operand\n",
                    source->path, op.line, op.column, symbol);
            return false;
        }

        node->type = operand->type;
        return true;
    }

    case EXPR_CAST: {
        const TypeSyntax *syntax = ungroup_type(&active->compilation->program.types,
                                                node->target_type);
        Token target = syntax->first;
        if (syntax->kind == TYPE_SYNTAX_FUNCTION || syntax->kind == TYPE_SYNTAX_TUPLE)
            return declaration_error(source, target, "'as' requires an integer target type");
        TypeId target_kind = type_from_syntax(source, syntax);
        if (syntax->kind == TYPE_SYNTAX_NAME && syntax->self_impl)
            target_kind = function->receiver_type;
        if (target_kind == TYPE_UNKNOWN) {
            fprintf(stderr, "%s:%zu:%zu: error: unknown type '",
                    source->path, target.line, target.column);
            fwrite(&source->bytes[target.start], 1, target.length, stderr);
            fputs("' after 'as'\n", stderr);
            return false;
        }
        if (!is_integer(target_kind)) {
            fprintf(stderr, "%s:%zu:%zu: error: 'as' requires an integer target type\n",
                    source->path, target.line, target.column);
            return false;
        }

        if (!visit_expected_expression(source, function, active, node->operand,
                                       TYPE_UNKNOWN, "the operand of 'as'")) {
            return false;
        }

        const Expression *operand = &function->expressions.nodes[node->operand];
        if (expression_flow(function, node->operand) == FLOW_VALUE) {
            if (!is_integer(operand->type)) {
                Token at = operand->token;
                fprintf(stderr, "%s:%zu:%zu: error: 'as' requires an integer operand\n",
                        source->path, at.line, at.column);
                return false;
            }
        }

        node->type = target_kind;
        return true;
    }
    case EXPR_BINARY: {
        if (node->token.kind == TOKEN_AND || node->token.kind == TOKEN_OR) {
            if (!visit_expected_expression(source, function, active, node->left,
                                           TYPE_BOOL, "the left logical operand") ||
                !visit_expected_expression(source, function, active, node->right,
                                           TYPE_BOOL, "the right logical operand")) {
                return false;
            }
            node->type = TYPE_BOOL;
            return true;
        }
        if (binary_precedence(node->token.kind) == PREC_COMPARE) {
            return check_comparison(source, function, active, node);
        }
        if (is_shift(node->token.kind)) {
            if (!visit_expected_expression(source, function, active, node->left,
                                           TYPE_UNKNOWN, "the value to shift")) {
                return false;
            }

            TypeId value_type = operand_value_type(function, node->left);
            if (!check_shift(source, function, active, node->token, value_type, node->right)) {
                return false;
            }
            node->type = value_type;
            return true;
        }

        size_t first = node->left;
        size_t second = node->right;
        if (needs_integer_type(function, first) && !needs_integer_type(function, second)) {
            first = node->right;
            second = node->left;
        }

        if (!visit_expected_expression(source, function, active, first,
                                       TYPE_UNKNOWN, "an integer operand")) {
            return false;
        }

        TypeId first_type = operand_value_type(function, first);
        if (is_integer(first_type) && needs_integer_type(function, second)) {
            supply_integer_type(function, second, first_type);
        }
        if (!visit_expected_expression(source, function, active, second,
                                       TYPE_UNKNOWN, "an integer operand")) {
            return false;
        }

        TypeId left = operand_value_type(function, node->left);
        TypeId right = operand_value_type(function, node->right);
        if (!check_integer_operands(source, node->token, left, right)) {
            return false;
        }
        if (left == right) {
            node->type = left;
        }
        return true;
    }
    case EXPR_BLOCK: {
        if (!visit_block(source, function, active, &node->block, expected, 0)) {
            return false;
        }

        if (block_flow(function, &node->block) == FLOW_EXITS) return true;

        const Statement *result = block_result(&node->block);
        node->type = result ? function->expressions.nodes[result->value_index].type
                            : TYPE_UNIT;
        return true;
    }
    case EXPR_IF: {
        if (!visit_expected_expression(source, function, active, node->condition_index,
                                       TYPE_BOOL, "the if condition")) {
            return false;
        }

        size_t first = node->then_index;
        if (!node->has_else) {
            if (!visit_expected_expression(source, function, active, first,
                                           TYPE_UNIT, "the branch of 'if' without 'else'")) {
                return false;
            }
            node->type = TYPE_UNIT;
            return true;
        }

        size_t second = node->else_index;
        if (expected == TYPE_UNKNOWN && has_tuple_literal(function, index))
            return infer_pair(source, function, active, first, second, &node->type);
        if (needs_integer_type(function, first) && !needs_integer_type(function, second)) {
            first = node->else_index;
            second = node->then_index;
        }

        size_t branches[] = {first, second};
        TypeId result_type = TYPE_UNKNOWN;

        for (size_t i = 0; i < 2; i++) {
            size_t branch = branches[i];
            if (expression_flow(function, branch) == FLOW_EXITS) {
                // An early field may execute before a later one leaves the branch.
                if (!visit_expression(source, function, active, branch, expected))
                    return false;
                continue;
            }

            // A generic call in either branch can use the enclosing result
            // type. A previous branch can also settle the integer width.
            TypeId hint = expected;
            if (is_integer(result_type)) hint = result_type;
            if (!visit_expected_expression(source, function, active, branch,
                                           hint, "a branch of 'if'")) return false;

            const Expression *value = &function->expressions.nodes[branch];
            if (!check_expected_type(active->compilation, value->token, result_type,
                                     value->type, "a branch of 'if'")) return false;
            if (result_type == TYPE_UNKNOWN) result_type = value->type;
        }

        node->type = result_type;
        return true;
    }
    }

    return false;
}

static bool visit_expected_expression(const Source *source, Function *function,
                                      ActiveBindings *active, size_t index,
                                      TypeId expected, const char *role) {
    Expression *value = &function->expressions.nodes[index];
    if (needs_integer_type(function, index)) {
        TypeId literal_type = TYPE_I32;
        if (is_integer(expected)) {
            literal_type = expected;
        }
        supply_integer_type(function, index, literal_type);
    }

    if (!visit_expression(source, function, active, index, expected)) return false;
    if (expression_flow(function, index) == FLOW_EXITS) return true;
    return check_expected_type(active->compilation, value->token, expected, value->type, role);
}

static void note_constant(const Source *source, Token name) {
    if (name.kind == TOKEN_LEFT_PAREN) {
        fprintf(stderr, "%s:%zu:%zu: note: while evaluating this const pattern\n",
                source->path, name.line, name.column);
        return;
    }
    fprintf(stderr, "%s:%zu:%zu: note: while evaluating const '",
            source->path, name.line, name.column);
    fwrite(&source->bytes[name.start], 1, name.length, stderr);
    fputs("'\n", stderr);
}

static bool resolve_type(Compilation *c, size_t module_id, TypeScope scope,
                         TypeSyntaxIndex index, TypeId *id);

// On entry, type holds the annotation or TYPE_UNKNOWN. On success it
// holds the declaration's type, inferred from the initialiser if necessary.
static bool check_initialiser(const Source *source, Function *function, ActiveBindings *active,
                              const Statement *statement, TypeId *type) {
    // Names remain visible, but a required calculation starts with no enclosing loops.
    const Statement *outer = active->constant;
    size_t depth = active->loop_depth;
    if (statement->keyword.kind == TOKEN_CONST) {
        active->constant = statement;
        active->loop_depth = 0;
    }
    bool ok = visit_expected_expression(source, function, active, statement->value_index,
                                        *type, "the initialiser");
    active->constant = outer;
    active->loop_depth = depth;

    if (ok && *type == TYPE_UNKNOWN) {
        *type = function->expressions.nodes[statement->value_index].type;
    }
    return ok;
}

static bool is_discard(const Source *source, const Expression *node) {
    return node->kind == EXPR_LEAF && node->token.length == 1 &&
           source->bytes[node->token.start] == '_';
}

// No expressions are checked here. The initialiser has already been resolved
// in the enclosing scope. Only this pattern sees the pending names.
static bool bind_pattern(const Source *source, Function *function, ActiveBindings *pending,
                         size_t scope_start, const Statement *statement, size_t index,
                         TypeId type, size_t first) {
    Expression *node = &function->expressions.nodes[index];
    node->type = type;
    Token at = node->token;
    if (is_discard(source, node)) return true;
    if (node->kind == EXPR_LEAF) {
        Bindings *bindings = &function->bindings;
        if (!check_declaration_name(source, bindings, pending, scope_start, at)) return false;
        node->binding_index = record_binding(bindings, pending, statement, at, type, first);
        return true;
    }

    // An initialiser which always exits may supply no type at all.
    const Compilation *c = pending->compilation;
    if (node->kind == EXPR_UNIT && type == TYPE_UNIT) return true;
    const AggregateType *tuple = tuple_for(&c->types, type);
    if (type != TYPE_UNKNOWN && (!tuple || tuple->count != node->tuple.count)) {
        size_t count = node->tuple.count;
        fprintf(stderr, "%s:%zu:%zu: error: pattern expects %zu element%s, found '",
                source->path, at.line, at.column, count, count == 1 ? "" : "s");
        write_checked_type(stderr, c, type);
        fputs("'\n", stderr);
        return false;
    }
    // Bind names and types now. Specialisation checks the pattern again
    // with concrete component ranges, including zero-width children.
    bool concrete = tuple && !is_template(function);
    if (concrete && tuple->count && !tuple->ranges)
        return declaration_error(source, at, "missing component ranges for concrete tuple");
    for (size_t i = 0; i < node->tuple.count; i++) {
        TypeId field = tuple ? tuple->elements[i] : TYPE_UNKNOWN;
        size_t child_first = concrete ? first + tuple->ranges[i].first : SIZE_MAX;
        if (!bind_pattern(source, function, pending, scope_start, statement,
                          node->tuple.elements[i], field, child_first)) return false;
    }
    return true;
}

static bool check_declaration(const Source *source, Function *function, ActiveBindings *active,
                              size_t scope_start, Statement *statement) {
    Bindings *bindings = &function->bindings;
    if (!statement->has_pattern &&
        !check_declaration_name(source, bindings, active, scope_start, statement->name))
        return false;

    TypeId type = TYPE_UNKNOWN;
    if (statement->has_type &&
        !resolve_type(active->compilation, function->module_id, function->type_scope,
                      statement->type, &type))
        return false;
    if (!check_initialiser(source, function, active, statement, &type)) return false;
    statement->declared_type = type;

    // A declaration can have several names or none. Schedule its calculation once.
    if (statement->keyword.kind != TOKEN_VAR && !in_required_initialiser(active)) {
        bindings->initialisers[bindings->initialiser_count++] = statement;
        statement->calculation = bindings->initialiser_count;
    }
    if (!statement->has_pattern) {
        statement->binding_index = record_binding(bindings, active, statement,
                                                  statement->name, type, 0);
        return true;
    }

    // Share the index array, but publish its new length only after the last field.
    ActiveBindings pending = *active;
    if (!bind_pattern(source, function, &pending, scope_start, statement,
                      statement->target_index, type, 0)) return false;
    active->count = pending.count;
    return true;
}

// Keep indices across growth. Reserve all siblings before visiting a child.
static size_t add_positions(ResultInference *r, size_t parent, size_t count) {
    if (count >= SIZE_MAX - r->count) return 0;
    size_t first = r->count + 1;
    while (first + count > r->capacity) {
        ResultPosition *items = grow_type_array(r->positions, &r->capacity, sizeof *items);
        if (!items) return 0;
        r->positions = items;
    }
    for (size_t i = 0; i < count; i++)
        r->positions[first + i] = (ResultPosition){.parent = parent};
    r->count += count;
    return first;
}

static void write_position(const ResultInference *r, size_t index) {
    size_t parent = r->positions[index].parent;
    if (!parent) return;
    write_position(r, parent);
    fprintf(stderr, ".%zu", index - r->positions[parent].children);
}

static void note_position(const ActiveBindings *active, size_t index, Token at) {
    const ResultInference *r = &active->results;
    name_location(&active->compilation->sources, at,
                  r->positions[index].target ? "note: assignment target" : "note: other result");
    if (r->positions[index].parent) {
        fputs(" for tuple position ", stderr);
        write_position(r, index);
    }
    fputs(" here\n", stderr);
}

// A previously checked name can supply a complete type for an entire subtree.
static bool observe_type(ActiveBindings *active, size_t index, Token at, TypeId type) {
    ResultInference *r = &active->results;
    ResultPosition *p = &r->positions[index];
    const Compilation *c = active->compilation;
    if (p->count) {
        const AggregateType *shape = tuple_for(&c->types, type);
        if (!shape || shape->count != p->count) {
            name_location(&c->sources, at, "error: incompatible tuple shape\n");
            note_position(active, index, p->first);
            return false;
        }
        for (size_t i = 0; i < p->count; i++)
            if (!observe_type(active, p->children + i, at, shape->elements[i])) return false;
        return true;
    }
    if (p->type == TYPE_UNKNOWN) {
        p->type = type;
        p->first = at;
        return true;
    }
    const char *role = p->parent ? "a tuple element" :
                       index == r->root ? "the function result" : "a branch of 'if'";
    if (check_expected_type(c, at, p->type, type, role)) return true;
    note_position(active, index, p->first);
    return false;
}

static size_t tuple_positions(ActiveBindings *active, size_t index, Token at, size_t count) {
    ResultInference *r = &active->results;
    ResultPosition *p = &r->positions[index];
    if (p->count) {
        if (p->count == count) return p->children;
        name_location(&active->compilation->sources, at, "error: incompatible tuple arity\n");
        note_position(active, index, p->first);
        return 0;
    }

    size_t first = add_positions(r, index, count);
    if (!first) return 0;
    p = &r->positions[index];
    p->children = first;
    p->count = count;
    Token previous = p->first;
    p->first = at;
    // Open an earlier complete type only when a literal needs its positions.
    if (p->type != TYPE_UNKNOWN && !observe_type(active, index, previous, p->type)) return 0;
    return first;
}

// Resolve all destinations in the old scope. Compare binding indices across
// the whole pattern, including names in different nested tuples.
static bool resolve_destinations(const Source *source, Function *function,
                                 const ActiveBindings *active, size_t index,
                                 const Expression **seen, size_t *count) {
    Expression *node = &function->expressions.nodes[index];
    if (is_discard(source, node)) return true;
    if (node->kind == EXPR_UNIT) {
        node->type = TYPE_UNIT;
        return true;
    }
    if (node->kind == EXPR_TUPLE) {
        for (size_t i = 0; i < node->tuple.count; i++)
            if (!resolve_destinations(source, function, active, node->tuple.elements[i],
                                      seen, count)) return false;
        return true;
    }

    if (!check_assignment_target(source, function, active, index)) return false;
    for (size_t i = 0; i < *count; i++) {
        if (seen[i]->binding_index == node->binding_index) {
            declaration_error(source, node->token, "duplicate assignment destination");
            name_location(&active->compilation->sources, seen[i]->token,
                          "note: first destination here\n");
            return false;
        }
    }
    seen[(*count)++] = node;
    return true;
}

// A name can supply a whole type. Each discard leaves a separate open position.
static bool expect_pattern(const Source *source, Function *function, ActiveBindings *active,
                           Expression *node, size_t position) {
    if (is_discard(source, node)) return true;
    active->results.positions[position].target = node;
    if (node->kind != EXPR_TUPLE)
        return observe_type(active, position, node->token, node->type);

    size_t first = tuple_positions(active, position, node->token, node->tuple.count);
    if (!first) return false;
    for (size_t i = 0; i < node->tuple.count; i++) {
        Expression *child = &function->expressions.nodes[node->tuple.elements[i]];
        if (!expect_pattern(source, function, active, child, first + i)) return false;
    }
    return true;
}

static bool check_exiting_pattern(const Source *source, Function *function,
                                  ActiveBindings *active, Expression *target, Expression *node);

// Each expression is pending at most once. Blocks and tuples also need the
// completed type, but only integer literals need a deferred range check.
static bool remember_result(Function *function, ResultInference *r, size_t index,
                            Expression *node, bool negated) {
    if (!r->pending) {
        r->pending = calloc(function->expressions.count, sizeof *r->pending);
        if (!r->pending) {
            perror("calloc");
            return false;
        }
    }
    ResultPosition *p = &r->positions[index];
    PendingResult *item = &r->pending[r->pending_count++];
    *item = (PendingResult){.node = node, .directly_negated = negated, .next = p->pending};
    p->pending = item;
    return true;
}

static bool collect_result(const Source *source, Function *function, ActiveBindings *active,
                           size_t index, size_t position, bool negated) {
    Expression *node = &function->expressions.nodes[index];
    ResultInference *r = &active->results;
    Expression *target = r->positions[position].target;
    if (target && target->kind != EXPR_TUPLE)
        return visit_expected_expression(source, function, active, index,
                                         target->type, "the assigned value");
    if (expression_flow(function, index) == FLOW_EXITS) {
        if (target && (node->kind == EXPR_TUPLE || node->kind == EXPR_BLOCK ||
                       (node->kind == EXPR_IF && node->has_else)))
            return check_exiting_pattern(source, function, active, target, node);
        return visit_expression(source, function, active, index, TYPE_UNKNOWN);
    }

    if (node->kind == EXPR_BLOCK) {
        if (!visit_block(source, function, active, &node->block, TYPE_UNKNOWN, position))
            return false;
        if (!block_result(&node->block) &&
            !observe_type(active, position, node->token, TYPE_UNIT)) return false;
    } else if (node->kind == EXPR_IF && node->has_else) {
        if (!visit_expected_expression(source, function, active, node->condition_index,
                                       TYPE_BOOL, "the if condition")) return false;
        if (!collect_result(source, function, active, node->then_index, position, false) ||
            !collect_result(source, function, active, node->else_index, position, false))
            return false;
    } else if (node->kind == EXPR_TUPLE) {
        size_t first = tuple_positions(active, position, node->token, node->tuple.count);
        if (!first) return false;
        for (size_t i = 0; i < node->tuple.count; i++) {
            if (!collect_result(source, function, active, node->tuple.elements[i],
                                first + i, false)) return false;
        }
    } else if (needs_integer_type(function, index)) {
        if (!r->positions[position].integer) r->positions[position].integer = node;
        if (node->kind == EXPR_UNARY) {
            if (!collect_result(source, function, active, node->operand, position,
                                node->token.kind == TOKEN_MINUS)) return false;
        } else if (node->kind == EXPR_BINARY) {
            if (!collect_result(source, function, active, node->left, position, false))
                return false;
            if (is_shift(node->token.kind)) {
                if (!check_shift(source, function, active, node->token,
                                 TYPE_UNKNOWN, node->right)) return false;
            } else if (!collect_result(source, function, active, node->right, position, false))
                return false;
        }
    } else {
        // Check names, calls and function bodies while their scopes are live.
        if (!visit_expression(source, function, active, index, TYPE_UNKNOWN)) return false;
        return observe_type(active, position, node->token, node->type);
    }
    return remember_result(function, r, position, node, negated);
}

static bool finish_position(const Source *source, ActiveBindings *active, size_t index) {
    ResultInference *r = &active->results;
    ResultPosition *p = &r->positions[index];
    if (p->count) {
        AggregateType tuple = {.count = p->count};
        tuple.elements = calloc(tuple.count, sizeof *tuple.elements);
        if (!tuple.elements) {
            perror("calloc");
            return false;
        }
        for (size_t i = 0; i < tuple.count; i++) {
            size_t child = p->children + i;
            if (!finish_position(source, active, child)) {
                free(tuple.elements);
                return false;
            }
            tuple.elements[i] = r->positions[child].type;
        }
        if (!intern_tuple(&active->compilation->types, tuple, &p->type)) return false;
    }

    bool fixed = p->type != TYPE_UNKNOWN;
    if (!fixed) {
        p->type = p->integer ? TYPE_I32 : TYPE_UNIT;
        if (p->integer) p->first = p->integer->token;
    }
    if (p->integer && !is_integer(p->type)) {
        name_location(&active->compilation->sources, p->integer->token,
                      "error: an integer expression cannot supply this result\n");
        note_position(active, index, p->first);
        return false;
    }
    if (p->target) p->target->type = p->type;
    for (PendingResult *item = p->pending; item; item = item->next) {
        item->node->type = p->type;
        if (item->node->kind == EXPR_LEAF &&
            !check_integer_literal(source, item->node, item->directly_negated)) {
            if (fixed)
                name_location(&active->compilation->sources, p->first,
                              "note: result type inferred here\n");
            return false;
        }
    }
    return true;
}

// A field may run before the next one breaks or returns. Keep its destination
// type, but isolate this path from the evidence of any branch that finishes.
static bool check_exiting_pattern(const Source *source, Function *function,
                                  ActiveBindings *active, Expression *target, Expression *node) {
    size_t root = add_positions(&active->results, 0, 1);
    if (!root || !expect_pattern(source, function, active, target, root)) return false;
    if (node->kind == EXPR_TUPLE) {
        size_t first = tuple_positions(active, root, node->token, node->tuple.count);
        if (!first) return false;
        for (size_t i = 0; i < node->tuple.count; i++) {
            size_t child = node->tuple.elements[i];
            if (!collect_result(source, function, active, child, first + i, false)) return false;
            if (expression_flow(function, child) == FLOW_VALUE &&
                !finish_position(source, active, first + i)) return false;
        }
        return true;
    }

    // Even unreachable expressions are checked. A completed tail can still
    // need a type when an earlier statement or the condition always exits.
    if (node->kind == EXPR_BLOCK) {
        if (!visit_block(source, function, active, &node->block, TYPE_UNKNOWN, root))
            return false;
        const Statement *tail = block_result(&node->block);
        if (!tail || expression_flow(function, tail->value_index) == FLOW_EXITS) return true;
    } else {
        if (!visit_expected_expression(source, function, active, node->condition_index,
                                       TYPE_BOOL, "the if condition") ||
            !collect_result(source, function, active, node->then_index, root, false) ||
            !collect_result(source, function, active, node->else_index, root, false)) return false;
        if (expression_flow(function, node->then_index) == FLOW_EXITS &&
            expression_flow(function, node->else_index) == FLOW_EXITS) return true;
    }
    return finish_position(source, active, root);
}

static bool check_pattern_assignment(const Source *source, Function *function,
                                     ActiveBindings *active, const Statement *statement) {
    size_t target = statement->target_index;
    size_t capacity = pattern_capacity(&function->expressions, target);
    const Expression **seen = calloc(capacity, sizeof *seen);
    if (!seen) {
        perror("calloc");
        return false;
    }
    size_t count = 0;
    bool ok = resolve_destinations(source, function, active, target, seen, &count);
    free(seen);
    if (!ok) return false;

    // Keep the function's result root separate. The right side may contain a return.
    size_t root = add_positions(&active->results, 0, 1);
    Expression *pattern = &function->expressions.nodes[target];
    size_t value = statement->value_index;
    if (!root || !expect_pattern(source, function, active, pattern, root) ||
        !collect_result(source, function, active, value, root, false)) return false;
    return expression_flow(function, value) == FLOW_EXITS ||
           finish_position(source, active, root);
}

static bool infer_pair(const Source *source, Function *function, ActiveBindings *active,
                       size_t first, size_t second, TypeId *type) {
    ResultInference *r = &active->results;
    size_t root = add_positions(r, 0, 1);
    if (!root ||
        !collect_result(source, function, active, first, root, false) ||
        !collect_result(source, function, active, second, root, false)) return false;
    if (expression_flow(function, first) == FLOW_EXITS &&
        expression_flow(function, second) == FLOW_EXITS) return true;
    if (!finish_position(source, active, root)) return false;
    *type = r->positions[root].type;
    return true;
}

static bool visit_result(const Source *source, Function *function,
                         ActiveBindings *active, size_t index) {
    if (function->result_kind != TYPE_UNKNOWN)
        return visit_expected_expression(source, function, active, index,
                                         function->result_kind, "the function result");
    ResultInference *r = &active->results;
    if (!r->root) r->root = add_positions(r, 0, 1);
    return r->root && collect_result(source, function, active, index, r->root, false);
}

static bool finish_result(const Source *source, Function *function, ActiveBindings *active) {
    ResultInference *r = &active->results;
    if (!r->root) {
        function->result_kind = TYPE_UNIT;
        return true;
    }
    if (!finish_position(source, active, r->root)) return false;
    function->result_kind = r->positions[r->root].type;
    return true;
}

static bool visit_block(const Source *source, Function *function,
                        ActiveBindings *active, Block *block, TypeId expected,
                        size_t position) {
    size_t saved_count = active->count;
    bool saved_permission = active->allow_unsafe;
    active->allow_unsafe = saved_permission || block->is_unsafe;

    // Parameters share the outer block's scope. Nested blocks may shadow them.
    size_t scope_start = block == &function->body ? 0 : saved_count;
    bool ok = true;

    for (size_t i = 0; i < block->count && ok; i++) {
        Statement *statement = &block->statements[i];
        bool loop_exit = statement->kind == STMT_BREAK || statement->kind == STMT_CONTINUE;
        bool leaves_initialiser = statement->kind == STMT_RETURN
                                || (loop_exit && active->loop_depth == 0);
        if (in_required_initialiser(active) && leaves_initialiser) {
            Token at = statement->keyword;
            fprintf(stderr, "%s:%zu:%zu: compile-time error: ", source->path, at.line, at.column);
            fwrite(&source->bytes[at.start], 1, at.length, stderr);
            fputs(" cannot leave an initialiser\n", stderr);
            if (active->constant) note_constant(source, active->constant->name);
            ok = false;
            break;
        }
        switch (statement->kind) {
        case STMT_DECLARATION:
            ok = check_declaration(source, function, active, scope_start, statement);
            break;
        case STMT_ASSIGNMENT: {
            if (statement->has_pattern) {
                ok = check_pattern_assignment(source, function, active, statement);
                break;
            }
            ok = check_assignment_target(source, function, active, statement->target_index);
            if (!ok) {
                break;
            }

            Token op = statement->assignment_operator;
            const Expression *target = &function->expressions.nodes[statement->target_index];
            if (op.kind == TOKEN_ASSIGN || takes_matching_integers(op.kind)) {
                ok = visit_expected_expression(source, function, active, statement->value_index,
                                               target->type, "the assigned value");
                if (ok && op.kind != TOKEN_ASSIGN) {
                    TypeId right = operand_value_type(function, statement->value_index);
                    ok = check_integer_operands(source, op, target->type, right);
                }
            } else {
                ok = check_shift(source, function, active, op, target->type,
                                 statement->value_index);
            }
            break;
        }
        case STMT_RETURN:
        case STMT_RESULT: {
            size_t index = statement->value_index;
            if (statement->kind == STMT_RETURN) {
                ok = visit_result(source, function, active, index);
            } else if (block == &function->body) {
                // An unreachable final expression is checked but cannot add a result.
                if (function->result_kind == TYPE_UNKNOWN &&
                    block_flow(function, block) == FLOW_EXITS)
                    ok = visit_expression(source, function, active, index, TYPE_UNKNOWN);
                else
                    ok = visit_result(source, function, active, index);
            } else if (position) {
                ok = collect_result(source, function, active, index, position, false);
            } else {
                ok = visit_expression(source, function, active, index, expected);
            }
            break;
        }
        case STMT_DISCARD:
            ok = visit_expression(source, function, active, statement->value_index, TYPE_UNKNOWN);
            break;
        case STMT_EXPRESSION:
            ok = visit_expected_expression(source, function, active, statement->value_index,
                                           TYPE_UNIT, "a standalone expression");
            break;
        case STMT_WHILE:
            ok = visit_expected_expression(source, function, active, statement->condition_index,
                                           TYPE_BOOL, "the while condition");
            if (ok) {
                active->loop_depth++;
                ok = visit_expected_expression(source, function, active, statement->body_index,
                                               TYPE_UNIT, "the while body");
                active->loop_depth--;
            }
            break;
        case STMT_BREAK:
        case STMT_CONTINUE:
            if (active->loop_depth == 0) {
                Token keyword = statement->keyword;
                const char *name = statement->kind == STMT_BREAK ? "break" : "continue";
                fprintf(stderr, "%s:%zu:%zu: error: '%s' requires an enclosing loop body\n",
                        source->path, keyword.line, keyword.column, name);
                ok = false;
            }
            break;
        }
    }

    active->count = saved_count;
    active->allow_unsafe = saved_permission;
    return ok;
}

static bool duplicate_name(const Source *source, const char *kind,
                           Token name, Token previous) {
    fprintf(stderr, "%s:%zu:%zu: error: duplicate %s '",
            source->path, name.line, name.column, kind);
    fwrite(&source->bytes[name.start], 1, name.length, stderr);
    fputs("'\n", stderr);
    fprintf(stderr, "%s:%zu:%zu: note: previous declaration is here\n",
            source->path, previous.line, previous.column);
    return false;
}

static void identify_intrinsic(const Source *source, Function *function) {
    static const char *const names[] = {
        [INTRINSIC_POP_COUNT] = "bits.pop_count",
        [INTRINSIC_LINUX_SYSCALL] = "linux.syscall",
        [INTRINSIC_SIZE] = "layout.size",
        [INTRINSIC_ALIGN] = "layout.align",
        [INTRINSIC_OFFSET] = "layout.offset"
    };

    Token name = function->intrinsic_name;
    // Compare the contents, keeping the original quoted token for diagnostics.
    name.start++;
    name.length -= 2;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (names[i] && spelling_equals(source, &name, names[i])) {
            function->intrinsic_kind = (IntrinsicKind)i;
            break;
        }
    }

}

static bool is_core_source(const Compilation *c, size_t module_id);

static bool check_intrinsic(const Source *source, const TypeNodes *types,
                            Function *function, const Compilation *c) {
    const Target *target = c->target;
    Token name = function->intrinsic_name;
    name.start++;
    name.length -= 2;
    if (function->intrinsic_kind == INTRINSIC_NONE)
        return declaration_error(source, name, "unknown intrinsic");
    if (spelling_equals(source, &function->name, "main"))
        return declaration_error(source, function->name, "main cannot be an intrinsic");
    if (function->ordinary_parameter_count != function->parameter_count)
        return declaration_error(source, name, "an intrinsic cannot have contextual parameters");
    if (is_layout_query(function->intrinsic_kind)) {
        if (!function->is_public || !is_core_source(c, function->module_id))
            return declaration_error(source, name, "layout queries belong in the selected public core");
        if (function->type_parameter_count != 1 || function->type_parameters[0].bound_count ||
            function->type_parameters[0].default_type != NO_TYPE_SYNTAX ||
            function->is_unsafe || function->abi != ABI_AVA || function->parameter_count ||
            function->ellipsis.kind == TOKEN_ELLIPSIS || function->result_kind != TYPE_USIZE)
            return declaration_error(source, name,
                "a layout query requires one plain type parameter, no value parameters and result usize");
        if (function->takes_path != (function->intrinsic_kind == INTRINSIC_OFFSET))
            return declaration_error(source, name, "only layout.offset requires (.path)");
        return true;
    }
    if (function->takes_path)
        return declaration_error(source, name, "only layout.offset accepts (.path)");
    bool syscall = function->intrinsic_kind == INTRINSIC_LINUX_SYSCALL;
    if (function->parameter_count != 1) {
        const char *message = syscall ? "linux.syscall requires one fixed parameter"
                                      : "bits.pop_count requires one parameter";
        return declaration_error(source, name, message);
    }

    const Parameter *p = &function->parameters[0];
    if (p->is_mutable)
        return declaration_error(source, p->name, "an intrinsic parameter cannot be var");
    if (p->has_default)
        return declaration_error(source, p->name, "an intrinsic parameter cannot have a default");

    if (syscall) {
        if (!string_equals(target->os, "linux") || !string_equals(target->arch, "x86_64"))
            return declaration_error(source, name, "linux.syscall requires Linux x86-64");
        if (!function->is_unsafe)
            return declaration_error(source, function->name, "linux.syscall must be unsafe");
        if (function->ellipsis.kind != TOKEN_ELLIPSIS)
            return declaration_error(source, name, "linux.syscall requires a trailing '...'");
        if (p->type_kind != TYPE_USIZE)
            return declaration_error(source, type_node(types, p->type)->first,
                                     "linux.syscall requires a usize number");
        if (function->result_kind != TYPE_I64)
            return declaration_error(source, type_node(types, function->return_type)->first,
                                     "linux.syscall must return i64");
        return true;
    }

    if (!is_integer(p->type_kind))
        return declaration_error(source, type_node(types, p->type)->first,
                                 "bits.pop_count requires an integer");
    if (function->result_kind != p->type_kind)
        return declaration_error(source, type_node(types, function->return_type)->first,
                                 "bits.pop_count must return its parameter type");
    return true;
}

static bool is_c_scalar(TypeId type) {
    switch (type) {
    case TYPE_I8:  case TYPE_I16: case TYPE_I32: case TYPE_I64:
    case TYPE_U8:  case TYPE_U16: case TYPE_U32: case TYPE_U64:
    case TYPE_USIZE: case TYPE_BOOL:
        return true;
    default:
        return false;
    }
}

// resolve_type checks the inputs and result before interning a callback.
// By the time we see its ID here, only its calling convention remains to check.
static bool is_c_value(const Compilation *c, TypeId type) {
    if (is_c_scalar(type)) return true;
    const Signature *sig = signature_for(&c->types, type);
    return sig && sig->abi == ABI_C;
}

// C permits void as a result, but never as a parameter value.
static bool is_c_result(const Compilation *c, TypeId type) {
    return type == TYPE_UNIT || is_c_value(c, type);
}

static bool check_bounds(const Compilation *c, const TypeParameter *p, TypeId type, Token at);
static bool resolve_bounds(Compilation *c, Function *fn, TypeParameter *parameter);
static bool check_type_defaults(Compilation *c, Function *fn);

static Function structure_header(const Structure *decl) {
    return (Function){.module_id = decl->module_id, .name = decl->name,
        .type_parameters = decl->type_parameters, .type_parameter_count = decl->type_parameter_count,
        .type_scope = decl->scope};
}

// Resolving field types precedes closed implementation heads and the
// field layouts needed by derived comparisons. Keep the original use site.
static bool field_bound(Compilation *c, const TypeParameter *param, TypeId type, Token site) {
    TypeTable *table = &c->types;
    if (!param->bound_count) return true;
    if (!table->resolving_fields) return check_bounds(c, param, type, site);
    if (table->bound_count == table->bound_capacity) {
        FieldBound *items = grow_type_array(table->pending_bounds, &table->bound_capacity,
                                            sizeof *items);
        if (!items) return false;
        table->pending_bounds = items;
    }
    table->pending_bounds[table->bound_count++] = (FieldBound){param, type, site};
    return true;
}

static bool check_field_bounds(Compilation *c) {
    TypeTable *table = &c->types;
    for (size_t i = 0; i < table->bound_count; i++) {
        FieldBound use = table->pending_bounds[i];
        if (!check_bounds(c, use.parameter, use.argument, use.site)) return false;
    }
    table->bound_count = 0;
    return true;
}

static bool resolve_application_body(Compilation *c, size_t module_id, TypeScope scope,
                                     const TypeSyntax *node, TypeId *id) {
    const TypeSyntax *path = type_node(&c->program.types, node->child);
    const Source *source = &c->sources.items[path->first.source_id];
    const ModuleName *name = type_path(c, module_id, path);
    if (!name) return false;
    if (name->kind != NAME_STRUCTURE)
        return declaration_error(source, path->last, "expected a generic structure");
    const Structure *decl = &c->program.structures[name->target];
    size_t count = decl->type_parameter_count;
    if (!count || node->argument_count > count)
        return declaration_error(source, path->last, "wrong number of structure type arguments");
    TypeId *args = calloc(count, sizeof *args);
    if (!args) { perror("calloc"); return false; }
    bool named = false, ok = true;
    for (size_t i = 0; ok && i < node->argument_count; i++) {
        TypeArgument arg = node->arguments[i];
        size_t slot = i;
        if (arg.label.length) {
            named = true;
            for (slot = 0; slot < count; slot++)
                if (same_spelling(&c->sources, arg.label, decl->type_parameters[slot].name)) break;
            if (slot == count || args[slot]) {
                ok = declaration_error(source, arg.label, slot == count
                    ? "unknown type parameter" : "duplicate type argument");
                break;
            }
        } else if (named) {
            ok = declaration_error(source, path->last, "positional type argument after named argument");
            break;
        }
        ok = resolve_type(c, module_id, scope, arg.type, &args[slot]);
    }
    TypeScope parameters = decl->scope;
    parameters.arguments = args;
    for (size_t i = 0; ok && i < count; i++) {
        const TypeParameter *p = &decl->type_parameters[i];
        if (!args[i]) {
            if (p->default_type == NO_TYPE_SYNTAX)
                ok = declaration_error(source, path->last, "missing structure type argument");
            else
                ok = resolve_type(c, decl->module_id, parameters, p->default_type, &args[i]);
        }
        if (ok) ok = field_bound(c, p, args[i], path->last);
    }
    if (ok) ok = intern_structure(&c->types, name->target, args, count, id);
    free(args);
    return ok && (c->types.resolving_fields || prepare_shape(c, *id, 0));
}

static bool resolve_application(Compilation *c, size_t module_id, TypeScope scope,
                                const TypeSyntax *node, TypeId *id) {
    if (c->types.application_depth >= MAX_APPLICATION_DEPTH) {
        Token at = type_node(&c->program.types, node->child)->first;
        return declaration_error(&c->sources.items[at.source_id], at,
                                 "compiler type application depth limit reached");
    }
    c->types.application_depth++;
    bool ok = resolve_application_body(c, module_id, scope, node, id);
    c->types.application_depth--;
    return ok;
}

static bool resolve_type(Compilation *c, size_t module_id, TypeScope scope,
                         TypeSyntaxIndex index, TypeId *id) {
    const TypeNodes *types = &c->program.types;
    const TypeSyntax *node = ungroup_type(types, index);
    const Source *source = &c->sources.items[node->first.source_id];
    if (node->kind == TYPE_SYNTAX_NAME && node->self_impl) {
        const ImplBlock *block = &c->program.impls[node->self_impl - 1];
        return resolve_type(c, block->module_id, scope, block->target, id);
    }
    if (node->kind == TYPE_SYNTAX_NAME) {
        for (size_t i = 0; i < scope.count; i++) {
            TypeId candidate = scope.first + (TypeId)i;
            const TypeEntry *entry = type_entry(&c->types, candidate);
            if (entry->parameter->is_self ? spelling_equals(source, &node->first, "Self")
                                          : same_spelling(&c->sources, node->first, entry->parameter->name)) {
                *id = scope.arguments ? scope.arguments[i] : candidate;
                return true;
            }
        }
    }
    if (node->kind == TYPE_SYNTAX_TUPLE) {
        AggregateType tuple = {.count = node->tuple.count};
        tuple.elements = calloc(tuple.count, sizeof *tuple.elements);
        if (!tuple.elements) {
            perror("calloc");
            return false;
        }
        for (size_t i = 0; i < tuple.count; i++) {
            if (!resolve_type(c, module_id, scope, node->tuple.elements[i], &tuple.elements[i])) {
                free(tuple.elements);
                return false;
            }
        }
        return intern_tuple(&c->types, tuple, id);
    }
    if (node->kind == TYPE_SYNTAX_APPLY)
        return resolve_application(c, module_id, scope, node, id);
    if (node->kind != TYPE_SYNTAX_FUNCTION) {
        *id = type_from_syntax(source, node);
        if (*id != TYPE_UNKNOWN) return true;

        const ModuleName *entry = type_path(c, module_id, node);
        if (!entry) return false;
        if (!is_type_name(entry))
            return call_error(&c->sources, node->last, "expected a type, found", node->last);
        if (entry->kind == NAME_STRUCTURE && c->program.structures[entry->target].type_parameter_count) {
            TypeSyntax omitted = {.child = (TypeSyntaxIndex)(node - types->nodes)};
            return resolve_application(c, module_id, scope, &omitted, id);
        }
        *id = owner_type(c, entry);
        return true;
    }

    Signature s = {.abi = node->abi, .is_unsafe = node->is_unsafe};
    if (!allocate_inputs(&s, node->ordinary_count, node->input_count)) return false;
    for (size_t i = 0; i < s.count; i++) {
        TypeInput input = node->inputs[i];
        if (i >= s.ordinary_count) {
            if (s.abi == ABI_C) {
                free_signature(&s);
                return declaration_error(source, input.role,
                                         "a C function cannot have contextual parameters");
            }
            size_t role = i - s.ordinary_count;
            for (size_t j = 0; j < role; j++) {
                if (same_spelling(&c->sources, input.role, s.roles[j])) {
                    Token previous = s.roles[j];
                    free_signature(&s);
                    return duplicate_name(source, "contextual parameter", input.role, previous);
                }
            }
            s.roles[role] = input.role;
        }
        if (!resolve_type(c, module_id, scope, input.type, &s.parameters[i])) {
            free_signature(&s);
            return false;
        }
        if (s.abi == ABI_C && !is_c_value(c, s.parameters[i])) {
            free_signature(&s);
            return declaration_error(source, type_node(types, input.type)->first,
                                     "unsupported C parameter type");
        }
    }
    if (!resolve_type(c, module_id, scope, node->child, &s.result)) {
        free_signature(&s);
        return false;
    }
    if (s.abi == ABI_C && !is_c_result(c, s.result)) {
        free_signature(&s);
        return declaration_error(source, type_node(types, node->child)->first,
                                 "unsupported C result type");
    }
    return intern_signature(c, s, id);
}

// Direct calls still use the declaration for labels, defaults and mutability.
// Only the contextual names form part of the callable type.
// A path into a parameter is saved relative to its declaring structure.
// The caller later splices it into the path to the supplied argument.
typedef struct {
    FieldStep steps[MAX_INLINE_DEPTH];
    size_t count;
} InlineWalk;

static bool summarise(Compilation *c, size_t owner, InlineWalk *walk);

static bool inline_limit(void) {
    fputs("compiler inline containment depth limit reached\n", stderr);
    return false;
}

static bool follow_field(Compilation *c, size_t owner, size_t start, TypeId id,
                         InlineWalk *walk) {
    const TypeEntry *entry = type_entry(&c->types, id);
    if (!entry || entry->kind == KIND_FUNCTION) return true;
    Structure *decl = &c->program.structures[owner];
    if (entry->kind == KIND_PARAMETER) {
        size_t slot = id - decl->scope.first;
        if (slot >= decl->scope.count) return false;
        InlinePath *path = &decl->embedded[slot];
        if (path->count) return true;
        path->count = walk->count - start;
        path->steps = calloc(path->count, sizeof *path->steps);
        if (!path->steps) { perror("calloc"); return false; }
        memcpy(path->steps, walk->steps + start, path->count * sizeof *path->steps);
        return true;
    }
    if (entry->kind == KIND_TUPLE) {
        const AggregateType *tuple = tuple_for(&c->types, id);
        for (size_t i = 0; i < tuple->count; i++)
            if (!follow_field(c, owner, start, tuple->elements[i], walk)) return false;
        return true;
    }
    if (!summarise(c, entry->index, walk)) return false;
    const Structure *child = &c->program.structures[entry->index];
    for (size_t i = 0; i < entry->argument_count; i++) {
        InlinePath path = child->embedded[i];
        if (!path.count) continue;
        if (path.count > MAX_INLINE_DEPTH - walk->count) return inline_limit();
        memcpy(walk->steps + walk->count, path.steps, path.count * sizeof *path.steps);
        walk->count += path.count;
        if (!follow_field(c, owner, start, entry->arguments[i], walk)) return false;
        walk->count -= path.count;
    }
    return true;
}

static bool summarise(Compilation *c, size_t owner, InlineWalk *walk) {
    Structure *decl = &c->program.structures[owner];
    if (decl->state == STRUCT_COMPLETE) return true;
    if (decl->state == STRUCT_VISITING) {
        name_location(&c->sources, walk->steps[walk->count - 1].field,
                      "error: recursive structure by value: ");
        size_t i = 0;
        while (i < walk->count && walk->steps[i].owner != owner) i++;
        for (; i < walk->count; i++) {
            FieldStep step = walk->steps[i];
            Token name = c->program.structures[step.owner].name;
            fwrite(c->sources.items[name.source_id].bytes + name.start, 1, name.length, stderr);
            fputc('.', stderr);
            fwrite(c->sources.items[step.field.source_id].bytes + step.field.start,
                   1, step.field.length, stderr);
            fputs(" -> ", stderr);
        }
        Token name = decl->name;
        fwrite(c->sources.items[name.source_id].bytes + name.start, 1, name.length, stderr);
        fputc('\n', stderr);
        return false;
    }
    if (walk->count == MAX_INLINE_DEPTH) return inline_limit();
    decl->state = STRUCT_VISITING;
    size_t start = walk->count;
    for (size_t i = 0; i < decl->field_count; i++) {
        const Field *field = &decl->fields[i];
        walk->steps[walk->count++] = (FieldStep){owner, field->name};
        if (!follow_field(c, owner, start, field->type_kind, walk)) return false;
        walk->count = start;
    }
    decl->state = STRUCT_COMPLETE;
    return true;
}

// Follow exposed type mentions, including the signature of a callback.
// Type arguments are visible to callers, even when the fields are private.
static bool public_value_type(const Compilation *c, TypeId id, Token at, const char *message) {
    const Structure *decl = structure_for(c, id);
    if (decl && !decl->is_public && !decl->external_module.length) {
        call_error(&c->sources, at, message, decl->name);
        name_location(&c->sources, decl->name, "note: private type declared here\n");
        return false;
    }
    if (decl) {
        const TypeEntry *entry = type_entry(&c->types, id);
        for (size_t i = 0; i < entry->argument_count; i++)
            if (!public_value_type(c, entry->arguments[i], at, message)) return false;
        return true;
    }
    const AggregateType *tuple = tuple_for(&c->types, id);
    if (tuple) {
        for (size_t i = 0; i < tuple->count; i++)
            if (!public_value_type(c, tuple->elements[i], at, message)) return false;
    }
    const Signature *sig = signature_for(&c->types, id);
    if (sig) {
        for (size_t i = 0; i < sig->count; i++)
            if (!public_value_type(c, sig->parameters[i], at, message)) return false;
        return public_value_type(c, sig->result, at, message);
    }
    return true;
}

static bool queue_defaults(Compilation *c, TypeId id);

// Resolve a requested application's immediate fields, then visit only the
// children stored inline. In particular a callback does not request its result.
static bool prepare_shape(Compilation *c, TypeId id, size_t depth) {
    TypeTable *table = &c->types;
    const TypeEntry *entry = type_entry(table, id);
    if (!entry || entry->kind == KIND_FUNCTION || entry->kind == KIND_PARAMETER) return true;
    if (entry->planning == STRUCT_COMPLETE) return true;
    if (depth >= MAX_INLINE_DEPTH) return inline_limit();
    if (entry->planning == STRUCT_VISITING) {
        fputs("recursive concrete layout\n", stderr);
        return false;
    }
    size_t slot = id - FIRST_DYNAMIC;
    table->entries[slot].planning = STRUCT_VISITING;
    if (entry->argument_count) {
        const Structure *decl = &c->program.structures[entry->index];
        TypeScope scope = decl->scope;
        scope.arguments = entry->arguments;
        AggregateType *shape = calloc(1, sizeof *shape);
        if (!shape) { perror("calloc"); return false; }
        table->entries[slot].application = shape;
        shape->count = decl->field_count;
        if (shape->count) {
            shape->elements = calloc(shape->count, sizeof *shape->elements);
            if (!shape->elements) { perror("calloc"); return false; }
        }
        // A nested application may move both the entry and tuple arrays.
        bool saved = table->resolving_fields;
        table->resolving_fields = true;
        bool ok = true;
        for (size_t i = 0; ok && i < shape->count; i++)
            ok = resolve_type(c, decl->module_id, scope, decl->fields[i].type, &shape->elements[i]);
        table->resolving_fields = saved;
        if (!ok) return false;
    }
    const AggregateType *shape = aggregate_for(table, id);
    if (!shape) return false;
    size_t count = shape->count;
    const TypeId *children = shape->elements;
    for (size_t i = 0; i < count; i++)
        if (!prepare_shape(c, children[i], depth + 1)) return false;
    TypeEntry *current = &table->entries[slot];
    if (current->argument_count && !queue_defaults(c, id)) return false;
    current->planning = STRUCT_COMPLETE;
    AggregateType *ready = current->kind == KIND_TUPLE ? &table->tuples[current->index]
        : current->argument_count ? current->application : &table->structure_shapes[current->index];
    return plan_components(table, ready);
}

// All fields have checked types and no by-value cycle remains. Copy only
// the immediate type IDs. Names and defaults stay with the declaration.
static bool record_structure_shapes(Compilation *c) {
    TypeTable *table = &c->types;
    size_t count = c->program.structure_count;
    if (!count) return true;
    table->structure_shapes = calloc(count, sizeof *table->structure_shapes);
    if (!table->structure_shapes) {
        perror("calloc");
        return false;
    }
    table->structure_count = count;
    for (size_t i = 0; i < count; i++) {
        const Structure *decl = &c->program.structures[i];
        AggregateType *shape = &table->structure_shapes[i];
        shape->count = decl->field_count;
        if (!shape->count) continue;
        shape->elements = calloc(shape->count, sizeof *shape->elements);
        if (!shape->elements) {
            perror("calloc");
            return false;
        }
        for (size_t j = 0; j < shape->count; j++)
            shape->elements[j] = decl->fields[j].type_kind;
    }
    for (size_t i = 0; i < count; i++) {
        const Structure *decl = &c->program.structures[i];
        if (!decl->type_parameter_count) {
            if (!prepare_shape(c, decl->id, 0)) return false;
        } else {
            // Even an unused template may contain a fully specified field.
            // Only closed applications schedule concrete default checks.
            for (size_t j = 0; j < decl->field_count; j++)
                if (!prepare_shape(c, decl->fields[j].type_kind, 0)) return false;
        }
    }
    // A callback's signature can mention tuples outside the field graph.
    for (size_t i = 0; i < table->tuple_count; i++) {
        if (!plan_components(table, &table->tuples[i])) return false;
    }
    return true;
}

static bool resolve_structures(Compilation *c) {
    Program *program = &c->program;
    for (size_t i = 0; i < program->structure_count; i++) {
        Structure *decl = &program->structures[i];
        Function head = structure_header(decl);
        for (size_t j = 0; j < decl->type_parameter_count; j++)
            if (!resolve_bounds(c, &head, &decl->type_parameters[j])) return false;
    }
    c->types.resolving_fields = true;
    for (size_t i = 0; i < program->structure_count; i++) {
        Structure *decl = &program->structures[i];
        const Source *source = &c->sources.items[decl->name.source_id];
        for (size_t j = 0; j < decl->field_count; j++) {
            Field *field = &decl->fields[j];
            for (size_t k = 0; k < j; k++) {
                Token previous = decl->fields[k].name;
                if (same_name(source, field->name, previous))
                    return duplicate_name(source, "field", field->name, previous);
            }
            if (!resolve_type(c, decl->module_id, decl->scope,
                              field->type, &field->type_kind)) return false;
            if (field->is_public && !public_value_type(c, field->type_kind, field->name,
                                                       "public field exposes private type"))
                return false;
        }
    }

    for (size_t i = 0; i < program->structure_count; i++) {
        Function head = structure_header(&program->structures[i]);
        if (!check_type_defaults(c, &head)) return false;
    }

    // Verify repeated external descriptions before planning storage.
    for (size_t i = 0; i < program->structure_count; i++) {
        const Structure *b = &program->structures[i], *a = structure_for(c, b->id);
        if (a == b) continue;
        size_t j = 0;
        while (j < a->field_count && j < b->field_count) {
            const Field *x = &a->fields[j], *y = &b->fields[j];
            if (!same_spelling(&c->sources, x->name, y->name) ||
                x->is_public != y->is_public || x->type_kind != y->type_kind ||
                x->has_default != y->has_default) break;
            j++;
        }
        if (j == a->field_count && j == b->field_count) continue;
        Token here = j < b->field_count ? b->fields[j].name : b->name;
        Token prior = j < a->field_count ? a->fields[j].name : a->name;
        call_error(&c->sources, here, "conflicting field in external structure", b->external_name);
        name_location(&c->sources, prior, "note: previous description here\n");
        return false;
    }

    // All edges now refer to stable IDs. This walk adds no new types.
    for (size_t i = 0; i < program->structure_count; i++) {
        InlineWalk walk = {0};
        if (!summarise(c, i, &walk)) return false;
    }
    c->types.resolving_fields = false;
    return record_structure_shapes(c);
}

// Target object layout =======================================================
//
// Offsets are in bytes from the enclosing object. ComponentRange still
// counts interpreter cells or machine words. Neither can replace the other.

static bool align_size(uint64_t size, uint64_t alignment, uint64_t limit,
                       uint64_t *result) {
    uint64_t remainder = size % alignment;
    uint64_t padding = remainder ? alignment - remainder : 0;
    if (size > limit || padding > limit - size) return false;
    *result = size + padding;
    return true;
}

static bool layout_overflow(const Compilation *c, TypeId id, Token at) {
    if (at.length) name_location(&c->sources, at, "error: ");
    else fputs("error: ", stderr);
    fputs("object too large for target: ", stderr);
    write_checked_type(stderr, c, id);
    fputc('\n', stderr);
    return false;
}

// Call after checking containment. This walk interns no types, so entries
// stay put across recursive calls. The caller borrows the offset array.
static bool layout_of(Compilation *c, TypeId id, ObjectLayout *out) {
    if (id == TYPE_UNIT) {
        *out = (ObjectLayout){.alignment = 1};
        return true;
    }
    bool word = id == TYPE_USIZE || signature_for(&c->types, id);
    if (word || id == TYPE_BOOL || is_integer(id)) {
        uint64_t bytes;
        if (id == TYPE_BOOL) bytes = 1;
        else if (word) bytes = c->target->pointer_width / 8;
        else bytes = value_width(id) / 8;
        *out = (ObjectLayout){.size = bytes, .alignment = bytes};
        return true;
    }

    const Structure *decl = structure_for(c, id);
    const AggregateType *shape = aggregate_for(&c->types, id);
    if (!shape) return false;
    ObjectLayout *cached = &c->types.entries[id - FIRST_DYNAMIC].layout;
    if (cached->alignment) {
        *out = *cached;
        return true;
    }

    size_t count = shape->count;
    ObjectLayout layout = {.alignment = 1};
    if (count) {
        layout.offsets = calloc(count, sizeof *layout.offsets);
        if (!layout.offsets) {
            perror("calloc");
            return false;
        }
    }

    uint64_t limit = UINT64_MAX >> (64 - c->target->pointer_width);
    for (size_t i = 0; i < count; i++) {
        TypeId type = shape->elements[i];
        ObjectLayout child;
        if (!layout_of(c, type, &child)) {
            free(layout.offsets);
            return false;
        }

        uint64_t offset;
        if (!align_size(layout.size, child.alignment, limit, &offset) ||
            child.size > limit - offset) {
            free(layout.offsets);
            return layout_overflow(c, id, decl ? decl->fields[i].name : (Token){0});
        }
        layout.offsets[i] = offset;
        layout.size = offset + child.size;
        if (child.alignment > layout.alignment) layout.alignment = child.alignment;
    }

    // A second object placed immediately after this one must also be aligned.
    if (!align_size(layout.size, layout.alignment, limit, &layout.size)) {
        free(layout.offsets);
        return layout_overflow(c, id, decl ? decl->name : (Token){0});
    }
    *cached = layout;
    *out = layout;
    return true;
}

static bool needs_layout(const TypeTable *types, const TypeEntry *entry) {
    if (entry->kind == KIND_STRUCTURE) {
        if (!entry->argument_count) return true;
        const AggregateType *shape = entry->application;
        return shape && (!shape->count || shape->ranges);
    }
    if (entry->kind != KIND_TUPLE) return false;
    const AggregateType *tuple = &types->tuples[entry->index];
    return !tuple->count || tuple->ranges;
}

static bool plan_layouts(Compilation *c) {
    for (size_t i = 0; i < c->types.count; i++) {
        if (!needs_layout(&c->types, &c->types.entries[i])) continue;
        ObjectLayout layout;
        if (!layout_of(c, FIRST_DYNAMIC + (TypeId)i, &layout)) return false;
    }
    return true;
}

// Checked function signatures ================================================

static bool record_signature(Compilation *c, Function *fn) {
    Signature s = {.abi = fn->abi, .is_unsafe = fn->is_unsafe, .result = fn->result_kind};
    if (!allocate_inputs(&s, fn->ordinary_parameter_count, fn->parameter_count)) return false;
    for (size_t i = 0; i < s.count; i++) {
        s.parameters[i] = fn->parameters[i].type_kind;
        if (i >= s.ordinary_count) s.roles[i - s.ordinary_count] = fn->parameters[i].name;
    }
    return intern_signature(c, s, &fn->signature_id);
}

static bool check_literal_shape(const Compilation *c, const Function *fn,
                                const Signature *expected) {
    const Source *source = &c->sources.items[fn->name.source_id];
    if (fn->abi != expected->abi)
        return declaration_error(source, fn->name, expected->abi == ABI_C
            ? "expected an explicit 'abi \"c\"' function" : "expected an Ava function");
    if (fn->is_unsafe != expected->is_unsafe)
        return declaration_error(source, fn->name, expected->is_unsafe
            ? "expected an unsafe function" : "expected a safe function");
    if (fn->ordinary_parameter_count != expected->ordinary_count ||
        fn->parameter_count != expected->count)
        return declaration_error(source, fn->name,
                                 "parameter counts do not match the expected function type");

    for (size_t i = expected->ordinary_count; i < expected->count; i++) {
        Token name = fn->parameters[i].name;
        Token role = expected->roles[i - expected->ordinary_count];
        if (!same_spelling(&c->sources, name, role))
            return call_error(&c->sources, name, "expected contextual parameter", role);
    }
    return true;
}

// A callback can have known inputs while its result still needs a body.
static bool check_signature(Compilation *c, Function *function, const Signature *sig) {
    if (function->impl_id) {
        const ImplBlock *block = &c->program.impls[function->impl_id - 1];
        if (block->count || block->closed) {
            if (!resolve_type(c, block->module_id, function->type_scope, block->target,
                              &function->receiver_type)) return false;
        } else function->receiver_type = owner_type(c, block->owner);
    }
    if (sig && !check_literal_shape(c, function, sig)) return false;

    // Resolving a written type can grow the type table. The input
    // array is separately allocated and the result is a stable type ID.
    const TypeId *inputs = sig ? sig->parameters : NULL;
    TypeId result = sig ? sig->result : TYPE_UNKNOWN;

    const Source *source = &c->sources.items[function->name.source_id];
    bool saw_default = false;
    for (size_t i = 0; i < function->parameter_count; i++) {
        Parameter *parameter = &function->parameters[i];
        Token name = parameter->name;

        for (size_t j = 0; j < i; j++) {
            Token previous = function->parameters[j].name;
            if (same_name(source, name, previous)) {
                return duplicate_name(source, "parameter", name, previous);
            }
        }

        if (i == 0 && function->is_method && parameter->type == NO_TYPE_SYNTAX) {
            if (function->is_requirement) {
                parameter->type_kind = function->type_scope.arguments
                                     ? function->type_scope.arguments[0] : function->type_scope.first;
            } else {
                parameter->type_kind = function->receiver_type;
            }
        } else if (parameter->type == NO_TYPE_SYNTAX) {
            if (!inputs) {
                call_error(&c->sources, name, "cannot infer the type of parameter", name);
                fputs("help: annotate the parameter or supply a function type\n", stderr);
                return false;
            }
            parameter->type_kind = inputs[i];
        } else {
            if (!resolve_type(c, function->module_id, function->type_scope,
                              parameter->type, &parameter->type_kind))
                return false;
            Token at = type_node(&c->program.types, parameter->type)->first;
            if (inputs && !check_expected_type(c, at, inputs[i], parameter->type_kind,
                                               "the parameter type")) return false;
        }

        if (i == function->ordinary_parameter_count) saw_default = false;
        if (parameter->has_default) {
            saw_default = true;
        } else if (saw_default) {
            fprintf(stderr, "%s:%zu:%zu: error: required parameter after a default\n",
                    source->path, name.line, name.column);
            return false;
        }
    }

    if (function->return_type == NO_TYPE_SYNTAX) {
        // With no expected signature the body will supply the result.
        function->result_kind = result;
        return true;
    }

    if (!resolve_type(c, function->module_id, function->type_scope,
                      function->return_type, &function->result_kind))
        return false;
    Token at = type_node(&c->program.types, function->return_type)->first;
    return check_expected_type(c, at, result, function->result_kind, "the result type");
}

static Token type_location(const TypeNodes *types, TypeSyntaxIndex index, Token fallback) {
    return index == NO_TYPE_SYNTAX ? fallback : type_node(types, index)->first;
}

static bool check_c_signature(const Compilation *c, const Function *fn) {
    const Source *source = &c->sources.items[fn->name.source_id];
    const TypeNodes *types = &c->program.types;
    const Target *target = c->target;
    if (fn->abi != ABI_C || !string_equals(target->os, "linux") ||
        !string_equals(target->arch, "x86_64"))
        return declaration_error(source, fn->abi_name, "only the Linux x86-64 C ABI is supported");

    if (fn->implementation == IMPL_SOURCE &&
        (spelling_equals(source, &fn->name, "main") ||
         spelling_equals(source, &fn->name, "_start"))) {
        return declaration_error(source, fn->name, fn->requests_c_export
            ? "cannot export a C name reserved for startup"
            : "cannot use a reserved startup name for a C ABI definition");
    }

    if (fn->ellipsis.kind == TOKEN_ELLIPSIS)
        return declaration_error(source, fn->ellipsis, "variadic C functions are not supported yet");

    if (fn->ordinary_parameter_count < fn->parameter_count) {
        const Parameter *first = &fn->parameters[fn->ordinary_parameter_count];
        return declaration_error(source, first->name, "a C function cannot have contextual parameters");
    }

    for (size_t i = 0; i < fn->parameter_count; i++) {
        const Parameter *p = &fn->parameters[i];
        if (p->is_mutable)
            return declaration_error(source, p->name, "a C parameter cannot be var");
        if (p->has_default)
            return declaration_error(source, p->name, "a C parameter cannot have a default");
        if (!is_c_value(c, p->type_kind))
            return declaration_error(source, type_location(types, p->type, p->name),
                                     "unsupported C parameter type");
    }

    if (!is_c_result(c, fn->result_kind))
        return declaration_error(source, type_location(types, fn->return_type, fn->name),
                                 "unsupported C result type");
    return true;
}

// An accessor may share a name with a stored value, but two callable
// declarations would make the meaning of value.name(...) ambiguous.
static bool check_method(const Compilation *c, const Function *function) {
    const ImplBlock *block = &c->program.impls[function->impl_id - 1];
    TypeId type = function->receiver_type;
    const Parameter *receiver = &function->parameters[0];
    if (receiver->type_kind != type)
        return check_expected_type(c, receiver->name, type, receiver->type_kind,
                                   "the receiver");

    const Structure *owner = structure_for(c, type);
    if (!owner || block->trait) return true;
    size_t i = field_index(&c->sources, owner, function->name);
    if (i == SIZE_MAX || !signature_for(&c->types, owner->fields[i].type_kind)) return true;
    call_error(&c->sources, function->name, "method conflicts with callable field",
               function->name);
    name_location(&c->sources, owner->fields[i].name, "note: field declared here\n");
    return false;
}

static bool resolve_bounds(Compilation *c, Function *fn, TypeParameter *parameter) {
    for (size_t i = 0; i < parameter->bound_count; i++) {
        Bound *bound = &parameter->bounds[i];
        const TypeSyntax *path = type_node(&c->program.types, bound->path);
        if (path->kind != TYPE_SYNTAX_NAME && path->kind != TYPE_SYNTAX_QUALIFIED)
            return declaration_error(&c->sources.items[path->first.source_id], path->first,
                                     "expected a trait path");
        const ModuleName *entry = type_path(c, fn->module_id, path);
        if (!entry) return false;
        if (entry->kind != NAME_TRAIT)
            return call_error(&c->sources, path->last, "expected a trait, found", path->last);
        bound->trait = &c->program.traits[entry->target];
        for (size_t j = 0; j < i; j++) {
            if (parameter->bounds[j].trait != bound->trait) continue;
            call_error(&c->sources, path->last, "duplicate bound", path->last);
            Token first = type_node(&c->program.types, parameter->bounds[j].path)->last;
            name_location(&c->sources, first, "note: first bound here\n");
            return false;
        }
    }
    return true;
}

// Allocate the whole list before interning a tuple or function containing T.
// A fresh slot makes the type rigid even if another declaration also says T.
static bool declare_type_parameters(Compilation *c, Function *fn) {
    const Source *source = &c->sources.items[fn->name.source_id];
    if ((fn->implementation != IMPL_SOURCE && !is_layout_query(fn->intrinsic_kind)) ||
        fn->abi != ABI_AVA ||
        fn->requests_c_export)
        return declaration_error(source, fn->name, "expected an ordinary generic Ava function");
    TypeTable *table = &c->types;
    TypeScope scope = {.count = fn->type_parameter_count};
    for (size_t i = 0; i < scope.count; i++) {
        TypeParameter *parameter = &fn->type_parameters[i];
        if (!resolve_bounds(c, fn, parameter)) return false;
        Token name = parameter->name;
        if (fn->impl_id && spelling_equals(source, &name, "Self"))
            return declaration_error(source, name, "a type parameter cannot shadow Self");
        if (lookup_type(source, name) != TYPE_UNKNOWN)
            return declaration_error(source, name, "a type parameter cannot name a primitive type");
        for (size_t j = 0; j < i; j++) {
            Token previous = fn->type_parameters[j].name;
            if (same_name(source, name, previous))
                return duplicate_name(source, "type parameter", name, previous);
        }
        if (i && parameter->default_type == NO_TYPE_SYNTAX &&
            fn->type_parameters[i - 1].default_type != NO_TYPE_SYNTAX)
            return declaration_error(source, name, "required type parameter after a default");
        if (!reserve_type(table, KIND_PARAMETER)) return false;
        if (i == 0) scope.first = FIRST_DYNAMIC + (TypeId)table->count;
        table->entries[table->count++] = (TypeEntry){.kind = KIND_PARAMETER, .parameter = parameter};
    }
    return begin_abstract_check(fn, scope);
}

// These are budgets for this compiler, independent of interpreter execution.
enum {
    MAX_INSTANCES = 4096,
    MAX_INSTANCE_DEPTH = 128,
    MAX_ARGUMENT_NODES = 4096,
    MAX_ARGUMENT_DEPTH = 128
};

// Count the expanded type, even when siblings share an interned type ID.
// Record one definite path to a parameter. A missing path proves nothing.
static bool inspect_argument(const TypeTable *types, TypeId id, TypeScope caller,
                             size_t depth, size_t *remaining, TypeDependency *dependency) {
    if (depth > MAX_ARGUMENT_DEPTH || !*remaining) return false;
    (*remaining)--;
    const TypeEntry *entry = type_entry(types, id);
    if (!entry) return true;
    if (entry->kind == KIND_STRUCTURE) {
        for (size_t i = 0; i < entry->argument_count; i++)
            if (!inspect_argument(types, entry->arguments[i], caller,
                                  depth + 1, remaining, dependency)) return false;
        return true;
    }
    if (entry->kind == KIND_PARAMETER) {
        if (dependency && !dependency->slot && id >= caller.first &&
            id - caller.first < caller.count) {
            dependency->slot = id - caller.first + 1;
            dependency->wrapped = depth != 0;
        }
        return true;
    }
    const Signature *sig = signature_for(types, id);
    const AggregateType *tuple = tuple_for(types, id);
    size_t count = sig ? sig->count : tuple->count;
    const TypeId *inputs = sig ? sig->parameters : tuple->elements;
    for (size_t i = 0; i < count; i++) {
        if (!inspect_argument(types, inputs[i], caller, depth + 1, remaining, dependency))
            return false;
    }
    return !sig || inspect_argument(types, sig->result, caller, depth + 1, remaining, dependency);
}

static bool queue_defaults(Compilation *c, TypeId id) {
    TypeTable *table = &c->types;
    TypeEntry *entry = &table->entries[id - FIRST_DYNAMIC];
    const Structure *decl = &c->program.structures[entry->index];
    TypeDependency dependency = {0};
    size_t remaining = MAX_ARGUMENT_NODES;
    TypeScope any = {.first = FIRST_DYNAMIC, .count = table->count};
    if (!inspect_argument(table, id, any, 0, &remaining, &dependency))
        return declaration_error(&c->sources.items[decl->name.source_id], decl->name,
                                 "compiler type argument complexity limit reached");
    if (dependency.slot) return true; // An abstract substitution has no value to compute.
    size_t i = 0;
    while (i < decl->field_count && !decl->fields[i].has_default) i++;
    if (i == decl->field_count) return true;
    if (table->default_count >= MAX_INSTANCES)
        return declaration_error(&c->sources.items[decl->name.source_id], decl->name,
                                 "compiler field default instance limit reached");
    if (table->default_count == table->default_capacity) {
        TypeId *ids = grow_type_array(table->default_owners, &table->default_capacity, sizeof *ids);
        if (!ids) return false;
        table->default_owners = ids;
    }
    entry->default_row = table->structure_count + table->default_count;
    table->default_owners[table->default_count++] = id;
    return true;
}

// Follow an argument back through the requests that created the current
// body. A return to the same declaration and slot under a constructor
// establishes growth. Merely permuting slots or supplying a fixed type does not.
static bool expanding_request(const Program *p, size_t declaration,
                              const TypeDependency *edge, size_t count) {
    for (size_t start = 1; start <= count; start++) {
        size_t slot = start;
        bool wrapped = false;
        const TypeDependency *path = edge;
        for (size_t id = p->checking_instance; id && path; ) {
            TypeDependency step = path[slot - 1];
            if (!step.slot) break;
            wrapped |= step.wrapped;
            slot = step.slot;
            const Instance *parent = &p->instances[id - 1];
            if (parent->declaration == declaration && slot == start && wrapped) return true;
            path = parent->dependencies;
            id = parent->parent;
        }
    }
    return false;
}

static void trace_requests(const Compilation *c) {
    const Program *p = &c->program;
    for (size_t id = p->checking_instance; id; ) {
        const Instance *item = &p->instances[id - 1];
        name_location(&c->sources, item->site, "note: specialisation requested here\n");
        id = item->parent;
    }
}

// Resolve just a signature in the caller's type vocabulary. Nothing in
// this path can enqueue a function or begin checking another body.
static bool abstract_signature(Compilation *c, const Function *fn, TypeId *arguments,
                               TypeId *result) {
    Function view = *fn;
    view.type_scope.arguments = arguments;
    view.parameters = checked_records(fn->parameters, fn->parameter_count, sizeof(Parameter));
    if (fn->parameter_count && !view.parameters) return false;
    bool ok = check_signature(c, &view, NULL) && record_signature(c, &view);
    if (ok) *result = view.signature_id;
    free(view.parameters);
    return ok;
}

// Queue entries can move. A caller checking its next argument can keep
// the function pointer while a nested request grows the queue.
static Function *reserve_instance(Program *p, const Source *source, size_t declaration,
                                  Token site, size_t *index) {
    if (p->instance_count >= MAX_INSTANCES) {
        declaration_error(source, site,
                          "compiler specialisation count limit reached");
        return NULL;
    }
    if (p->instance_count == p->instance_capacity) {
        Instance *items = grow_type_array(p->instances, &p->instance_capacity, sizeof *items);
        if (!items) return NULL;
        p->instances = items;
    }
    Function *body = calloc(1, sizeof *body);
    if (!body) {
        perror("calloc");
        return NULL;
    }
    *index = p->count + p->instance_count;
    p->instances[p->instance_count++] = (Instance){
        .declaration = declaration, .site = site, .body = body, .parent = p->checking_instance
    };
    return body;
}

// The names belong to core. The concrete Self type belongs to this request.
static bool init_equal_function(Compilation *c, TypeId self, Function *fn) {
    const Trait *trait = c->types.equal_trait;
    const Function *decl = &trait->requirements[0];
    fn->module_id = decl->module_id;
    fn->name = decl->name;
    fn->implementation = IMPL_INTRINSIC;
    fn->intrinsic_kind = INTRINSIC_EQUAL;
    fn->intrinsic_name = trait->role;
    fn->result_kind = TYPE_BOOL;
    fn->return_type = decl->return_type;
    fn->parameters = checked_records(decl->parameters, 2, sizeof(Parameter));
    if (!fn->parameters) return false;
    fn->ordinary_parameter_count = fn->parameter_count = 2;
    fn->parameters[0].type_kind = fn->parameters[1].type_kind = self;
    return record_signature(c, fn);
}

// Only a named comparison needs an addressable function. Reuse one
// per Self type. SIZE_MAX cannot collide with a source template index.
static bool equality_function(Compilation *c, TypeId self, Token site, size_t *index) {
    Program *p = &c->program;
    for (size_t i = 0; i < p->instance_count; i++) {
        const Function *fn = p->instances[i].body;
        if (fn->intrinsic_kind == INTRINSIC_EQUAL && fn->parameters[0].type_kind == self) {
            *index = p->count + i;
            return true;
        }
    }
    Function *fn = reserve_instance(p, &c->sources.items[site.source_id], SIZE_MAX, site, index);
    if (!fn) return false;
    return init_equal_function(c, self, fn);
}

// Reserve an index and give the queue ownership of the new checked view.
// Nested lambdas borrow their enclosing substitution and have their own index.
static Function *queue_instance(Compilation *c, size_t declaration, Token site,
                                TypeScope scope, size_t *index) {
    Program *p = &c->program;
    Function *syntax = p->functions[declaration].syntax;
    Function *body = reserve_instance(p, &c->sources.items[site.source_id], declaration, site, index);
    if (!body) goto failed;
    if (!make_checked_view(body, syntax, scope)) return NULL;
    body->template_index = declaration;
    body->is_public = false;
    body->type_parameter_count = 0;
    return body;

failed:
    if (!syntax->is_anonymous) free(scope.arguments);
    return NULL;
}

// Resolve the written types in the caller's module. Only their positions in
// the declaration determine the key, even if the caller wrote named types.
static bool explicit_types(Compilation *c, const Function *caller, const Expression *name,
                           const Function *fn, TypeId *arguments, Token *origins) {
    const Sources *sources = &c->sources;
    const Source *source = &sources->items[name->token.source_id];
    if (name->type_argument_count > fn->type_parameter_count)
        return declaration_error(source, name->token, "too many type arguments");
    bool named = false;
    for (size_t i = 0; i < name->type_argument_count; i++) {
        TypeArgument arg = name->type_arguments[i];
        size_t slot = i;
        if (arg.label.length) {
            named = true;
            slot = 0;
            while (slot < fn->type_parameter_count &&
                   !same_spelling(sources, fn->type_parameters[slot].name, arg.label)) slot++;
            if (slot == fn->type_parameter_count)
                return call_error(sources, arg.label, "unknown type parameter", arg.label);
            if (arguments[slot])
                return call_error(sources, arg.label, "duplicate type argument for", arg.label);
        } else if (named) {
            Token at = type_node(&c->program.types, arg.type)->first;
            return declaration_error(source, at, "positional type argument after named argument");
        }
        if (origins) origins[slot] = type_node(&c->program.types, arg.type)->first;
        if (!resolve_type(c, caller->module_id, caller->type_scope, arg.type, &arguments[slot]))
            return false;
    }
    return true;
}

// Bare Entry.new can infer the owner from the call. The declaration's
// abstract ID is the sentinel here. An explicit path supplies a real type.
static bool resolve_member_owner(Compilation *c, const Function *scope, const ModuleName *base,
                                 const Expression *path, TypeId *id) {
    *id = owner_type(c, base);
    if (scope->impl_id && spelling_equals(&c->sources.items[path->token.source_id],
                                          &path->token, "Self")) {
        if (path->type_argument_count)
            return reject_type_arguments(&c->sources.items[path->token.source_id], path);
        *id = scope->receiver_type;
        return true;
    }
    if (!path->type_argument_count) return true;
    const Structure *decl = structure_for(c, *id);
    if (!decl || !decl->type_parameter_count)
        return reject_type_arguments(&c->sources.items[path->token.source_id], path);
    Function head = structure_header(decl);
    size_t count = head.type_parameter_count;
    TypeId *args = calloc(count, sizeof *args);
    if (!args) { perror("calloc"); return false; }
    bool ok = explicit_types(c, scope, path, &head, args, NULL);
    head.type_scope.arguments = args;
    for (size_t i = 0; ok && i < count; i++) {
        const TypeParameter *p = &head.type_parameters[i];
        if (!args[i]) {
            if (p->default_type == NO_TYPE_SYNTAX)
                ok = call_error(&c->sources, path->token, "missing type argument for", p->name);
            else ok = resolve_type(c, head.module_id, head.type_scope, p->default_type, &args[i]);
        }
        if (ok) ok = check_bounds(c, p, args[i], path->token);
    }
    if (ok) ok = intern_structure(&c->types, base->target, args, count, id);
    free(args);
    return ok && prepare_shape(c, *id, 0);
}

// Walk the prefix first. The next offset is relative to the selected
// field's own type. Reuse the normal visibility and field lookup rules.
static bool offset_path(Compilation *c, const Function *caller, TypeSyntaxIndex path,
                        TypeId *type, uint64_t *offset) {
    const TypeSyntax *part = type_node(&c->program.types, path);
    if (part->kind == TYPE_SYNTAX_QUALIFIED &&
        !offset_path(c, caller, part->child, type, offset)) return false;
    const Source *source = &c->sources.items[part->last.source_id];
    Expression field = {.token = part->last};
    if (!set_projection_type(source, c, caller->module_id, *type, &field)) return false;
    // The template can validate each field name and its visibility before
    // substitution determines padding and byte offsets.
    if (!is_template(caller)) {
        ObjectLayout layout;
        if (!layout_of(c, *type, &layout)) return false;
        *offset += layout.offsets[field.position];
    }
    *type = field.type;
    return true;
}

// A checked query has type usize even before we can supply its number.
// Concrete checked views start again from syntax with their own T.
static bool check_layout_query(Compilation *c, Function *caller, Expression *call,
                               const Function *fn) {
    const Expression *name = &caller->expressions.nodes[call->callee_index];
    const Source *source = &c->sources.items[call->token.source_id];
    if (name->type_argument_count != 1)
        return declaration_error(source, name->token, "expected one explicit layout type");
    if (call->argument_count != call->ordinary_argument_count ||
        call->argument_count != (size_t)fn->takes_path)
        return declaration_error(source, call->token, fn->takes_path
            ? "expected one field path beginning with '.'" : "expected no arguments to this layout query");
    TypeId type = TYPE_UNKNOWN;
    if (!explicit_types(c, caller, name, fn, &type, NULL)) return false;
    call->layout_type = type;
    call->type = TYPE_USIZE;
    if (fn->takes_path) {
        call->magnitude = 0;
        const Argument *arg = &call->arguments[0];
        const Expression *path = &caller->expressions.nodes[arg->value_index];
        if (arg->named || path->kind != EXPR_LEAF || path->token.kind != TOKEN_DOT)
            return declaration_error(source, path->token, "expected a field path beginning with '.'");
        // A type parameter alone promises no fields, even in an unused body.
        if (!offset_path(c, caller, path->target_type, &type, &call->magnitude)) return false;
        if (is_template(caller)) return true;
    } else {
        if (is_template(caller)) return true;
        ObjectLayout layout;
        if (!layout_of(c, type, &layout)) return false;
        call->magnitude = fn->intrinsic_kind == INTRINSIC_SIZE ? layout.size : layout.alignment;
    }
    call->has_magnitude = true;
    return true;
}

// A caller can prove a bound with a promise of its own or with a
// concrete implementation. Neither proof depends on short method lookup.
static bool check_bounds(const Compilation *c, const TypeParameter *p, TypeId type, Token at) {
    for (size_t i = 0; i < p->bound_count; i++) {
        Bound bound = p->bounds[i];
        if (satisfies(c, type, bound.trait)) continue;
        name_location(&c->sources, at, "error: type '");
        write_checked_type(stderr, c, type);
        Token name = bound.trait->name;
        fprintf(stderr, "' does not satisfy '%.*s'\n", (int)name.length,
                c->sources.items[name.source_id].bytes + name.start);
        Token site = type_node(&c->program.types, bound.path)->last;
        explain_bound(c, at, type, bound.trait);
        name_location(&c->sources, site, "note: bound required here\n");
        return false;
    }
    return true;
}

// Both written and inferred arguments arrive in declaration order.
// This function consumes the array on every path.
static bool specialise(Compilation *c, const Function *caller, Expression *name,
                       size_t declaration, size_t *index, TypeId *arguments) {
    Program *p = &c->program;
    const Function *fn = &p->functions[declaration];
    size_t count = fn->type_parameter_count;
    Token at = name->token;
    const Source *source = &c->sources.items[at.source_id];
    for (size_t i = 0; i < count; i++) {
        if (!check_bounds(c, &fn->type_parameters[i], arguments[i], at)) {
            free(arguments);
            return false;
        }
    }
    // An existing key always wins, even if its body is still being checked.
    if (!is_template(caller)) {
        for (size_t i = 0; i < p->instance_count; i++) {
            const Instance *item = &p->instances[i];
            if (item->declaration != declaration) continue;
            TypeScope prior = item->body->type_scope;
            if (prior.count == count &&
                memcmp(prior.arguments, arguments, count * sizeof *arguments) == 0) {
                free(arguments);
                name->type = item->body->signature_id;
                *index = p->count + i;
                return true;
            }
        }
    } else {
        name->dependencies = calloc(count, sizeof *name->dependencies);
        if (!name->dependencies) {
            perror("calloc");
            free(arguments);
            return false;
        }
    }
    size_t remaining = MAX_ARGUMENT_NODES;
    for (size_t i = 0; i < count; i++) {
        TypeDependency *dep = name->dependencies ? &name->dependencies[i] : NULL;
        if (!inspect_argument(&c->types, arguments[i], caller->type_scope, 0, &remaining, dep)) {
            free(arguments);
            return declaration_error(source, at, "compiler type argument complexity limit reached");
        }
    }
    if (is_template(caller)) {
        bool ok = abstract_signature(c, fn, arguments, &name->type);
        free(arguments);
        return ok;
    }

    const TypeDependency *edge = NULL;
    if (caller->type_scope.arguments && !caller->is_requirement) {
        const Function *pattern = caller->field_template ? caller->field_template
                                                         : &p->functions[caller->template_index];
        size_t position = (size_t)(name - caller->expressions.nodes);
        edge = pattern->expressions.nodes[position].dependencies;
    }
    if (expanding_request(p, declaration, edge, count)) {
        free(arguments);
        return declaration_error(source, at, "recursive specialisation expands a type argument");
    }
    size_t depth = 1;
    for (size_t id = p->checking_instance; id; id = p->instances[id - 1].parent) depth++;
    if (depth > MAX_INSTANCE_DEPTH) {
        free(arguments);
        return declaration_error(source, at, "compiler specialisation depth limit reached");
    }

    // The caller needs the signature immediately. The body can wait.
    TypeScope substitution = fn->type_scope;
    substitution.arguments = arguments;
    Function *body = queue_instance(c, declaration, at, substitution, index);
    if (!body) return false;
    p->instances[*index - p->count].dependencies = edge;
    if (check_signature(c, body, NULL) && record_signature(c, body)) {
        name->type = body->signature_id;
        return true;
    }
    name_location(&c->sources, at, "note: specialisation requested here\n");
    return false;
}

static bool request_instance(Compilation *c, const Function *caller,
                             Expression *name, size_t declaration, size_t *index) {
    Program *p = &c->program;
    const Function *fn = &p->functions[declaration];
    size_t count = fn->type_parameter_count;
    Token at = name->token;
    const Source *source = &c->sources.items[at.source_id];
    if (name->type_argument_count != count) {
        fprintf(stderr, "%s:%zu:%zu: error: expected %zu type argument%s, found %zu\n",
                source->path, at.line, at.column, count, count == 1 ? "" : "s",
                name->type_argument_count);
        name_location(&c->sources, fn->name, "note: generic function declared here\n");
        return false;
    }
    TypeId *arguments = calloc(count, sizeof *arguments);
    if (!arguments) {
        perror("calloc");
        return false;
    }
    if (!explicit_types(c, caller, name, fn, arguments, NULL)) {
        free(arguments);
        return false;
    }
    return specialise(c, caller, name, declaration, index, arguments);
}

// The formal type belongs to the declaration. A type supplied by the caller
// is already complete, even if it names one of the caller's own parameters.
typedef struct {
    size_t value;
    TypeId formal;
    TypeSyntaxIndex syntax;
    bool checked;
    struct CallInference *reference; // One set of answers for this occurrence.
} InferenceInput;

typedef struct CallInference {
    Compilation *c;
    const Function *fn;
    TypeScope scope;
    Token *origins;
    bool changed;
    InferenceInput *inputs;
    size_t count;
    size_t capacity;
} CallInference;

static bool inference_slot(TypeScope scope, TypeId type) {
    return type >= scope.first && type - scope.first < scope.count;
}

static bool match_type(CallInference *m, TypeId formal, TypeId actual, Token at) {
    Compilation *c = m->c;
    if (actual == TYPE_UNKNOWN) return true;
    if (inference_slot(m->scope, formal)) {
        size_t i = formal - m->scope.first;
        TypeId previous = m->scope.arguments[i];
        if (!previous) {
            m->changed = true;
            m->scope.arguments[i] = actual;
            m->origins[i] = at;
            return true;
        }
        if (previous == actual) return true;
        check_expected_type(c, at, previous, actual, "the type argument");
        name_location(&c->sources, m->origins[i], "note: type first determined here\n");
        return false;
    }

    const TypeEntry *formal_entry = type_entry(&c->types, formal);
    const TypeEntry *actual_entry = type_entry(&c->types, actual);
    if (formal_entry && actual_entry && formal_entry->kind == KIND_STRUCTURE &&
        actual_entry->kind == KIND_STRUCTURE && formal_entry->index == actual_entry->index &&
        formal_entry->argument_count == actual_entry->argument_count) {
        for (size_t i = 0; i < formal_entry->argument_count; i++)
            if (!match_type(m, formal_entry->arguments[i], actual_entry->arguments[i], at)) return false;
        return true;
    }
    const AggregateType *tuple = tuple_for(&c->types, formal);
    const AggregateType *value = tuple_for(&c->types, actual);
    if (tuple && value && tuple->count == value->count) {
        for (size_t i = 0; i < tuple->count; i++)
            if (!match_type(m, tuple->elements[i], value->elements[i], at)) return false;
        return true;
    }
    const Signature *a = signature_for(&c->types, formal);
    const Signature *b = signature_for(&c->types, actual);
    if (a && b && a->abi == b->abi && a->is_unsafe == b->is_unsafe &&
        a->count == b->count && a->ordinary_count == b->ordinary_count) {
        for (size_t i = 0; i < a->count; i++) {
            if (i >= a->ordinary_count) {
                size_t role = i - a->ordinary_count;
                if (!same_spelling(&c->sources, a->roles[role], b->roles[role]))
                    return call_error(&c->sources, at, "expected contextual parameter", a->roles[role]);
            }
            if (!match_type(m, a->parameters[i], b->parameters[i], at)) return false;
        }
        return match_type(m, a->result, b->result, at);
    }
    return check_expected_type(c, at, formal, actual, "the declared type");
}

// Only resolve a composite type once all its parts are known. A hole in a
// callback's result stays in this call, outside the table of complete types.
static bool type_ready(const CallInference *m, TypeId type) {
    if (inference_slot(m->scope, type))
        return m->scope.arguments && m->scope.arguments[type - m->scope.first] != 0;
    const TypeEntry *entry = type_entry(&m->c->types, type);
    if (entry && entry->kind == KIND_STRUCTURE) {
        for (size_t i = 0; i < entry->argument_count; i++)
            if (!type_ready(m, entry->arguments[i])) return false;
    }
    const AggregateType *tuple = tuple_for(&m->c->types, type);
    if (tuple) {
        for (size_t i = 0; i < tuple->count; i++)
            if (!type_ready(m, tuple->elements[i])) return false;
    }
    const Signature *sig = signature_for(&m->c->types, type);
    if (sig) {
        for (size_t i = 0; i < sig->count; i++)
            if (!type_ready(m, sig->parameters[i])) return false;
        return type_ready(m, sig->result);
    }
    return true;
}

// Leave exactly the specified range unavailable. The same walk finds
// references inside both tuples and callback types.
static bool mentions_parameters(Compilation *c, TypeId type, TypeId first, size_t count) {
    CallInference excluded = {.c = c, .scope = {.first = first, .count = count}};
    return !type_ready(&excluded, type);
}

// All slots have IDs, including those to the right of this default.
// Resolve in the defining module, even for an unused declaration.
static bool check_type_defaults(Compilation *c, Function *fn) {
    TypeScope scope = fn->type_scope;
    for (size_t i = 0; i < scope.count; i++) {
        TypeParameter *p = &fn->type_parameters[i];
        if (p->default_type == NO_TYPE_SYNTAX) continue;
        if (!resolve_type(c, fn->module_id, scope, p->default_type, &p->fallback)) return false;
        Token site = type_node(&c->program.types, p->default_type)->first;
        if (!field_bound(c, p, p->fallback, site)) return false;
        if (mentions_parameters(c, p->fallback, scope.first + (TypeId)i, scope.count - i)) {
            Token at = type_node(&c->program.types, p->default_type)->first;
            return declaration_error(&c->sources.items[at.source_id], at,
                                     "a type default can refer only to earlier parameters");
        }
    }
    return true;
}

// Prefer a default that unlocks a callback. If a literal can settle its
// input, give the body a chance to determine the output before defaulting it.
static bool waiting_result(CallInference *m, Function *caller, TypeId slot) {
    for (size_t i = 0; i < m->count; i++) {
        InferenceInput *in = &m->inputs[i];
        if (in->checked || caller->expressions.nodes[in->value].kind != EXPR_ANONYMOUS_FUNCTION)
            continue;
        const Signature *sig = signature_for(&m->c->types, in->formal);
        if (!sig || !mentions_parameters(m->c, sig->result, slot, 1)) continue;
        bool blocked = false, needed = false;
        for (size_t j = 0; j < sig->count; j++) {
            blocked |= !type_ready(m, sig->parameters[j]);
            needed |= mentions_parameters(m->c, sig->parameters[j], slot, 1);
        }
        if (blocked && !needed) return true;
    }
    return false;
}

// Choose just one fallback, then reconsider every waiting expression.
static bool apply_type_default(CallInference *m, Function *caller, bool pending_integer,
                               bool *changed) {
    size_t slot = SIZE_MAX;
    for (size_t i = 0; i < m->scope.count; i++) {
        const TypeParameter *p = &m->fn->type_parameters[i];
        if (m->scope.arguments[i] || !p->fallback || !type_ready(m, p->fallback)) continue;
        if (!waiting_result(m, caller, m->scope.first + (TypeId)i)) {
            slot = i;
            break;
        }
        // Two callbacks can each supply the other's input. With no other
        // way to proceed, start with the first available declaration default.
        if (!pending_integer && slot == SIZE_MAX) slot = i;
    }
    *changed = slot != SIZE_MAX;
    if (!*changed) return true;
    TypeSyntaxIndex syntax = m->fn->type_parameters[slot].default_type;
    m->origins[slot] = type_node(&m->c->program.types, syntax)->first;
    return resolve_type(m->c, m->fn->module_id, m->scope, syntax, &m->scope.arguments[slot]);
}

static bool input_hint(CallInference *m, TypeId type, TypeSyntaxIndex syntax, TypeId *hint) {
    *hint = TYPE_UNKNOWN;
    if (!type_ready(m, type)) return true;
    return resolve_type(m->c, m->fn->module_id, m->scope, syntax, hint);
}

// Parameter and result annotations are available before the body. They
// belong to the caller's scope, including inside another generic function.
static bool callback_annotations(CallInference *m, const Function *caller,
                                 const Function *child, Signature sig) {
    if (!check_literal_shape(m->c, child, &sig)) return false;
    for (size_t i = 0; i <= sig.count; i++) {
        TypeSyntaxIndex syntax = i == sig.count ? child->return_type : child->parameters[i].type;
        if (syntax == NO_TYPE_SYNTAX) continue;
        TypeId actual;
        if (!resolve_type(m->c, caller->module_id, caller->type_scope, syntax, &actual))
            return false;
        TypeId formal = i == sig.count ? sig.result : sig.parameters[i];
        if (!match_type(m, formal, actual, type_node(&m->c->program.types, syntax)->first))
            return false;
    }
    return true;
}

// A tuple literal can give us one field while another is still waiting.
// Keep its children in the work list and finish the parent after substitution.
static bool plan_input(CallInference *m, Function *caller, size_t value,
                       TypeId formal, TypeSyntaxIndex syntax) {
    Expression *node = &caller->expressions.nodes[value];
    const AggregateType *tuple = tuple_for(&m->c->types, formal);
    const Signature *sig = signature_for(&m->c->types, formal);
    bool split = tuple && node->kind == EXPR_TUPLE;
    if (split) {
        const TypeSyntax *t = ungroup_type(&m->c->program.types, syntax);
        if (tuple->count != node->tuple.count)
            return declaration_error(&m->c->sources.items[node->token.source_id],
                                     node->token, "incompatible tuple arity");
        const TypeId *elements = tuple->elements;
        for (size_t i = 0; i < node->tuple.count; i++)
            if (!plan_input(m, caller, node->tuple.elements[i], elements[i],
                            t->tuple.elements[i])) return false;
    } else if (sig && node->kind == EXPR_ANONYMOUS_FUNCTION) {
        const Function *child = &m->c->program.functions[node->function_index];
        if (!callback_annotations(m, caller, child, *sig)) return false;
    }
    if (m->count == m->capacity) {
        InferenceInput *items = grow_type_array(m->inputs, &m->capacity, sizeof *items);
        if (!items) return false;
        m->inputs = items;
    }
    m->inputs[m->count++] = (InferenceInput){value, formal, syntax, split, NULL};
    return true;
}

// All inputs are known at this point. The result can still come from the
// body. Copy the header before resolving any type that might grow the table.
static bool infer_callback(CallInference *m, Function *caller, ActiveBindings *active,
                           Expression *node, const InferenceInput *input, Signature sig) {
    const TypeSyntax *t = ungroup_type(&m->c->program.types, input->syntax);
    const TypeId *formals = sig.parameters;
    sig.parameters = sig.count ? calloc(sig.count, sizeof *sig.parameters) : NULL;
    if (sig.count && !sig.parameters) {
        perror("calloc");
        return false;
    }
    bool ok = true;
    for (size_t i = 0; ok && i < sig.count; i++)
        ok = input_hint(m, formals[i], t->inputs[i].type, &sig.parameters[i]);
    if (ok) ok = input_hint(m, sig.result, t->child, &sig.result);
    if (ok) ok = check_anonymous_function(caller, active, node, &sig);
    free(sig.parameters);
    return ok;
}

// A nested call such as identity(1) may settle on i32 if checked alone.
// Give arguments with already typed values a chance to set its result first.
static bool only_integer_arguments(Function *caller, const Expression *call) {
    for (size_t i = 0; i < call->argument_count; i++)
        if (!needs_integer_type(caller, call->arguments[i].value_index)) return false;
    return call->argument_count != 0;
}

typedef enum { READY_VALUE, NESTED_CALL, READY_BODY, INTEGER_FALLBACK, WAIT_INPUT } InputStage;

static InputStage input_stage(const CallInference *m, Function *caller, const InferenceInput *in) {
    Expression *node = &caller->expressions.nodes[in->value];
    if (node->kind == EXPR_ANONYMOUS_FUNCTION) {
        Function *child = &m->c->program.functions[node->function_index];
        const Signature *sig = signature_for(&m->c->types, in->formal);
        if (!sig) {
            if (!type_ready(m, in->formal)) {
                for (size_t i = 0; i < child->parameter_count; i++)
                    if (child->parameters[i].type == NO_TYPE_SYNTAX) return WAIT_INPUT;
            }
            return READY_BODY;
        }
        for (size_t i = 0; i < sig->count; i++)
            if (!type_ready(m, sig->parameters[i])) return WAIT_INPUT;

        // Another callback may still supply the width of a literal result.
        const Statement *result = block_result(&child->body);
        if (child->body.count == 1 && result && !type_ready(m, sig->result) &&
            needs_integer_type(child, result->value_index)) return INTEGER_FALLBACK;
        return READY_BODY;
    }
    if (node->kind == EXPR_STRUCT && !type_ready(m, in->formal)) {
        if (node->base_index == SIZE_MAX && !structure_for(m->c, in->formal))
            return WAIT_INPUT;
        return NESTED_CALL;
    }
    if (!type_ready(m, in->formal) && (needs_integer_type(caller, in->value) ||
        (node->kind == EXPR_CALL && only_integer_arguments(caller, node))))
        return INTEGER_FALLBACK;
    return node->kind == EXPR_CALL ? NESTED_CALL : READY_VALUE;
}

// The declaration owns the syntax. Every call or incomplete reference
// gets fresh slots, even if two arguments name the same declaration.
static bool start_inference(CallInference *m, Compilation *c, const Function *caller,
                            Expression *name) {
    const Function *fn = &c->program.functions[name->function_index];
    *m = (CallInference){.c = c, .fn = fn, .scope = fn->type_scope};
    m->scope.arguments = calloc(m->scope.count, sizeof *m->scope.arguments);
    m->origins = calloc(m->scope.count, sizeof *m->origins);
    if (!m->scope.arguments || !m->origins) {
        perror("calloc");
        return false;
    }
    if (!fn->owner_count)
        return explicit_types(c, caller, name, fn, m->scope.arguments, m->origins);
    const TypeEntry *owner = type_entry(&c->types, name->member_owner);
    if (!owner || owner->kind != KIND_STRUCTURE || owner->argument_count != fn->owner_count)
        return call_error(&c->sources, name->token, "missing receiver type for", name->token);
    if (name->member_owner != c->program.structures[owner->index].id) {
        for (size_t i = 0; i < fn->owner_count; i++) {
            m->scope.arguments[i] = owner->arguments[i];
            m->origins[i] = name->token;
        }
    }
    // Brackets on the method can only fill its own suffix.
    Function method = *fn;
    method.type_parameters += fn->owner_count;
    method.type_parameter_count -= fn->owner_count;
    return explicit_types(c, caller, name, &method, m->scope.arguments + fn->owner_count,
                          m->origins + fn->owner_count);
}

static void free_inference_inputs(CallInference *m) {
    for (size_t i = 0; i < m->count; i++) {
        CallInference *ref = m->inputs[i].reference;
        if (ref) {
            free_inference_inputs(ref);
            free(ref);
        }
    }
    free(m->inputs);
    free(m->origins);
    free(m->scope.arguments);
}

static bool complete_arguments(const CallInference *m, Token at) {
    for (size_t i = 0; i < m->scope.count; i++) {
        if (m->scope.arguments[i]) continue;
        Token name = m->fn->type_parameters[i].name;
        call_error(&m->c->sources, at, "cannot infer type argument for", name);
        name_location(&m->c->sources, name, "note: type parameter declared here\n");
        fputs("help: supply type arguments or annotate the expected type\n", stderr);
        return false;
    }
    return true;
}

static bool finish_inference(CallInference *m, const Function *caller, Expression *name) {
    TypeId *arguments = m->scope.arguments;
    m->scope.arguments = NULL; // specialise consumes the array, including on failure.
    return specialise(m->c, caller, name, name->function_index, &name->function_index, arguments);
}

// An ordinary binding has only its own annotation and the declared defaults.
// Calling the saved value later cannot change its signature.
static bool infer_reference(Compilation *c, const Function *caller,
                            Expression *name, TypeId expected) {
    CallInference m;
    bool ok = start_inference(&m, c, caller, name);
    if (ok) ok = match_type(&m, m.fn->signature_id, expected, name->token);
    bool changed = true;
    while (ok && changed) ok = apply_type_default(&m, NULL, false, &changed);
    if (ok) ok = complete_arguments(&m, name->token) && finish_inference(&m, caller, name);
    free_inference_inputs(&m);
    return ok;
}

// Classify a possible reference without treating a shadowing local or a
// field as a module function. Normal lookup still enforces visibility.
static bool prepare_references(CallInference *m, const Source *source, Function *caller,
                               ActiveBindings *active) {
    for (size_t i = 0; i < m->count; i++) {
        InferenceInput *in = &m->inputs[i];
        Expression *node = &caller->expressions.nodes[in->value];
        if (in->checked || !is_name_expression(node)) continue;
        const ModuleName *entry = name_prefix(caller, active, node);
        if (!entry || entry->kind != NAME_FUNCTION) continue;
        const Function *fn = &m->c->program.functions[entry->target];
        if (node->type_argument_count >= fn->type_parameter_count) continue;
        if (!resolve_name(source, caller, active, node, USE_VALUE)) return false;
        in->reference = malloc(sizeof *in->reference);
        if (!in->reference) {
            perror("malloc");
            return false;
        }
        if (!start_inference(in->reference, m->c, caller, node)) return false;
    }
    return true;
}

// Pair one component of the expected signature with its counterpart in
// the referenced declaration. Only a complete type crosses between scopes.
static bool connect_types(CallInference *a, TypeId left, TypeSyntaxIndex lsyntax,
                          CallInference *b, TypeId right, TypeSyntaxIndex rsyntax, Token at) {
    TypeId known;
    if (!input_hint(a, left, lsyntax, &known)) return false;
    if (known) {
        if (inference_slot(a->scope, left)) at = a->origins[left - a->scope.first];
        return match_type(b, right, known, at);
    }
    if (!input_hint(b, right, rsyntax, &known)) return false;
    if (known) return match_type(a, left, known, at);

    // Neither side is complete. A nested tuple or callback can still
    // contribute evidence at one position. Copy headers across interning.
    const TypeTable *types = &a->c->types;
    const TypeNodes *nodes = &a->c->program.types;
    const TypeSyntax *l = ungroup_type(nodes, lsyntax);
    const TypeSyntax *r = ungroup_type(nodes, rsyntax);
    const AggregateType *x = tuple_for(types, left);
    const AggregateType *y = tuple_for(types, right);
    if (x && y && x->count == y->count) {
        const TypeId *xs = x->elements, *ys = y->elements;
        size_t count = x->count;
        for (size_t i = 0; i < count; i++)
            if (!connect_types(a, xs[i], l->tuple.elements[i],
                               b, ys[i], r->tuple.elements[i], at)) return false;
    }
    const Signature *f = signature_for(types, left);
    const Signature *g = signature_for(types, right);
    if (f && g && f->count == g->count) {
        Signature p = *f, q = *g;
        for (size_t i = 0; i < p.count; i++)
            if (!connect_types(a, p.parameters[i], l->inputs[i].type,
                               b, q.parameters[i], r->inputs[i].type, at)) return false;
        return connect_types(a, p.result, l->child, b, q.result, r->child, at);
    }
    return true;
}

static bool connect_reference(CallInference *m, InferenceInput *in, Function *caller) {
    CallInference *ref = in->reference;
    const Function *fn = ref->fn;
    Expression *node = &caller->expressions.nodes[in->value];
    const Signature *sig = signature_for(&m->c->types, in->formal);
    if (sig) {
        Signature expected = *sig;
        if (!check_literal_shape(m->c, fn, &expected)) return false;
        const TypeSyntax *t = ungroup_type(&m->c->program.types, in->syntax);
        for (size_t i = 0; i <= expected.count; i++) {
            bool result = i == expected.count;
            TypeId left = result ? expected.result : expected.parameters[i];
            TypeId right = result ? fn->result_kind : fn->parameters[i].type_kind;
            TypeSyntaxIndex l = result ? t->child : t->inputs[i].type;
            TypeSyntaxIndex r = result ? fn->return_type : fn->parameters[i].type;
            if (!connect_types(m, left, l, ref, right, r, node->token)) {
                name_location(&m->c->sources, node->token, "note: while matching this function value\n");
                if (result && inference_slot(ref->scope, right)) {
                    for (size_t j = 0; j < fn->parameter_count; j++) {
                        if (fn->parameters[j].type_kind != right) continue;
                        Token at = type_node(&m->c->program.types, fn->parameters[j].type)->first;
                        name_location(&m->c->sources, at, "note: input uses the same type parameter\n");
                        break;
                    }
                }
                name_location(&m->c->sources, type_node(&m->c->program.types, r)->first,
                              result ? "note: declared result type here\n"
                                     : "note: declared input type here\n");
                return false;
            }
        }
    } else {
        TypeId expected;
        if (!input_hint(m, in->formal, in->syntax, &expected) ||
            !match_type(ref, fn->signature_id, expected, node->token)) return false;
    }
    for (size_t i = 0; i < ref->scope.count; i++)
        if (!ref->scope.arguments[i]) return true;
    if (!finish_inference(ref, caller, node)) return false;
    in->checked = true;
    return match_type(m, in->formal, node->type, node->token);
}

// Evidence can travel backwards from a known result or through a second
// callback. Each successful change fills a previously empty slot.
static bool propagate_references(CallInference *m, Function *caller) {
    do {
        m->changed = false;
        for (size_t i = 0; i < m->count; i++) {
            InferenceInput *in = &m->inputs[i];
            if (in->checked || !in->reference) continue;
            in->reference->changed = false;
            if (!connect_reference(m, in, caller)) return false;
            m->changed |= in->reference->changed;
        }
    } while (m->changed);
    return true;
}

// Revisit blocked inputs after each new fact. A checked expression is
// never visited again. The order in the source argument array stays intact.
static bool solve_inputs(CallInference *m, const Source *source, Function *caller,
                         ActiveBindings *active, Expression *call) {
    bool linked = false;
    for (;;) {
        InferenceInput *next = NULL;
        InputStage best = WAIT_INPUT;
        for (size_t i = 0; i < m->count; i++) {
            InferenceInput *in = &m->inputs[i];
            if (in->checked || in->reference) continue;
            InputStage stage = input_stage(m, caller, in);
            if (stage < best) {
                next = in;
                best = stage;
                if (best == READY_VALUE) break;
            }
        }
        // Gather typed operands first, then connect callback signatures
        // before checking bodies or choosing any fallback.
        if (best != READY_VALUE && !linked) {
            if (!propagate_references(m, caller)) return false;
            linked = true;
            continue;
        }
        linked = false;
        if (best == INTEGER_FALLBACK || best == WAIT_INPUT) {
            bool changed;
            if (!apply_type_default(m, caller, best == INTEGER_FALLBACK, &changed)) return false;
            if (changed) continue;
            for (size_t i = 0; i < m->count && !changed; i++) {
                InferenceInput *in = &m->inputs[i];
                if (in->reference && !in->checked &&
                    !apply_type_default(in->reference, caller, false, &changed)) return false;
            }
            if (changed) continue;
        }
        if (!next) break;

        Expression *node = &caller->expressions.nodes[next->value];
        const Signature *sig = signature_for(&m->c->types, next->formal);
        if (sig && node->kind == EXPR_ANONYMOUS_FUNCTION) {
            if (!infer_callback(m, caller, active, node, next, *sig)) return false;
        } else {
            TypeId hint;
            if (!input_hint(m, next->formal, next->syntax, &hint)) return false;
            if (needs_integer_type(caller, next->value))
                supply_integer_type(caller, next->value, is_integer(hint) ? hint : TYPE_I32);
            if (!hint && node->kind == EXPR_STRUCT && structure_for(m->c, next->formal)) {
                if (!check_structure_literal(source, caller, active, node, next->formal, &m->scope))
                    return false;
            } else if (!visit_expression(source, caller, active, next->value, hint)) return false;
        }
        if (expression_flow(caller, next->value) != FLOW_EXITS &&
            !match_type(m, next->formal, node->type, node->token)) return false;
        next->checked = true;
    }

    if (!complete_arguments(m, call->token)) return false;
    for (size_t i = 0; i < m->count; i++) {
        InferenceInput *in = &m->inputs[i];
        Expression *node = &caller->expressions.nodes[in->value];
        if (in->reference && !in->checked) return complete_arguments(in->reference, node->token);
        if (node->kind == EXPR_TUPLE && tuple_for(&m->c->types, in->formal) &&
            expression_flow(caller, in->value) != FLOW_EXITS &&
            !input_hint(m, in->formal, in->syntax, &node->type)) return false;
    }
    return true;
}

static bool infer_call(const Source *source, Function *caller, ActiveBindings *active,
                       Expression *call, TypeId expected) {
    Compilation *c = active->compilation;
    const Function *fn = &c->program.functions[call->function_index];
    Expression *name = &caller->expressions.nodes[call->callee_index];
    CallInference m;
    bool ok = start_inference(&m, c, caller, name);
    if (ok && call->has_receiver)
        ok = match_type(&m, fn->parameters[0].type_kind,
                        caller->expressions.nodes[call->base_index].type, call->token);
    if (ok && expected != TYPE_UNKNOWN &&
        expression_flow(caller, (size_t)(call - caller->expressions.nodes)) != FLOW_EXITS)
        ok = match_type(&m, fn->result_kind, expected, call->token);
    if (ok) {
        const Signature *sig = signature_for(&c->types, fn->signature_id);
        ok = match_context_arguments(source, caller, active, call, *sig);
    }
    for (size_t i = 0; ok && i < call->forwarded_count; i++) {
        ForwardedArgument arg = call->forwarded[i];
        const Binding *binding = &caller->bindings.items[arg.binding_index];
        TypeId formal = fn->parameters[arg.parameter_index].type_kind;
        ok = match_type(&m, formal, binding->type, binding->name);
    }
    for (size_t i = 0; ok && i < call->argument_count; i++) {
        Argument arg = call->arguments[i];
        const Parameter *p = &fn->parameters[arg.parameter_index];
        // A type-qualified call writes the receiver as argument zero.
        // Its implicit annotation comes from the impl target.
        TypeSyntaxIndex syntax = p->type;
        if (!arg.parameter_index && fn->is_method && syntax == NO_TYPE_SYNTAX)
            syntax = c->program.impls[fn->impl_id - 1].target;
        ok = plan_input(&m, caller, arg.value_index, p->type_kind, syntax);
    }
    if (ok) ok = prepare_references(&m, source, caller, active) &&
                 solve_inputs(&m, source, caller, active, call);
    if (ok) ok = finish_inference(&m, caller, name);
    free_inference_inputs(&m);
    if (!ok) return false;
    call->function_index = name->function_index;
    return true;
}

// Only written fields participate in inference. An omitted field will
// request a value from the selected application's default row during lowering.
static bool infer_fields(const Source *source, Function *scope, ActiveBindings *active,
                         Expression *node, const Expression *path, size_t owner, TypeId expected,
                         const TypeScope *outer) {
    Compilation *c = active->compilation;
    const Structure *decl = &c->program.structures[owner];
    Function head = structure_header(decl);
    CallInference m = {.c = c, .fn = &head, .scope = head.type_scope};
    m.scope.arguments = calloc(m.scope.count, sizeof *m.scope.arguments);
    m.origins = calloc(m.scope.count, sizeof *m.origins);
    bool ok = m.scope.arguments && m.origins;
    if (!ok) perror("calloc");
    if (ok && path) ok = explicit_types(c, scope, path, &head, m.scope.arguments, m.origins);
    if (ok && outer) {
        // A surrounding generic call may know the owner before it knows
        // every argument. Transfer only the constraints it already has.
        const TypeEntry *hint = type_entry(&c->types, expected);
        if (hint && hint->index == owner) {
            for (size_t i = 0; ok && i < m.scope.count; i++) {
                TypeId arg = hint->arguments[i];
                if (inference_slot(*outer, arg)) arg = outer->arguments[arg - outer->first];
                else if (mentions_parameters(c, arg, outer->first, outer->count)) continue;
                ok = match_type(&m, m.scope.first + (TypeId)i, arg, node->token);
            }
        }
    } else if (ok && expected &&
               expression_flow(scope, (size_t)(node - scope->expressions.nodes)) != FLOW_EXITS) {
        ok = match_type(&m, decl->id, expected, node->token);
    }
    for (size_t i = 0; ok && i < node->argument_count; i++) {
        Argument arg = node->arguments[i];
        const Field *field = &decl->fields[arg.parameter_index];
        ok = plan_input(&m, scope, arg.value_index, field->type_kind, field->type);
    }
    if (ok) ok = prepare_references(&m, source, scope, active) &&
                 solve_inputs(&m, source, scope, active, node);
    for (size_t i = 0; ok && i < m.scope.count; i++)
        ok = check_bounds(c, &decl->type_parameters[i], m.scope.arguments[i], node->token);
    if (ok) ok = intern_structure(&c->types, owner, m.scope.arguments, m.scope.count, &node->type) &&
                 prepare_shape(c, node->type, 0);
    free_inference_inputs(&m);
    return ok;
}

// Allocate Self once per trait, after parsing has finished growing the array.
static bool collect_requirements(Compilation *c) {
    for (size_t i = 0; i < c->program.trait_count; i++) {
        Trait *trait = &c->program.traits[i];
        trait->self = (TypeParameter){.name = trait->name, .is_self = true,
                                     .default_type = NO_TYPE_SYNTAX};
        if (!reserve_type(&c->types, KIND_PARAMETER)) return false;
        TypeScope scope = {.first = FIRST_DYNAMIC + (TypeId)c->types.count, .count = 1};
        c->types.entries[c->types.count++] =
            (TypeEntry){.kind = KIND_PARAMETER, .parameter = &trait->self};
        // A default may never receive a concrete Self. Keep its anonymous
        // bodies out of executable IR until an implementation needs them.
        for (size_t j = 0; j < trait->lambda_count; j++) {
            Function *fn = &c->program.functions[trait->first_lambda + j];
            if (!begin_abstract_check(fn, scope)) return false;
        }
        for (size_t j = 0; j < trait->count; j++) {
            Function *fn = &trait->requirements[j];
            for (size_t k = 0; k < j; k++) {
                Token previous = trait->requirements[k].name;
                const Source *source = &c->sources.items[fn->name.source_id];
                if (same_name(source, fn->name, previous))
                    return duplicate_name(source, "trait requirement", fn->name, previous);
            }
            fn->type_scope = scope;
            if (!check_signature(c, fn, NULL)) return false;
            if (fn->is_method && fn->parameters[0].type_kind != scope.first)
                return call_error(&c->sources, fn->name, "expected a Self receiver in", fn->name);
            if (!record_signature(c, fn)) return false;
        }
    }
    return true;
}

// A qualified name chooses the trait. Its Self must still come from a
// written type, an expected type or an actual argument, never a head count.
static bool select_trait_function(const Source *source, Function *caller, ActiveBindings *active,
                                  Expression *node, Expression *call, TypeId expected) {
    Compilation *c = active->compilation;
    const Expression *base = &caller->expressions.nodes[node->base_index];
    if (node->type_argument_count) return reject_type_arguments(source, node);
    TypeId self = TYPE_UNKNOWN;
    const TypeParameter *p = parameter_prefix(caller, active, node, &self);
    const Trait *trait;
    if (p) {
        if (base->type_argument_count) return reject_type_arguments(source, base);
        trait = selected_bound(&c->program, caller, node);
        if (!trait) trait = bound_member(c, p, node->token, false);
        if (!trait) return false;
    } else {
        const ModuleName *entry;
        if (!resolve_module_name(caller, active, base, USE_PREFIX, &entry)) return false;
        trait = &c->program.traits[entry->target];
    }
    Function *decl = trait_requirement(&c->sources, trait, node->token);
    if (!decl) return call_error(&c->sources, node->token, "unknown trait function", node->token);
    Token origin = {0};
    CallInference m = {.c = c, .fn = decl, .scope = decl->type_scope, .origins = &origin};
    m.scope.arguments = &self;
    if (base->type_argument_count) {
        TypeArgument arg = base->type_arguments[0];
        if (base->type_argument_count != 1 || !spelling_equals(source, &arg.label, "Self"))
            return declaration_error(source, base->token, "expected [Self = Type] on the trait");
        if (!resolve_type(c, caller->module_id, caller->type_scope, arg.type, &self)) return false;
        origin = base->token;
    }
    const Argument *checked = NULL;
    if (!self && expected) {
        TypeId formal = call ? decl->result_kind : decl->signature_id;
        if (!match_type(&m, formal, expected, node->token)) return false;
    }
    if (call && !self) {
        if (!match_ordinary_arguments(caller, c, call, decl)) return false;
        for (size_t i = 0; i < call->ordinary_argument_count; i++) {
            const Argument *arg = &call->arguments[i];
            if (decl->parameters[arg->parameter_index].type_kind != m.scope.first) continue;
            if (!visit_expected_expression(source, caller, active, arg->value_index,
                                           TYPE_UNKNOWN, "the Self argument")) return false;
            self = caller->expressions.nodes[arg->value_index].type;
            checked = arg;
            break;
        }
    }
    if (!self) {
        call_error(&c->sources, node->token, "cannot infer Self for", node->token);
        fputs("help: write [Self = Type] on the trait or provide an expected type\n", stderr);
        return false;
    }
    if (!select_bound(c, caller, node, call, trait, self)) return false;
    if (!call) return true;
    return check_direct_call(source, caller, active, call, expected, checked);
}

// Resolve in the declaration's module. Reusing check_signature substitutes
// Self inside callbacks and tuples as well as in the receiver and result.
static bool match_requirement(Compilation *c, Function *fn, Function *decl, TypeId self) {
    const Sources *sources = &c->sources;
    const Source *source = &sources->items[fn->name.source_id];
    TypeScope scope = decl->type_scope;
    scope.arguments = malloc(sizeof *scope.arguments);
    if (!scope.arguments) {
        perror("malloc");
        return false;
    }
    scope.arguments[0] = self;
    Function *header = fn->requirement = malloc(sizeof *header);
    if (!header) {
        free(scope.arguments);
        perror("malloc");
        return false;
    }
    if (!make_checked_view(header, decl, scope) || !check_signature(c, header, NULL))
        return false;
    if (fn->is_method != header->is_method)
        return declaration_error(source, fn->name, "receiver does not match the trait requirement");
    if (fn->is_unsafe != header->is_unsafe || fn->abi != header->abi)
        return declaration_error(source, fn->name, "safety or ABI differs from the trait requirement");
    if (fn->ordinary_parameter_count != header->ordinary_parameter_count ||
        fn->parameter_count != header->parameter_count)
        return declaration_error(source, fn->name, "parameter lists differ from the trait requirement");
    for (size_t i = 0; i < fn->parameter_count; i++) {
        const Parameter *actual = &fn->parameters[i], *required = &header->parameters[i];
        if (actual->has_default)
            return declaration_error(source, actual->name, "declare defaults only on the trait");
        if (!same_spelling(sources, actual->name, required->name))
            return call_error(sources, actual->name, "expected parameter named", required->name);
        if (!check_expected_type(c, actual->name, required->type_kind, actual->type_kind,
                                 "the implementation parameter")) return false;
        // var changes only the local copy, so it need not match.
    }
    if (!check_expected_type(c, fn->name, header->result_kind, fn->result_kind,
                             "the implementation result")) return false;
    header->signature_id = fn->signature_id;
    return true;
}

// A proof never queues a body. Only a concrete call, a saved method or
// a comparison nested in another aggregate needs an executable index.
static bool concrete_method(Compilation *c, TypeId type, const Trait *trait, Token name,
                            size_t *index) {
    Program *p = &c->program;
    const TypeEntry *entry = type_entry(&c->types, type);
    bool equal = trait == c->types.equal_trait;
    if (equal && entry && entry->equal_slot) {
        *index = entry->equal_slot - 1;
        return true;
    }
    const ImplBlock *block = implementation_for(c, type, trait);
    const Structure *record = structure_for(c, type);
    if (!block || (block->derive.length && record->type_parameter_count)) {
        if (!equal || (record && !block)) return false;
        if (!equality_function(c, type, name, index)) return false;
        if (record) {
            Function *fn = p->instances[*index - p->count].body;
            fn->derived = record;
            fn->receiver_type = type;
            fn->impl_id = record->derive_impl;
            fn->module_id = record->module_id;
        }
    } else {
        Function *decl = trait_requirement(&c->sources, trait, name);
        size_t target = block->methods[decl - trait->requirements];
        if (block->count) {
            TypeId *args = checked_records(entry->arguments, block->count, sizeof *args);
            if (!args) return false;
            // The head already supplies every argument, including the ones
            // inferred for an operator. No additional call syntax is needed.
            Expression request = {.token = name};
            Function caller = {0};
            if (!specialise(c, &caller, &request, target, index, args)) return false;
            Function *body = p->instances[*index - p->count].body;
            if (!body->requirement && !match_requirement(c, body, decl, type)) return false;
        } else *index = target;
    }
    if (equal && type >= FIRST_DYNAMIC) {
        // Recording a signature above can move the table. Reacquire by ID.
        c->types.entries[type - FIRST_DYNAMIC].equal_slot = *index + 1;
        if (!block || block->derive.length)
            return prepare_comparisons(c, type);
    }
    return true;
}

// A nested structure still dispatches to its own implementation. Only a
// tuple or a generated comparison looks inside its children here.
static bool prepare_comparisons(Compilation *c, TypeId type) {
    const AggregateType *shape = aggregate_for(&c->types, type);
    if (!shape) return true;
    const TypeId *elements = shape->elements;
    size_t count = shape->count;
    for (size_t i = 0; i < count; i++) {
        TypeId child = elements[i];
        if (tuple_for(&c->types, child)) {
            if (!prepare_comparisons(c, child)) return false;
        } else if (structure_for(c, child)) {
            size_t ignored;
            const Trait *equal = c->types.equal_trait;
            if (!concrete_method(c, child, equal, equal->requirements[0].name, &ignored))
                return false;
        }
    }
    return true;
}

// Check the request once. For a generic owner, repeat the proof on
// substituted fields when a program actually asks for equality.
static bool generate_equal_methods(Compilation *c) {
    Program *p = &c->program;
    for (size_t i = 0; i < p->structure_count; i++) {
        const Structure *decl = &p->structures[i];
        if (!decl->derive_impl) continue;
        const ImplBlock *block = &p->impls[decl->derive_impl - 1];
        for (size_t j = 0; j < decl->field_count; j++) {
            const Field *field = &decl->fields[j];
            TypeId type = field->type_kind;
            bool conditional = decl->type_parameter_count != 0;
            if (prove(c, type, c->types.equal_trait, conditional, 0, NULL)) continue;
            name_location(&c->sources, block->derive, "error: cannot derive equality for field '");
            const Source *source = &c->sources.items[field->name.source_id];
            fwrite(source->bytes + field->name.start, 1, field->name.length, stderr);
            const AggregateType *tuple;
            while ((tuple = tuple_for(&c->types, type))) {
                size_t k = incomparable(c, tuple, conditional);
                fprintf(stderr, ".%zu", k);
                type = tuple->elements[k];
            }
            fputs("' of type '", stderr);
            write_checked_type(stderr, c, type);
            fputs("'\n", stderr);
            name_location(&c->sources, field->name, "note: field declared here\n");
            return false;
        }

        if (decl->type_parameter_count) continue;
        Function fn = {.impl_id = decl->derive_impl, .is_method = true};
        if (!init_equal_function(c, decl->id, &fn)) {
            free_function(&fn);
            return false;
        }
        fn.module_id = decl->module_id;
        fn.derived = decl;
        if (!append_function(p, &fn)) {
            free_function(&fn);
            return false;
        }
    }
    return true;
}

static bool check_implementations(Compilation *c) {
    Program *p = &c->program;
    const Sources *sources = &c->sources;
    for (size_t i = 0; i < p->impl_count; i++) {
        ImplBlock *block = &p->impls[i];
        if (!block->trait || !block->trait->count) continue;
        block->methods = calloc(block->trait->count, sizeof *block->methods);
        if (!block->methods) {
            perror("calloc");
            return false;
        }
        for (size_t j = 0; j < block->trait->count; j++) block->methods[j] = SIZE_MAX;
    }
    for (size_t i = 0; i < p->count; i++) {
        Function *fn = &p->functions[i];
        if (!fn->impl_id || fn->is_anonymous) continue;
        const ImplBlock *block = &p->impls[fn->impl_id - 1];
        if (!block->trait) continue;
        Function *decl = trait_requirement(sources, block->trait, fn->name);
        if (!decl) {
            call_error(sources, fn->name, "trait has no requirement named", fn->name);
            name_location(sources, block->trait->name, "note: trait declared here\n");
            return false;
        }
        size_t *slot = &block->methods[decl - block->trait->requirements];
        if (*slot != SIZE_MAX) {
            call_error(sources, fn->name, "duplicate implementation of", fn->name);
            name_location(sources, p->functions[*slot].name, "note: first implementation here\n");
            return false;
        }
        TypeId self = fn->receiver_type ? fn->receiver_type : owner_type(c, block->owner);
        if (!match_requirement(c, fn, decl, self)) {
            name_location(sources, decl->name, "note: required by this trait declaration\n");
            return false;
        }
        *slot = i;
    }
    for (size_t i = 0; i < p->impl_count; i++) {
        const ImplBlock *block = &p->impls[i];
        if (!block->trait) continue;
        for (size_t j = 0; j < block->trait->count; j++) {
            if (block->derive.length && p->structures[block->owner->target].type_parameter_count)
                continue; // Generated for a concrete owner on demand.
            if (block->methods[j] != SIZE_MAX) continue;
            Token at = type_node(&p->types, block->trait_path)->last;
            Token name = block->trait->requirements[j].name;
            call_error(sources, at, "missing implementation of", name);
            name_location(sources, name, "note: required here\n");
            return false;
        }
    }
    return true;
}

static bool collect_signatures(Compilation *compilation) {
    const Sources *sources = &compilation->sources;
    Program *program = &compilation->program;
    for (size_t i = 0; i < program->count; i++) {
        Function *function = &program->functions[i];
        if (function->is_anonymous) continue;
        Token name = function->name;
        const Source *source = &sources->items[name.source_id];

        if (function->implementation == IMPL_INTRINSIC)
            identify_intrinsic(source, function);
        if (function->type_parameter_count &&
            (!declare_type_parameters(compilation, function) ||
             !check_type_defaults(compilation, function))) return false;
        if (!check_signature(compilation, function, NULL)) return false;
        if (function->is_method && !check_method(compilation, function)) return false;
        if (function->abi == ABI_C &&
            !check_c_signature(compilation, function))
            return false;
        if (function->implementation == IMPL_INTRINSIC &&
            !check_intrinsic(source, &program->types, function, compilation))
            return false;
        if (function->ellipsis.kind == TOKEN_ELLIPSIS &&
            function->intrinsic_kind != INTRINSIC_LINUX_SYSCALL) {
            return declaration_error(source, function->ellipsis, "only linux.syscall accepts '...'");
        }
        if (function->ellipsis.kind != TOKEN_ELLIPSIS &&
            !record_signature(compilation, function)) return false;
    }
    return true;
}

static const size_t NO_MAIN = SIZE_MAX;

static bool append_type_member(TypeMembers *members, ModuleName member) {
    if (members->count == members->capacity) {
        ModuleName *items = grow_type_array(members->items, &members->capacity, sizeof *items);
        if (!items) return false;
        members->items = items;
    }
    members->items[members->count++] = member;
    return true;
}

// Headers can come from different directories. Do not let import order
// choose between conflicting declarations of the same method.
static bool check_external_members(Compilation *c) {
    const Program *p = &c->program;
    for (size_t i = 0; i < p->structure_count; i++) {
        const Structure *b = &p->structures[i];
        Structure *a = &p->structures[type_entry(&c->types, b->id)->index];
        if (a == b) continue;
        for (size_t j = 0; j < b->members.count; j++) {
            const ModuleName *y = &b->members.items[j];
            const ModuleName *x = associated_name(&c->sources, &a->members, y->name);
            if (!x) {
                if (y->is_public && !append_type_member(&a->members, *y)) return false;
                continue;
            }
            if (x->kind != y->kind || x->is_public != y->is_public)
                return call_error(&c->sources, y->name, "conflicting external member", y->name);
            if (x->kind == NAME_CONSTANT) continue; // Values are available after evaluation.
            const Function *f = &p->functions[x->target], *g = &p->functions[y->target];
            if (f->signature_id == g->signature_id && f->is_method == g->is_method &&
                x->is_public == y->is_public &&
                same_spelling(&c->sources, f->external_name, g->external_name)) continue;
            call_error(&c->sources, y->name, "conflicting external method", y->name);
            name_location(&c->sources, x->name, "note: previous description here\n");
            return false;
        }
    }
    return true;
}

static bool select_entry(Compilation *compilation) {
    Program *program = &compilation->program;
    program->main_index = NO_MAIN;
    if (compilation->kind == COMPILE_LIBRARY) return true;

    // Only the file supplied on the command line can provide the entry.
    const Module *root = &compilation->modules.items[0];
    const Source *entry_source = &compilation->sources.items[root->source_id];
    for (size_t i = 0; i < program->count; i++) {
        const Function *fn = &program->functions[i];
        if (fn->is_anonymous || fn->impl_id) continue;
        if (fn->module_id == 0 && spelling_equals(entry_source, &fn->name, "main")) {
            program->main_index = i;
            break;
        }
    }

    if (program->main_index == NO_MAIN) {
        fprintf(stderr, "%s: error: missing entry function 'main'\n", entry_source->path);
        return false;
    }

    const Function *entry = &program->functions[program->main_index];
    if (entry->type_parameter_count)
        return declaration_error(entry_source, entry->name, "main cannot be generic");
    if (is_external_ava(entry))
        return declaration_error(entry_source, entry->name, "main needs an Ava body");
    if (entry->is_unsafe) {
        Token name = entry->name;
        fprintf(stderr, "%s:%zu:%zu: error: main must be safe\n",
                entry_source->path, name.line, name.column);
        return false;
    }

    if (entry->parameter_count != 0) {
        Token name = entry->name;
        fprintf(stderr, "%s:%zu:%zu: error: main takes no parameters\n",
                entry_source->path, name.line, name.column);
        return false;
    }

    if (entry->result_kind != TYPE_I32) {
        Token result = type_node(&program->types, entry->return_type)->first;
        fprintf(stderr, "%s:%zu:%zu: error: main must declare 'i32' as its return type\n",
                entry_source->path, result.line, result.column);
        return false;
    }
    return true;
}

// Module names ===============================================================

// Each spelling belongs to its own source, especially after a wildcard import.
static bool same_spelling(const Sources *sources, Token a, Token b) {
    if (a.length != b.length) return false;
    const Source *left = &sources->items[a.source_id];
    const Source *right = &sources->items[b.source_id];
    return memcmp(left->bytes + a.start, right->bytes + b.start, a.length) == 0;
}

static const ModuleName *find_module_name(const Sources *sources,
                                          const Module *module, Token name) {
    for (size_t i = 0; i < module->name_count; i++) {
        const ModuleName *entry = &module->names[i];
        if (same_spelling(sources, entry->name, name)) return entry;
    }
    return NULL;
}

static void name_location(const Sources *sources, Token at, const char *message) {
    fprintf(stderr, "%s:%zu:%zu: %s", sources->items[at.source_id].path,
            at.line, at.column, message);
}

static void name_error(const Sources *sources, Token at, const char *message, Token name) {
    name_location(sources, at, message);
    fputs(" '", stderr);
    fwrite(sources->items[name.source_id].bytes + name.start, 1, name.length, stderr);
    fputs("'\n", stderr);
}

static bool is_external_c(const Function *fn) {
    return fn->implementation == IMPL_EXTERNAL && fn->abi == ABI_C;
}

// Reconstruct the written tree, including explicit grouping and role names.
static void write_type(FILE *out, const Source *source, const TypeNodes *types,
                       TypeSyntaxIndex index) {
    const TypeSyntax *node = type_node(types, index);
    switch (node->kind) {
    case TYPE_SYNTAX_NAME:
        fwrite(source->bytes + node->first.start, 1, node->first.length, out);
        return;
    case TYPE_SYNTAX_QUALIFIED:
        write_type(out, source, types, node->child);
        fputc('.', out);
        fwrite(source->bytes + node->last.start, 1, node->last.length, out);
        return;
    case TYPE_SYNTAX_APPLY:
        write_type(out, source, types, node->child);
        fputc('[', out);
        for (size_t i = 0; i < node->argument_count; i++) {
            const TypeArgument *arg = &node->arguments[i];
            if (i) fputs(", ", out);
            if (arg->label.length) {
                fwrite(source->bytes + arg->label.start, 1, arg->label.length, out);
                fputs(" = ", out);
            }
            write_type(out, source, types, arg->type);
        }
        fputc(']', out);
        return;
    case TYPE_SYNTAX_UNIT:
        fputs("()", out);
        return;
    case TYPE_SYNTAX_GROUP:
        fputc('(', out);
        write_type(out, source, types, node->child);
        fputc(')', out);
        return;
    case TYPE_SYNTAX_TUPLE:
        fputc('(', out);
        for (size_t i = 0; i < node->tuple.count; i++) {
            if (i) fputs(", ", out);
            write_type(out, source, types, node->tuple.elements[i]);
        }
        if (node->tuple.count == 1) fputc(',', out);
        fputc(')', out);
        return;
    case TYPE_SYNTAX_FUNCTION:
        if (node->is_unsafe) fputs("unsafe ", out);
        if (node->abi == ABI_C) fputs("abi \"c\" ", out);
        fputs("fn(", out);
        for (size_t i = 0; i < node->ordinary_count; i++) {
            if (i) fputs(", ", out);
            write_type(out, source, types, node->inputs[i].type);
        }
        fputs(") -> ", out);
        write_type(out, source, types, node->child);
        if (node->input_count == node->ordinary_count) return;
        fputs(" with (", out);
        for (size_t i = node->ordinary_count; i < node->input_count; i++) {
            if (i != node->ordinary_count) fputs(", ", out);
            Token role = node->inputs[i].role;
            fwrite(source->bytes + role.start, 1, role.length, out);
            fputs(": ", out);
            write_type(out, source, types, node->inputs[i].type);
        }
        fputc(')', out);
        return;
    }
}

static void note_previous_type(const Sources *sources, const TypeNodes *types,
                               TypeSyntaxIndex index) {
    Token first = type_node(types, index)->first;
    name_location(sources, first, "note: previous declaration uses '");
    write_type(stderr, &sources->items[first.source_id], types, index);
    fputs("'\n", stderr);
}

static bool compatible_c_signatures(const Sources *sources, const TypeNodes *types,
                                    const Function *first, const Function *next) {
    if (first->parameter_count != next->parameter_count) {
        name_error(sources, next->name, "error: conflicting parameter count for C symbol", next->name);
        name_location(sources, first->name, "note: previous declaration is here\n");
        return false;
    }

    for (size_t i = 0; i < first->parameter_count; i++) {
        const Parameter *a = &first->parameters[i];
        const Parameter *b = &next->parameters[i];
        if (a->type_kind != b->type_kind) {
            name_error(sources, type_node(types, b->type)->first,
                       "error: conflicting parameter type for C symbol", next->name);
            note_previous_type(sources, types, a->type);
            return false;
        }
    }

    if (first->result_kind != next->result_kind) {
        name_error(sources, type_node(types, next->return_type)->first,
                   "error: conflicting result type for C symbol", next->name);
        note_previous_type(sources, types, first->return_type);
        return false;
    }
    return true;
}

static bool check_c_symbols(const Compilation *compilation) {
    const Program *program = &compilation->program;
    const Sources *sources = &compilation->sources;

    for (size_t i = 0; i < program->count; i++) {
        const Function *fn = &program->functions[i];
        if (!is_external_c(fn)) continue;

        const Source *file = &sources->items[fn->name.source_id];
        if (spelling_equals(file, &fn->name, "_start"))
            return declaration_error(file, fn->name, "'_start' is reserved for program startup");

        for (size_t j = 0; j < i; j++) {
            const Function *first = &program->functions[j];
            if (!is_external_c(first)) continue;
            if (!same_spelling(sources, first->name, fn->name)) continue;
            if (!compatible_c_signatures(sources, &program->types, first, fn)) return false;

            // All earlier declarations already agree with the first one.
            break;
        }
    }
    return true;
}

static bool add_module_name(const Sources *sources, Module *module, ModuleName entry) {
    if (entry.kind == NAME_STRUCTURE &&
        lookup_type(&sources->items[entry.name.source_id], entry.name) != TYPE_UNKNOWN)
        return call_error(sources, entry.site, "cannot redefine built-in type", entry.name);
    const ModuleName *previous = find_module_name(sources, module, entry.name);
    if (previous) {
        // Several members can publish the same declaration under one name.
        if (module->kind == MODULE_FOLDER &&
            previous->kind == entry.kind && previous->target == entry.target) {
            return true;
        }
        name_error(sources, entry.site, "error: conflicting name", entry.name);
        name_location(sources, previous->site, "note: other binding is here\n");
        return false;
    }

    if (module->name_count == module->name_capacity) {
        if (module->name_capacity > SIZE_MAX / sizeof(ModuleName) / 2) {
            fputs("too many module names\n", stderr);
            return false;
        }
        size_t capacity = module->name_capacity == 0 ? 8 : module->name_capacity * 2;
        ModuleName *names = realloc(module->names, capacity * sizeof(ModuleName));
        if (!names) {
            perror("realloc");
            return false;
        }
        module->names = names;
        module->name_capacity = capacity;
    }
    module->names[module->name_count++] = entry;
    return true;
}

// Derive the namespace from the written filename, even through a symlink.
static bool namespace_name(const Sources *sources, const Import *item, Token *name) {
    if (item->alias.kind == TOKEN_IDENTIFIER) {
        *name = item->alias;
        return true;
    }

    Token path = item->path;
    const Source *source = &sources->items[path.source_id];
    size_t end = path.start + path.length - 1;
    size_t start = end;
    while (start > path.start + 1 && source->bytes[start - 1] != '/') start--;
    if (end - start >= 4 && memcmp(source->bytes + end - 4, ".ava", 4) == 0) {
        end -= 4;
    }

    *name = (Token){
        .kind = TOKEN_IDENTIFIER, .source_id = path.source_id,
        .start = start, .length = end - start,
        .line = path.line, .column = path.column + (start - path.start),
    };
    bool valid = start < end && is_word_start(source->bytes[start]);
    for (size_t i = start + 1; valid && i < end; i++) {
        valid = is_word_continue(source->bytes[i]);
    }
    if (valid && word_kind(source, name) == TOKEN_IDENTIFIER) return true;
    name_location(sources, path, "error: invalid namespace name, use 'as' with an identifier\n");
    return false;
}

static bool bind_import(const Sources *sources, Module *module,
                        const Module *target, const Import *item) {
    if (item->kind == IMPORT_NAMESPACE) {
        Token name;
        if (!namespace_name(sources, item, &name)) return false;
        ModuleName entry = {
            .name = name, .site = name, .kind = NAME_NAMESPACE,
            .target = item->target_module, .is_public = item->is_public,
        };
        return add_module_name(sources, module, entry);
    }

    if (item->kind == IMPORT_ALL) {
        for (size_t i = 0; i < target->name_count; i++) {
            ModuleName entry = target->names[i];
            if (!entry.is_public) continue;
            entry.site = item->path;
            entry.is_public = item->is_public;
            if (!add_module_name(sources, module, entry)) return false;
        }
        return true;
    }

    for (size_t i = 0; i < item->count; i++) {
        ImportMember member = item->members[i];
        const ModuleName *found = find_module_name(sources, target, member.name);
        if (!found) {
            name_error(sources, member.name, "error: unknown imported name", member.name);
            return false;
        }
        if (!found->is_public) {
            name_error(sources, member.name, "error: private name", member.name);
            name_location(sources, found->site, "note: bound privately here\n");
            return false;
        }
        ModuleName entry = *found;
        entry.name = member.local;
        entry.site = member.local;
        entry.is_public = item->is_public;
        if (!add_module_name(sources, module, entry)) return false;
    }
    return true;
}

static bool bind_folder_names(const Sources *sources, const Modules *modules,
                              Module *folder) {
    for (size_t i = 0; i < folder->members.count; i++) {
        size_t id = folder->members.items[i].module_id;
        const Module *member = &modules->items[id];

        for (size_t j = 0; j < member->name_count; j++) {
            ModuleName entry = member->names[j];
            if (!entry.is_public) continue;
            if (!add_module_name(sources, folder, entry)) return false;
        }
    }
    return true;
}

static bool bind_module_names(Compilation *compilation) {
    const Sources *sources = &compilation->sources;
    Modules *modules = &compilation->modules;
    const Program *program = &compilation->program;

    // Parsing has assigned stable declaration indices. Signatures can depend
    // on imported types, so assemble the namespaces before resolving them.
    for (size_t i = 0; i < program->count; i++) {
        const Function *function = &program->functions[i];
        if (function->is_anonymous || function->impl_id) continue;
        Token name = function->name;
        const Source *source = &sources->items[name.source_id];
        for (size_t j = 0; j < i; j++) {
            const Function *earlier = &program->functions[j];
            if (earlier->is_anonymous || earlier->impl_id ||
                earlier->module_id != function->module_id) continue;

            Token previous = earlier->name;
            if (same_name(source, name, previous)) {
                return duplicate_name(source, "function", name, previous);
            }
        }

        Module *module = &modules->items[function->module_id];
        ModuleName entry = {
            .name = function->name, .site = function->name, .kind = NAME_FUNCTION,
            .target = i, .is_public = function->is_public,
        };
        if (!add_module_name(sources, module, entry)) return false;
    }

    for (size_t i = 0; i < program->constant_count; i++) {
        const ModuleConstant *constant = &program->constants[i];
        if (constant->scope.impl_id) continue;
        Module *module = &modules->items[constant->scope.module_id];
        Token name = constant->declaration.name;
        ModuleName entry = {
            .name = name, .site = name, .kind = NAME_CONSTANT,
            .target = i, .is_public = constant->is_public,
        };
        if (!add_module_name(sources, module, entry)) return false;
    }

    for (size_t i = 0; i < program->structure_count; i++) {
        const Structure *decl = &program->structures[i];
        ModuleName entry = {
            .name = decl->name, .site = decl->name, .kind = NAME_STRUCTURE,
            .target = i, .is_public = decl->is_public,
        };
        Module *module = &modules->items[decl->module_id];
        if (!add_module_name(sources, module, entry)) return false;
        for (size_t j = 0; j < decl->alias_count; j++) {
            entry.name = entry.site = decl->aliases[j];
            if (!add_module_name(sources, module, entry)) return false;
        }
    }

    for (size_t i = 0; i < program->trait_count; i++) {
        const Trait *trait = &program->traits[i];
        ModuleName entry = {.name = trait->name, .site = trait->name, .kind = NAME_TRAIT,
                            .target = i, .is_public = trait->is_public};
        if (!add_module_name(sources, &modules->items[trait->module_id], entry)) return false;
    }

    // At this point in the traversal each dependency has its re-exports too.
    for (size_t i = 0; i < modules->order.count; i++) {
        Module *module = &modules->items[modules->order.items[i]];
        if (module->kind == MODULE_FOLDER) {
            if (!bind_folder_names(sources, modules, module)) return false;
            continue;
        }
        for (size_t j = 0; j < module->count; j++) {
            const Import *item = &module->imports[j];
            const Module *target = &modules->items[item->target_module];
            if (!bind_import(sources, module, target, item)) return false;
        }
    }
    return true;
}

// Members live in one table per declaration, independent of the number
// of impl blocks or the spelling used by an importing module.
static bool add_associated_name(Compilation *c, size_t impl_id, ModuleName member) {
    const ModuleName *owner = c->program.impls[impl_id - 1].owner;
    TypeMembers *members = owner->kind == NAME_PRIMITIVE
        ? &c->primitives[owner->target].members : &c->program.structures[owner->target].members;
    member.exact_owner = c->program.impls[impl_id - 1].closed;
    const ModuleName *earlier = NULL;
    for (size_t i = 0; i < members->count; i++) {
        const ModuleName *peer = &members->items[i];
        if (member.exact_owner && peer->exact_owner && peer->exact_owner != member.exact_owner)
            continue;
        if (same_spelling(&c->sources, peer->name, member.name)) {
            earlier = peer;
            break;
        }
    }
    if (earlier) {
        // Functions and constants are collected separately. Report the
        // later spelling even if we visited its declaration first.
        Token first = earlier->name, second = member.name;
        if (second.source_id == first.source_id && second.start < first.start) {
            first = member.name;
            second = earlier->name;
        }
        name_error(&c->sources, second, "error: duplicate associated name", second);
        name_location(&c->sources, first, "note: other member declared here\n");
        return false;
    }
    return append_type_member(members, member);
}

// Library roots and file paths are already canonical. Compare the complete
// parent directory, independent of how the file entered the module graph.
static bool is_core_source(const Compilation *c, size_t module_id) {
    const char *root = find_library(&c->libraries, "core", 4);
    const Module *module = &c->modules.items[module_id];
    if (!root || module->kind != MODULE_FILE) return false;
    const char *path = module->canonical_path;
    const char *slash = strrchr(path, '/');
    if (!slash) return false;
    size_t parent = slash == path ? 1 : (size_t)(slash - path);
    return strlen(root) == parent && memcmp(path, root, parent) == 0 &&
           is_ava_filename(slash + 1);
}

// Validate the claim even when no expression uses the operator.
static bool collect_trait_roles(Compilation *c) {
    for (size_t i = 0; i < c->program.trait_count; i++) {
        const Trait *trait = &c->program.traits[i];
        if (!trait->role.length) continue;
        const Source *source = &c->sources.items[trait->name.source_id];
        Token role = trait->role;
        role.start++;
        role.length -= 2;
        if (!spelling_equals(source, &role, "ops.equal"))
            return declaration_error(source, trait->role, "unknown builtin trait role");
        if (!trait->is_public || !is_core_source(c, trait->module_id))
            return declaration_error(source, trait->role,
                                     "ops.equal requires a public trait in the selected core");
        if (c->types.equal_trait) {
            declaration_error(source, trait->role, "duplicate ops.equal role");
            name_location(&c->sources, c->types.equal_trait->role, "note: first declaration here\n");
            return false;
        }
        c->types.equal_trait = trait;
    }
    return true;
}

static bool check_equal_requirement(const Compilation *c) {
    const Trait *trait = c->types.equal_trait;
    if (!trait) return true;
    const Source *source = &c->sources.items[trait->name.source_id];
    const Function *fn = trait->requirements;
    if (trait->count == 1 && spelling_equals(source, &fn->name, "equal") &&
        fn->is_method && !fn->is_unsafe && fn->abi == ABI_AVA &&
        fn->ordinary_parameter_count == 2 && fn->parameter_count == 2 &&
        !fn->parameters[0].is_mutable && !fn->parameters[1].is_mutable &&
        !fn->parameters[0].has_default && !fn->parameters[1].has_default &&
        spelling_equals(source, &fn->parameters[1].name, "other") &&
        fn->parameters[1].type_kind == fn->type_scope.first && fn->result_kind == TYPE_BOOL)
        return true;
    return declaration_error(source, trait->role,
                             "ops.equal requires exactly 'fn equal(self, other: Self) -> bool'");
}

// Aliases change the visible spelling. Ownership follows the original
// declaration, and uniqueness follows the resolved trait and target type.
static bool valid_owner(Compilation *c, ImplBlock *block, const TypeSyntax *target,
                        const TypeSyntax *applied, const Structure *decl) {
    const Source *source = &c->sources.items[target->last.source_id];
    Program *program = &c->program;
    if (block->derive.length) return true;
    if (applied && (!decl->type_parameter_count || block->external_module.length))
        return declaration_error(source, target->last, "expected a generic source structure");
    if (decl->type_parameter_count && !applied)
        return declaration_error(source, target->last, "expected type arguments on impl owner");
    if (block->count) {
        if (block->count != decl->type_parameter_count || applied->argument_count != block->count)
            return declaration_error(source, target->last, "wrong number of impl parameters");
        for (size_t j = 0; j < block->count; j++) {
            TypeParameter *param = &block->parameters[j];
            TypeArgument arg = applied->arguments[j];
            const TypeSyntax *node = type_node(&program->types, arg.type);
            if (arg.label.length || node->kind != TYPE_SYNTAX_NAME ||
                !same_name(source, node->first, param->name) ||
                param->default_type != NO_TYPE_SYNTAX)
                return declaration_error(source, node->first,
                                         "expected impl parameters in declaration order");
            for (size_t k = 0; k < j; k++)
                if (same_name(source, param->name, block->parameters[k].name))
                    return duplicate_name(source, "type parameter", param->name,
                                          block->parameters[k].name);
        }
    }
    return true;
}

static bool bind_trait_impl(Compilation *c, size_t index) {
    Program *program = &c->program;
    ImplBlock *block = &program->impls[index];
    const TypeSyntax *path = type_node(&program->types, block->trait_path);
    const TypeSyntax *target = type_node(&program->types, block->target);
    const TypeSyntax *applied = target->kind == TYPE_SYNTAX_APPLY ? target : NULL;
    if (applied) target = type_node(&program->types, applied->child);
    const Source *source = &c->sources.items[path->first.source_id];
    if (path->kind != TYPE_SYNTAX_NAME && path->kind != TYPE_SYNTAX_QUALIFIED)
        return declaration_error(source, path->first, "expected a trait name");
    const ModuleName *entry = type_path(c, block->module_id, path);
    if (!entry) return false;
    if (entry->kind != NAME_TRAIT)
        return call_error(&c->sources, path->last, "expected a trait, found", path->last);
    block->trait = &program->traits[entry->target];
    if (block->derive.length && block->trait != c->types.equal_trait)
        return declaration_error(source, path->last,
                                 "@derive requires the selected core's ops.equal trait");

    const Structure *decl = NULL;
    TypeId type = type_from_syntax(source, target);
    if (type != TYPE_UNKNOWN) {
        if (applied || block->count)
            return declaration_error(source, target->last, "expected a generic structure");
        block->owner = &c->primitives[type].qualifier;
    } else {
        block->owner = type_path(c, block->module_id, target);
        if (!block->owner) return false;
        if (block->owner->kind != NAME_STRUCTURE)
            return call_error(&c->sources, target->last, "expected a structure, found", target->last);
        decl = &program->structures[block->owner->target];
        if (!valid_owner(c, block, target, applied, decl)) return false;
        type = decl->id;
    }
    if (block->trait == c->types.equal_trait && !decl &&
        (is_integer(type) || type == TYPE_BOOL || type == TYPE_UNIT))
        return declaration_error(source, target->last, "cannot replace builtin equality");
    bool owns_type = decl && !decl->external_module.length && decl->module_id == block->module_id;
    if (block->trait->module_id != block->module_id && !owns_type) {
        name_location(&c->sources, path->last,
                      "error: this module defines neither the trait nor the target type\n");
        name_location(&c->sources, block->trait->name, "note: trait declared here\n");
        if (decl) name_location(&c->sources, decl->name, "note: structure declared here\n");
        return false;
    }
    // Resolve the conditions before a field type asks whether a bound holds.
    Function head = {.module_id = block->module_id};
    for (size_t i = 0; i < block->count; i++)
        if (!resolve_bounds(c, &head, &block->parameters[i])) return false;
    return true;
}

// Bounds cannot disambiguate overlapping owners. Only distinct, fully
// specified applications of one outer declaration are disjoint.
static bool check_overlap(Compilation *c) {
    Program *p = &c->program;
    for (size_t i = 0; i < p->impl_count; i++) {
        const ImplBlock *block = &p->impls[i];
        if (!block->trait) continue;
        for (size_t j = 0; j < i; j++) {
            const ImplBlock *other = &p->impls[j];
            if (other->trait != block->trait ||
                owner_type(c, other->owner) != owner_type(c, block->owner)) continue;
            if (block->closed && other->closed && block->closed != other->closed) continue;
            Token at = type_node(&p->types, block->trait_path)->last;
            name_location(&c->sources, at, "error: duplicate implementation for this trait and type\n");
            Token previous = type_node(&p->types, other->trait_path)->last;
            name_location(&c->sources, previous, "note: first implementation here\n");
            return false;
        }
    }
    return true;
}

// Module tables no longer grow, so their entries are stable. Do this before
// resolving signatures and defaults that can mention Self or a later member.
// Each executable member already owns an independent type scope. Reuse
// that machinery, preserving the split for explicit method arguments.
static bool inherit_owner(const ImplBlock *block, Function *fn) {
    if (!block->count) return true;
    size_t count = block->count + fn->type_parameter_count;
    TypeParameter *list = calloc(count, sizeof *list);
    if (!list) { perror("calloc"); return false; }
    for (size_t i = 0; i < block->count; i++) {
        list[i] = block->parameters[i];
        list[i].bounds = checked_records(list[i].bounds, list[i].bound_count, sizeof(Bound));
        if (list[i].bound_count && !list[i].bounds) {
            for (size_t j = 0; j < i; j++) free(list[j].bounds);
            free(list);
            return false;
        }
    }
    if (fn->type_parameter_count)
        memcpy(list + block->count, fn->type_parameters, fn->type_parameter_count * sizeof *list);
    free(fn->type_parameters);
    fn->type_parameters = list;
    fn->owner_count = block->count;
    fn->type_parameter_count = count;
    return true;
}

static bool bind_impls(Compilation *c) {
    Program *program = &c->program;
    for (TypeId type = 1; type < FIRST_DYNAMIC; type++) {
        c->primitives[type].qualifier = (ModuleName){.kind = NAME_PRIMITIVE, .target = type};
    }
    for (size_t i = 0; i < program->impl_count; i++) {
        ImplBlock *block = &program->impls[i];
        const TypeSyntax *target = type_node(&program->types, block->target);
        const TypeSyntax *applied = target->kind == TYPE_SYNTAX_APPLY ? target : NULL;
        if (applied) target = type_node(&program->types, applied->child);
        if (block->count && !applied)
            return declaration_error(&c->sources.items[target->first.source_id], target->first,
                                     "expected an applied type after impl parameters");
        if (target->kind != TYPE_SYNTAX_NAME && target->kind != TYPE_SYNTAX_QUALIFIED)
            return declaration_error(&c->sources.items[target->first.source_id], target->first,
                                     "expected a structure or primitive type after impl");
        if (block->trait_path != NO_TYPE_SYNTAX) {
            if (!bind_trait_impl(c, i)) return false;
            continue;
        }
        TypeId type = type_from_syntax(&c->sources.items[target->first.source_id], target);
        if (type != TYPE_UNKNOWN) {
            if (applied) return call_error(&c->sources, target->last,
                                           "expected a generic structure, found", target->last);
            if (block->external_module.length || !is_core_source(c, block->module_id))
                return call_error(&c->sources, target->first,
                                  "only a file directly inside the selected core library can implement",
                                  target->first);
            block->owner = &c->primitives[type].qualifier;
            continue;
        }
        block->owner = type_path(c, block->module_id, target);
        if (!block->owner) return false;
        if (block->owner->kind != NAME_STRUCTURE)
            return call_error(&c->sources, target->last, "expected a structure, found", target->last);
        const Structure *decl = &program->structures[block->owner->target];
        if (!valid_owner(c, block, target, applied, decl)) return false;
        if ((decl->external_module.length || block->external_module.length) &&
            !same_spelling(&c->sources, decl->external_module, block->external_module))
            return declaration_error(&c->sources.items[target->last.source_id], target->last,
                                     "impl and structure must have the same external owner");
        if (decl->module_id != block->module_id) {
            name_error(&c->sources, target->last,
                       "error: impl belongs in the defining module of", target->last);
            name_location(&c->sources, decl->name, "note: structure declared here\n");
            return false;
        }
    }
    return true;
}

// Bounds in field types can already depend on a trait implementation.
// Closed owners, in turn, need the field types before we can apply them.
static bool bind_members(Compilation *c) {
    Program *program = &c->program;
    for (size_t i = 0; i < program->impl_count; i++) {
        ImplBlock *block = &program->impls[i];
        if (block->count || type_node(&program->types, block->target)->kind != TYPE_SYNTAX_APPLY)
            continue;
        if (!resolve_type(c, block->module_id, (TypeScope){0}, block->target, &block->closed))
            return false;
    }
    for (size_t i = 0; i < program->count; i++) {
        const Function *fn = &program->functions[i];
        if (!fn->impl_id || fn->is_anonymous) continue;
        const ImplBlock *block = &program->impls[fn->impl_id - 1];
        if (block->trait && fn->type_parameter_count)
            return declaration_error(&c->sources.items[fn->name.source_id], fn->name,
                                     "a trait method cannot add type parameters");
        if (!inherit_owner(block, &program->functions[i])) return false;
        if (block->trait) continue;
        ModuleName member = {.name = fn->name, .site = fn->name, .kind = NAME_FUNCTION,
                             .target = i, .is_public = fn->is_public};
        if (!add_associated_name(c, fn->impl_id, member)) return false;
    }
    for (size_t i = 0; i < program->constant_count; i++) {
        const ModuleConstant *constant = &program->constants[i];
        if (!constant->scope.impl_id) continue;
        if (!inherit_owner(&program->impls[constant->scope.impl_id - 1],
                           &program->constants[i].scope)) return false;
        Token name = constant->declaration.name;
        ModuleName member = {.name = name, .site = name, .kind = NAME_CONSTANT,
                             .target = i, .is_public = constant->is_public};
        if (!add_associated_name(c, constant->scope.impl_id, member)) return false;
    }
    return true;
}

// The root table already accounts for folder imports, aliases and re-exports.
static bool select_c_exports(Compilation *compilation) {
    const Module *root = &compilation->modules.items[0];
    const Sources *sources = &compilation->sources;
    Program *program = &compilation->program;
    bool found = false;

    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *entry = &root->names[i];
        if (entry->kind != NAME_FUNCTION) continue;
        Function *fn = &program->functions[entry->target];
        if (!fn->requests_c_export) continue;
        if (fn->module_id != 0 && !entry->is_public) continue;
        if (fn->is_c_export) continue;

        // Compare the names on the definitions, even when Ava uses aliases.
        for (size_t j = 0; j < program->count; j++) {
            const Function *other = &program->functions[j];
            if (!other->is_c_export && !is_external_c(other)) continue;
            if (!same_spelling(sources, other->name, fn->name)) continue;
            if (other->is_c_export) {
                name_error(sources, fn->name, "error: duplicate C export", fn->name);
                name_location(sources, other->name, "note: previous definition is here\n");
                return false;
            }
            if (!compatible_c_signatures(sources, &program->types, other, fn)) return false;
        }
        fn->is_c_export = true;
        found = true;
    }

    if (!found && compilation->kind == COMPILE_LIBRARY && !compilation->library_module) {
        fprintf(stderr, "%s: error: library has no C exports\n",
                sources->items[root->source_id].path);
        return false;
    }
    return true;
}

// A source declaration gets its owner when first published. Re-exporting
// an external declaration changes only the name used in this interface.
static bool publish_structure(Compilation *c, Structure *decl, const Module *root) {
    if (decl != structure_for(c, decl->id)) return true;
    const ModuleName *first = NULL, *another = NULL, *original = NULL;
    Token preferred = decl->external_module.length ? decl->external_name : decl->name;
    for (size_t j = 0; j < root->name_count; j++) {
        const ModuleName *entry = &root->names[j];
        if (!entry->is_public || entry->kind != NAME_STRUCTURE ||
            owner_type(c, entry) != decl->id) continue;
        if (!first) first = entry;
        else another = entry;
        if (same_spelling(&c->sources, entry->name, preferred)) original = entry;
    }
    if (!first) return true;
    if (decl->type_parameter_count)
        return call_error(&c->sources, first->site, "cannot publish generic structure", decl->name);
    if (!decl->external_module.length && !original && another) {
        call_error(&c->sources, another->site, "ambiguous first publication of", decl->name);
        name_location(&c->sources, first->site, "note: another public alias here\n");
        fputs("help: export the original name or choose one public name\n", stderr);
        return false;
    }
    decl->published = true;
    decl->interface_name = (original ? original : first)->name;
    return true;
}

static bool select_ava_exports(Compilation *compilation) {
    if (!compilation->library_module) return true;

    const Module *root = &compilation->modules.items[0];
    const Sources *sources = &compilation->sources;
    bool found = false;
    for (size_t i = 0; i < compilation->program.structure_count; i++) {
        Structure *decl = &compilation->program.structures[i];
        if (!publish_structure(compilation, decl, root)) return false;
    }
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *entry = &root->names[i];
        if (!entry->is_public) continue;
        if (entry->kind == NAME_STRUCTURE) {
            found = true;
            continue;
        }
        if (entry->kind == NAME_TRAIT) {
            name_error(sources, entry->site, "error: cannot publish trait",
                       entry->name);
            return false;
        }
        if (entry->kind != NAME_FUNCTION) {
            name_error(sources, entry->site, "error: expected a public function, found", entry->name);
            return false;
        }
        Function *fn = &compilation->program.functions[entry->target];
        // A dependency may publish a template to source clients. Only the
        // public names of this root must fit the generated interface.
        if (is_template(fn)) {
            name_error(sources, entry->site, "error: cannot publish generic function",
                       entry->name);
            name_location(sources, fn->name,
                          "note: distribute the source or export a concrete wrapper\n");
            return false;
        }
        // Forwarded declarations have no body to retain in this object.
        if (is_external_ava(fn)) continue;
        if (fn->implementation != IMPL_SOURCE || fn->abi != ABI_AVA) {
            name_error(sources, entry->site, "error: unsupported Ava export", entry->name);
            return false;
        }
        fn->is_ava_export = true;
        found = true;
    }
    if (!found) {
        fprintf(stderr, "%s: error: library has no public Ava definitions\n",
                sources->items[root->source_id].path);
    }
    return found;
}

// A constant block can declare locals just as a function body can.
static bool prepare_bindings(Function *scope, ActiveBindings *active) {
    size_t capacity = count_bindings(scope);
    if (capacity == 0) return true;

    Bindings *bindings = &scope->bindings;
    bindings->items = calloc(capacity, sizeof *bindings->items);
    bindings->initialisers = calloc(capacity, sizeof *bindings->initialisers);
    active->indices = calloc(capacity, sizeof *active->indices);
    if (!bindings->items || !bindings->initialisers || !active->indices) {
        perror("calloc");
        free(active->indices);
        return false;
    }
    return true;
}

// A distributed value is data. Check the resolved expression so that a
// reference to a constant or function can be distinguished from a projection.
static bool interface_data(const Compilation *c, const Function *scope, size_t index) {
    if (!scope->external_module.length) return true;
    const Expression *node = &scope->expressions.nodes[index];
    switch (node->kind) {
    case EXPR_UNIT:
        return true;
    case EXPR_LEAF:
        if (node->token.kind == TOKEN_INTEGER || node->token.kind == TOKEN_TRUE ||
            node->token.kind == TOKEN_FALSE) return true;
        // fall through
    case EXPR_MEMBER:
        if (node->is_module_constant || node->is_function_ref) return true;
        break;
    case EXPR_UNARY:
        if (node->token.kind == TOKEN_MINUS &&
            scope->expressions.nodes[node->operand].token.kind == TOKEN_INTEGER) return true;
        break;
    case EXPR_TUPLE:
        for (size_t i = 0; i < node->tuple.count; i++)
            if (!interface_data(c, scope, node->tuple.elements[i])) return false;
        return true;
    case EXPR_STRUCT:
        for (size_t i = 0; i < node->argument_count; i++)
            if (!interface_data(c, scope, node->arguments[i].value_index)) return false;
        return true;
    default:
        break;
    }
    return declaration_error(&c->sources.items[node->token.source_id], node->token,
                             "expected data or a reference in an external initialiser");
}

enum { MAX_CONSTANT_DEPTH = 128 };

static bool check_module_constant(Compilation *compilation,
                                  ModuleConstant *constant, Token use, size_t depth) {
    if (constant->state == INIT_CHECKED) return true;

    const Sources *sources = &compilation->sources;
    const Statement *decl = &constant->declaration;
    if (constant->state == INIT_CHECKING) {
        call_error(sources, use, "circular type dependency for", decl->name);
        name_location(sources, decl->name, "note: constant declared here\n");
        fputs("help: give one of the constants in this cycle an explicit type\n", stderr);
        return false;
    }
    if (depth >= MAX_CONSTANT_DEPTH) {
        return call_error(sources, use, "type dependency too deep for", decl->name);
    }

    constant->state = INIT_CHECKING;
    Function *scope = &constant->scope;
    const Source *source = &sources->items[decl->name.source_id];
    ActiveBindings active = {
        .compilation = compilation,
        .constant_depth = depth + 1
    };
    if (!prepare_bindings(scope, &active)) return false;
    bool ok = check_initialiser(source, scope, &active, decl, &scope->result_kind) &&
              interface_data(compilation, scope, decl->value_index);
    free_inference(&active.results);
    free(active.indices);
    if (!ok) return false;

    constant->state = INIT_CHECKED;
    return true;
}

// A constant has one result per owner, regardless of the method that
// asks for it. Publish its slot before checking its initialiser so the
// existing dependency checks can see a recursive request.
static bool apply_constant(Compilation *c, const Function *scope, Expression *node, size_t depth) {
    Program *p = &c->program;
    size_t index = node->constant_index;
    ModuleConstant *decl = &p->constants[index];
    const Function *fn = &decl->scope;
    const ModuleName *base = p->impls[fn->impl_id - 1].owner;
    const Expression *path = &scope->expressions.nodes[node->base_index];
    TypeId owner;
    if (!resolve_member_owner(c, scope, base, path, &owner)) return false;
    if (owner == owner_type(c, base))
        return call_error(&c->sources, path->token, "supply the type arguments of", path->token);
    TypeScope types = fn->type_scope;
    types.arguments = type_entry(&c->types, owner)->arguments;
    if (is_template(scope)) {
        if (!fn->result_kind && !check_module_constant(c, decl, node->token, depth)) return false;
        if (!decl->declaration.has_type) {
            node->type = fn->result_kind;
            return true;
        }
        return resolve_type(c, fn->module_id, types, decl->declaration.type, &node->type);
    }
    size_t i = 0;
    while (i < p->pending_count) {
        const Function *item = &p->pending_constants[i]->scope;
        if (item->template_index == index && item->receiver_type == owner) break;
        i++;
    }
    if (i == p->pending_count) {
        if (i == MAX_INSTANCES)
            return call_error(&c->sources, node->token, "too many applications of", node->token);
        if (i == p->pending_capacity) {
            ModuleConstant **items = grow_type_array(p->pending_constants, &p->pending_capacity,
                                                    sizeof *items);
            if (!items) return false;
            p->pending_constants = items;
        }
        ModuleConstant *item = calloc(1, sizeof *item);
        if (!item) { perror("calloc"); return false; }
        p->pending_constants[p->pending_count++] = item;
        item->declaration = decl->declaration;
        item->is_public = decl->is_public;
        types.arguments = checked_records(types.arguments, types.count, sizeof(TypeId));
        if (!types.arguments || !make_checked_view(&item->scope, fn->syntax, types)) return false;
        item->scope.template_index = index;
        item->scope.receiver_type = owner;
        item->scope.type_parameter_count = 0;
        if (item->declaration.has_type &&
            !resolve_type(c, fn->module_id, types, item->declaration.type,
                          &item->scope.result_kind)) return false;
        if (!check_module_constant(c, item, node->token, depth)) return false;
    }
    ModuleConstant *item = p->pending_constants[i];
    if (!item->scope.result_kind && !check_module_constant(c, item, node->token, depth)) return false;
    node->type = item->scope.result_kind;
    node->constant_index = p->constant_count + i;
    return true;
}

static bool check_module_initialisers(Compilation *compilation,
                                      size_t id, bool annotated) {
    const Module *module = &compilation->modules.items[id];
    // Check declarations, not the spellings visible through imports.
    for (size_t i = 0; i < module->constant_count; i++) {
        ModuleConstant *constant = &compilation->program.constants[module->first_constant + i];
        const Statement *decl = &constant->declaration;
        if (decl->has_type != annotated) continue;
        if (!check_module_constant(compilation, constant, decl->name, 0)) return false;
    }
    return true;
}

static bool check_module_constants(Compilation *compilation) {
    Program *program = &compilation->program;
    if (program->constant_count == 0) return true;

    // An annotation makes the type available before any initialiser is checked.
    for (size_t i = 0; i < program->constant_count; i++) {
        ModuleConstant *constant = &program->constants[i];
        const Statement *decl = &constant->declaration;
        Function *fn = &constant->scope;
        if (fn->owner_count && !declare_type_parameters(compilation, fn)) return false;
        if (fn->impl_id) {
            const ImplBlock *block = &program->impls[fn->impl_id - 1];
            if (!resolve_type(compilation, fn->module_id, fn->type_scope, block->target,
                              &fn->receiver_type)) return false;
        }
        if (!decl->has_type) continue;
        if (!resolve_type(compilation, constant->scope.module_id, fn->type_scope, decl->type,
                          &constant->scope.result_kind))
            return false;
    }

    const Modules *modules = &compilation->modules;
    for (size_t i = 0; i < modules->order.count; i++) {
        size_t id = modules->order.items[i];
        // First infer missing types, then validate annotated declarations.
        if (!check_module_initialisers(compilation, id, false)) return false;
        if (!check_module_initialisers(compilation, id, true)) return false;
    }
    return true;
}

// Check the signature clients see independently of the storage a type needs.
// A private implementation block may have members for use within its module.
static bool public_owner(const Compilation *c, const Function *fn) {
    if (!fn->impl_id) return true;
    const ModuleName *owner = c->program.impls[fn->impl_id - 1].owner;
    return owner->kind == NAME_PRIMITIVE || c->program.structures[owner->target].is_public;
}

static bool check_public_types(const Compilation *c) {
    const Program *program = &c->program;
    const char *message = "public declaration exposes private type";
    for (size_t i = 0; i < program->count; i++) {
        const Function *fn = &program->functions[i];
        if (!fn->is_public || !public_owner(c, fn)) continue;
        if (!public_value_type(c, fn->result_kind, fn->name, message)) return false;
        for (size_t j = 0; j < fn->parameter_count; j++) {
            const Parameter *p = &fn->parameters[j];
            if (!public_value_type(c, p->type_kind, p->name, message)) return false;
        }
    }
    for (size_t i = 0; i < program->constant_count; i++) {
        const ModuleConstant *item = &program->constants[i];
        if (item->is_public && public_owner(c, &item->scope) &&
            !public_value_type(c, item->scope.result_kind, item->declaration.name, message))
            return false;
    }
    return true;
}

// Each field default starts with an empty lexical scope in the declaring
// module. Bindings have stable indices but are invisible to sibling defaults.
static bool check_default_view(Compilation *c, const Structure *decl, Function *scope,
                               const TypeId *elements) {
    const Source *source = &c->sources.items[decl->name.source_id];
    ActiveBindings storage = {.compilation = c};
    if (!prepare_bindings(scope, &storage)) return false;
    for (size_t j = 0; j < decl->field_count; j++) {
        const Field *field = &decl->fields[j];
        if (!field->has_default) continue;
        ActiveBindings local = {
            .indices = storage.indices, .compilation = c, .default_owner = scope,
        };
        bool ok = visit_expected_expression(source, scope, &local, field->default_index,
                                            elements ? elements[j] : field->type_kind, "the field default") &&
                  interface_data(c, scope, field->default_index);
        free_inference(&local.results);
        if (!ok) {
            name_location(&c->sources, field->name, "note: while checking this field default\n");
            free(storage.indices);
            return false;
        }
    }
    free(storage.indices);
    return true;
}

static bool check_field_defaults(Compilation *c) {
    for (size_t i = 0; i < c->program.structure_count; i++) {
        Structure *decl = &c->program.structures[i];
        if (decl->type_parameter_count && !begin_abstract_check(&decl->defaults, decl->scope))
            return false;
        if (!check_default_view(c, decl, &decl->defaults, NULL)) return false;
    }
    return true;
}

// Each checked view owns its substitutions and expression records. Nested
// requests can move the type table, so keep the view and shape separately.
static bool check_default_instance(Compilation *c, TypeId id) {
    TypeEntry *entry = &c->types.entries[id - FIRST_DYNAMIC];
    Structure *decl = &c->program.structures[entry->index];
    TypeScope scope = decl->scope;
    Function *view = calloc(1, sizeof *view);
    if (!view) { perror("calloc"); return false; }
    entry->defaults = view;
    scope.arguments = checked_records(entry->arguments, scope.count, sizeof *scope.arguments);
    if (!scope.arguments) return false;
    if (!make_checked_view(view, decl->defaults.syntax, scope)) return false;
    view->field_template = &decl->defaults;
    return check_default_view(c, decl, view, entry->application->elements);
}

static bool check_defaults(const Source *source, Function *function,
                           const ActiveBindings *body) {
    for (size_t i = 0; i < function->parameter_count; i++) {
        const Parameter *parameter = &function->parameters[i];
        if (!parameter->has_default) continue;

        // Leave the body's active parameter indices untouched. Each default
        // starts with an empty list in the unused part of the same array.
        ActiveBindings local = {
            .indices = &body->indices[body->count],
            .compilation = body->compilation,
            .default_owner = function,
        };
        bool ok = visit_expected_expression(source, function, &local, parameter->default_index,
                                            parameter->type_kind, "the parameter default") &&
                  interface_data(body->compilation, function, parameter->default_index);
        free_inference(&local.results);
        if (!ok) {
            Token name = parameter->name;
            fprintf(stderr, "%s:%zu:%zu: note: while checking the default for '",
                    source->path, name.line, name.column);
            fwrite(&source->bytes[name.start], 1, name.length, stderr);
            fputs("'\n", stderr);
            return false;
        }
    }
    return true;
}

// Parameter defaults belong to the declaration, even without a body.
static bool check_function(Compilation *compilation, Function *function,
                           const ScopeLink *outer) {
    const Source *source = &compilation->sources.items[function->name.source_id];
    ActiveBindings active = {
        .compilation = compilation,
        .outer = outer,
        .constant_depth = outer ? outer->active->constant_depth : 0,
    };
    if (!prepare_bindings(function, &active)) return false;

    bind_parameters(function, &active);
    bool ok = check_defaults(source, function, &active);
    if (function->is_requirement) {
        free(active.indices);
        free_inference(&active.results);
        return ok;
    }
    if (ok && function->implementation == IMPL_SOURCE) {
        ok = visit_block(source, function, &active, &function->body, function->result_kind, 0);
        if (ok && function->result_kind == TYPE_UNKNOWN)
            ok = finish_result(source, function, &active);
    }
    Token first = {0};
    if (active.results.root) first = active.results.positions[active.results.root].first;
    free_inference(&active.results);
    free(active.indices);
    if (!ok || function->implementation != IMPL_SOURCE) return ok;

    // Explicit returns and the final expression were checked in visit_block.
    if (function->result_kind != TYPE_UNIT &&
        block_result(&function->body) == NULL &&
        block_flow(function, &function->body) == FLOW_VALUE) {
        Token at = type_location(&compilation->program.types, function->return_type,
                                 function->name);
        fprintf(stderr, "%s:%zu:%zu: error: function can finish without returning '",
                source->path, at.line, at.column);
        write_checked_type(stderr, compilation, function->result_kind);
        fputs("'\n", stderr);
        if (active.results.root)
            name_location(&compilation->sources, first,
                          "note: result type inferred here\n");
        return false;
    }
    return ok;
}

static bool check_anonymous_function(const Function *parent, const ActiveBindings *active,
                                     Expression *node, const Signature *expected) {
    Compilation *c = active->compilation;
    Function *child = &c->program.functions[node->function_index];
    if (is_template(parent)) {
        if (!begin_abstract_check(child, parent->type_scope)) return false;
    } else if (parent->type_scope.arguments) {
        child = queue_instance(c, node->function_index, node->token,
                               parent->type_scope, &node->function_index);
        if (!child) return false;
    }
    if (!check_signature(c, child, expected)) return false;

    ScopeLink link = {
        .bindings = &parent->bindings,
        .active = active,
        .outer = active->outer,
    };
    bool infer = child->result_kind == TYPE_UNKNOWN;
    if (infer && !check_function(c, child, &link)) return false;
    if (child->abi == ABI_C && !check_c_signature(c, child)) return false;
    if (!record_signature(c, child)) return false;
    if (!infer && !check_function(c, child, &link)) return false;
    node->type = child->signature_id;
    return true;
}

// A request can append further requests. Keep the cursor and the stable
// body pointer across a check, never a pointer into the growable queue.
static bool complete_instances(Compilation *c) {
    Program *p = &c->program;
    size_t next = 0, defaults = 0;
    while (next < p->instance_count || defaults < c->types.default_count) {
        if (next == p->instance_count) {
            TypeId id = c->types.default_owners[defaults++];
            if (!check_default_instance(c, id)) return false;
            continue;
        }
        size_t i = next++;
        Function *body = p->instances[i].body;
        if (body->intrinsic_kind == INTRINSIC_EQUAL) continue; // No source body.
        if (body->is_anonymous) continue; // Already checked in its enclosing scope.
        p->checking_instance = i + 1;
        bool ok = (!body->requirement || check_function(c, body->requirement, NULL)) &&
                  check_function(c, body, NULL);
        if (!ok) trace_requests(c);
        p->checking_instance = 0;
        if (!ok) return false;
    }
    // No visitor is active. Append in reservation order so each provisional
    // function index is exactly the index that lowering will see.
    for (size_t i = 0; i < p->instance_count; i++) {
        if (!append_function(p, p->instances[i].body)) return false;
    }
    free_instances(p);
    return true;
}

// Syntax tree printer ========================================================
//
// The same traversal serves show ast and show typed. Only the latter has
// resolved bindings and the results of required calculations.

static void print_indent(int depth) {
    for (int i = 0; i < depth; i++) {
        fputs("  ", stdout);
    }
}

static void print_spelling(const Source *source, Token token) {
    fwrite(&source->bytes[token.start], 1, token.length, stdout);
}

static void print_external_ava(const Source *source, const Function *fn) {
    fputs(" (Ava module ", stdout);
    print_spelling(source, fn->external_module);
    fputs(", function ", stdout);
    print_spelling(source, fn->external_name);
    putchar(')');
}

static void print_type_arguments(const Compilation *c, const Function *fn) {
    TypeScope scope = fn->type_scope;
    if (!scope.arguments || fn->is_anonymous || fn->owner_count == scope.count) return;
    putchar('[');
    for (size_t i = fn->owner_count; i < scope.count; i++) {
        if (i != fn->owner_count) fputs(", ", stdout);
        write_checked_type(stdout, c, scope.arguments[i]);
    }
    putchar(']');
}

static void print_scope_calls(const Compilation *compilation, const Function *caller) {
    if (is_template(caller)) return; // Only concrete calls have an executable target.
    const Expressions *expressions = &caller->expressions;
    for (size_t j = 0; j < expressions->count; j++) {
        const Expression *call = &expressions->nodes[j];
        if (call->layout_type) continue; // No executable call.
        if (call->kind != EXPR_CALL && !call->calls_equality) continue;
        Token at = call->token;
        const Source *file = &compilation->sources.items[at.source_id];
        printf("module %zu  %zu:%zu  ", caller->module_id, at.line, at.column);
        if (call->is_indirect) {
            if (at.kind == TOKEN_LEFT_PAREN) fputs("<expression>", stdout);
            else print_spelling(file, at);
            fputs(" -> indirect ", stdout);
            write_checked_type(stdout, compilation, expressions->nodes[call->callee_index].type);
            putchar('\n');
            continue;
        }
        print_spelling(file, at);
        printf(" -> function %zu", call->function_index);
        const Function *callee = &compilation->program.functions[call->function_index];
        if (callee->type_scope.arguments) {
            putchar(' ');
            if (callee->owner_count) {
                write_checked_type(stdout, compilation, callee->receiver_type);
                putchar('.');
            }
            print_spelling(&compilation->sources.items[callee->name.source_id], callee->name);
            print_type_arguments(compilation, callee);
        }
        if (is_external_c(callee)) {
            fputs(" (C symbol ", stdout);
            print_spelling(&compilation->sources.items[callee->name.source_id], callee->name);
            putchar(')');
        } else if (is_external_ava(callee)) {
            print_external_ava(&compilation->sources.items[callee->name.source_id], callee);
        }
        putchar('\n');
    }
}

// Include calls in defaults and module initialisers before evaluation.
static void print_calls(const Compilation *compilation) {
    const Program *program = &compilation->program;
    for (size_t i = 0; i < program->count; i++) {
        print_scope_calls(compilation, &program->functions[i]);
    }
    for (size_t i = 0; i < program->constant_count; i++) {
        print_scope_calls(compilation, &program->constants[i].scope);
    }
    for (size_t i = 0; i < program->structure_count; i++) {
        print_scope_calls(compilation, &program->structures[i].defaults);
    }
}

// Use the declaring type in listings even when the client uses an alias.
static const Token *owner_name(const Program *program, const Function *scope) {
    if (!scope->impl_id || scope->is_anonymous) return NULL;
    const ImplBlock *block = &program->impls[scope->impl_id - 1];
    if (block->owner->kind == NAME_PRIMITIVE)
        return &type_node(&program->types, block->target)->first;
    return &program->structures[block->owner->target].name;
}

static void print_owner(const Compilation *c, const Function *scope) {
    const Token *name = owner_name(&c->program, scope);
    if (!name) return;
    if (scope->receiver_type && (scope->owner_count || scope->derived ||
                                 c->program.impls[scope->impl_id - 1].closed)) {
        write_checked_type(stdout, c, scope->receiver_type);
        putchar('.');
        return;
    }
    print_spelling(&c->sources.items[name->source_id], *name);
    putchar('.');
}

static void print_type_members(const Sources *sources, const TypeMembers *members) {
    for (size_t i = 0; i < members->count; i++) {
        const ModuleName *entry = &members->items[i];
        fputs(entry->is_public ? "  pub " : "  ", stdout);
        print_spelling(&sources->items[entry->name.source_id], entry->name);
        printf(" -> %s %zu\n", module_name_kinds[entry->kind], entry->target);
    }
}

static void print_module_names(const Compilation *compilation) {
    if (compilation->has_core) printf("automatic core: module %zu\n", compilation->core_id);
    const Sources *sources = &compilation->sources;
    const Modules *modules = &compilation->modules;
    for (size_t i = 0; i < modules->count; i++) {
        const Module *module = &modules->items[i];
        printf("module %zu\n", i);
        for (size_t j = 0; j < module->name_count; j++) {
            const ModuleName *entry = &module->names[j];
            fputs(entry->is_public ? "  pub " : "  ", stdout);
            print_spelling(&sources->items[entry->name.source_id], entry->name);
            const char *kind = module_name_kinds[entry->kind];
            printf(" -> %s %zu\n", kind, entry->target);
        }
    }
    const Program *program = &compilation->program;
    for (size_t i = 0; i < program->impl_count; i++) {
        const ImplBlock *block = &program->impls[i];
        if (!block->trait) continue;
        Token name = block->trait->name;
        printf("module %zu  impl ", block->module_id);
        print_spelling(&sources->items[name.source_id], name);
        fputs(" for ", stdout);
        write_checked_type(stdout, compilation, owner_type(compilation, block->owner));
        putchar('\n');
    }
    for (size_t i = 0; i < compilation->program.structure_count; i++) {
        const Structure *decl = &compilation->program.structures[i];
        if (!decl->members.count) continue;
        printf("impl [%zu] ", i);
        print_spelling(&sources->items[decl->name.source_id], decl->name);
        putchar('\n');
        print_type_members(sources, &decl->members);
    }
    for (TypeId type = 1; type < FIRST_DYNAMIC; type++) {
        const TypeMembers *members = &compilation->primitives[type].members;
        if (!members->count) continue;
        printf("impl %s\n", type_names[type]);
        print_type_members(sources, members);
    }
}

static void print_parameters(const Compilation *c, const Function *function,
                             size_t first, size_t end) {
    const Source *source = &c->sources.items[function->name.source_id];
    putchar('(');
    for (size_t j = first; j < end; j++) {
        const Parameter *parameter = &function->parameters[j];
        if (j != first) fputs(", ", stdout);
        if (parameter->is_mutable) fputs("var ", stdout);
        print_spelling(source, parameter->name);
        fputs(": ", stdout);
        write_checked_type(stdout, c, parameter->type_kind);
        if (call_header(function)->parameters[j].has_default) fputs(" = ...", stdout);
    }
    if (first == 0 && function->ellipsis.kind == TOKEN_ELLIPSIS) fputs(", ...", stdout);
    putchar(')');
}

// Print each aggregate once. Following a nested path adds relative offsets.
static void print_layouts(const Compilation *c) {
    printf("target %s (bytes)\n", c->target->name);
    for (size_t i = 0; i < c->types.count; i++) {
        const TypeEntry *entry = &c->types.entries[i];
        if (!needs_layout(&c->types, entry)) continue;
        TypeId id = FIRST_DYNAMIC + (TypeId)i;
        const Structure *decl = structure_for(c, id);
        const AggregateType *shape = aggregate_for(&c->types, id);
        const ObjectLayout *layout = &entry->layout;
        if (decl) {
            if (c->modules.count > 1) printf("module %zu ", decl->module_id);
            fputs("struct ", stdout);
        } else {
            fputs("tuple ", stdout);
        }
        write_checked_type(stdout, c, id);
        printf("  size %" PRIu64 "  align %" PRIu64 "\n", layout->size, layout->alignment);
        for (size_t j = 0; j < shape->count; j++) {
            printf("  +%" PRIu64 "  ", layout->offsets[j]);
            if (decl) {
                Token name = decl->fields[j].name;
                print_spelling(&c->sources.items[name.source_id], name);
            } else {
                printf("%zu", j);
            }
            fputs(": ", stdout);
            write_checked_type(stdout, c, shape->elements[j]);
            putchar('\n');
        }
    }
}

static void print_signatures(const Compilation *compilation) {
    const Program *program = &compilation->program;
    // An empty automatic core alone should not label a single file "module 0".
    const Modules *modules = &compilation->modules;
    bool show_modules = modules->items[0].count != 0;
    for (size_t i = 1; i < modules->count; i++) {
        if (modules->items[i].name_count) show_modules = true;
    }

    for (size_t i = 0; i < program->structure_count; i++) {
        const Structure *decl = &program->structures[i];
        const Source *source = &compilation->sources.items[decl->name.source_id];
        if (show_modules) printf("module %zu ", decl->module_id);
        if (decl->is_public) fputs("pub ", stdout);
        printf("struct [%zu] ", i);
        print_spelling(source, decl->name);
        printf(" (type %u)\n", decl->id);
        for (size_t j = 0; j < decl->field_count; j++) {
            const Field *field = &decl->fields[j];
            fputs(field->is_public ? "  pub " : "  ", stdout);
            print_spelling(source, field->name);
            fputs(": ", stdout);
            write_checked_type(stdout, compilation, field->type_kind);
            if (field->has_default) fputs(" = ...", stdout);
            putchar('\n');
        }
    }
    for (size_t i = 0; i < program->count; i++) {
        const Function *function = &program->functions[i];
        if (function->is_anonymous) continue;
        const Source *source = &compilation->sources.items[function->name.source_id];
        printf("[%zu] ", i);
        if (show_modules) {
            printf("module %zu ", function->module_id);
        }
        if (function->is_public) fputs("pub ", stdout);
        if (function->is_unsafe) fputs("unsafe ", stdout);
        if (function->abi == ABI_C) {
            if (function->implementation == IMPL_EXTERNAL) fputs("extern ", stdout);
            else if (function->requests_c_export) fputs("export ", stdout);
            else fputs("abi ", stdout);
            print_spelling(source, function->abi_name);
            putchar(' ');
        } else if (function->derived) {
            fputs("derived ", stdout);
        } else if (function->implementation == IMPL_INTRINSIC) {
            fputs("builtin ", stdout);
            print_spelling(source, function->intrinsic_name);
            putchar(' ');
        }
        fputs("fn ", stdout);
        print_owner(compilation, function);
        print_spelling(source, function->name);
        size_t split = function->ordinary_parameter_count;
        if (is_layout_query(function->intrinsic_kind)) {
            putchar('[');
            print_spelling(source, function->type_parameters[0].name);
            putchar(']');
        }
        if (function->takes_path) fputs("(.path)", stdout);
        else print_parameters(compilation, function, 0, split);
        fputs(" -> ", stdout);
        write_result_type(stdout, compilation, function->result_kind,
                          split < function->parameter_count);
        if (split < function->parameter_count) {
            fputs(" with ", stdout);
            print_parameters(compilation, function, split, function->parameter_count);
        }
        if (is_external_ava(function)) print_external_ava(source, function);
        putchar('\n');
    }
}

static void print_named_type(const Source *source, const TypeNodes *types,
                             int depth, const char *label, TypeSyntaxIndex type) {
    print_indent(depth);
    printf("%s ", label);
    write_type(stdout, source, types, type);
    putchar('\n');
}

static void print_named_token(const Source *source, int depth, const char *label,
                              Token token) {
    print_indent(depth);
    printf("%s ", label);
    print_spelling(source, token);
    putchar('\n');
}

// The index identifies the function. The token identifies its spelling.
static void print_ir_name(const Compilation *c, size_t index, Token name) {
    const Sources *sources = &c->sources;
    // The parser kept the fn token in place of an anonymous function's name.
    if (name.kind == TOKEN_FN) {
        printf("lambda.%zu", index);
        return;
    }
    // Two bodies can now have the same receiver and method name.
    bool qualify = sources->count > 1;
    const Function *fn = &c->program.functions[index];
    if (!qualify && fn->impl_id) {
        const ImplBlock *block = &c->program.impls[fn->impl_id - 1];
        for (size_t j = 0; j < c->program.count; j++) {
            const Function *other = &c->program.functions[j];
            if (j == index || !other->impl_id || !same_spelling(sources, name, other->name))
                continue;
            const ImplBlock *peer = &c->program.impls[other->impl_id - 1];
            if (owner_type(c, peer->owner) == owner_type(c, block->owner)) qualify = true;
        }
    }
    if (qualify) printf("f%zu.", index);
    print_owner(c, &c->program.functions[index]);
    print_spelling(&sources->items[name.source_id], name);
    print_type_arguments(c, &c->program.functions[index]);
}

// A projected aggregate borrows the components of the whole saved value.
static Value saved_part(const TypeTable *types, const Value *components,
                        TypeId type, size_t first) {
    if (type == TYPE_UNIT) return (Value){.type = TYPE_UNIT};
    if (aggregate_for(types, type)) return (Value){.type = type, .first = first};
    return components[first];
}

static Value saved_element(const TypeTable *types, const Value *components,
                           Value base, const AggregateType *shape, size_t index) {
    return saved_part(types, components, shape->elements[index],
                      base.first + shape->ranges[index].first);
}

static Value saved_binding(const TypeTable *types, const SavedValue *saved,
                           const Binding *binding) {
    if (!aggregate_for(types, saved->value.type)) return saved->value;
    return saved_part(types, saved->components, binding->type, binding->first);
}

static void print_checked_value(const Compilation *c, Value value, const Value *components) {
    const AggregateType *shape = aggregate_for(&c->types, value.type);
    if (shape) {
        const Structure *decl = structure_for(c, value.type);
        if (decl) {
            write_checked_type(stdout, c, value.type);
            fputs(shape->count ? " { " : " {", stdout);
        } else {
            putchar('(');
        }
        for (size_t i = 0; i < shape->count; i++) {
            if (i) fputs(", ", stdout);
            if (decl) {
                Token name = decl->fields[i].name;
                print_spelling(&c->sources.items[name.source_id], name);
                fputs(" = ", stdout);
            }
            Value item = saved_element(&c->types, components, value, shape, i);
            print_checked_value(c, item, components);
        }
        if (decl) fputs(shape->count ? " }" : "}", stdout);
        else fputs(shape->count == 1 ? ",)" : ")", stdout);
    } else if (signature_for(&c->types, value.type)) {
        putchar('@');
        print_ir_name(c, value.bits, c->program.functions[value.bits].name);
    } else if (value.type < FIRST_DYNAMIC) {
        print_value(value);
    } else {
        fputs("<unsupported value>", stdout);
    }
}

typedef struct {
    const Source *source;
    const Function *function;
    const Compilation *checked; // NULL for the syntax tree before checking.
    const Program *program;
    const struct IrProgram *evaluation;
    const struct IrProgram *runtime;
    const SavedValue *constants;
} TreePrinter;

static void print_function(const TreePrinter *parent, size_t index, int depth);

static void print_statements(const TreePrinter *printer, const Block *block, int depth);

static void print_expression(const TreePrinter *printer, size_t index, int depth) {
    const Expression *node = &printer->function->expressions.nodes[index];
    if (node->kind == EXPR_LEAF && node->token.kind == TOKEN_DOT) {
        print_indent(depth);
        fputs("field path .", stdout);
        write_type(stdout, printer->source, &printer->program->types, node->target_type);
        putchar('\n');
        return;
    }
    const char *label;
    const Token *spelling = &node->token;

    switch (node->kind) {
    case EXPR_ANONYMOUS_FUNCTION:
        print_function(printer, node->function_index, depth);
        return;
    case EXPR_TUPLE:
        label = "tuple";
        spelling = NULL;
        break;
    case EXPR_PROJECT:
        label = "project";
        break;
    case EXPR_MEMBER:
        label = "member";
        break;
    case EXPR_STRUCT:
        label = "structure literal";
        spelling = NULL;
        break;
    case EXPR_CALL:
        label = node->is_indirect ? "indirect call" : "call";
        if (!printer->checked || node->is_indirect) spelling = NULL;
        break;
    case EXPR_IF:
        label = "if";
        spelling = NULL;
        break;
    case EXPR_BLOCK:
        if (node->block.is_unsafe) label = "unsafe block";
        else if (node->block.provider_count) label = "with block";
        else label = "block";
        spelling = NULL;
        break;
    case EXPR_UNARY:
        label = "unary";
        break;
    case EXPR_BINARY:
        label = "binary";
        break;
    case EXPR_CAST:
        label = "cast to";
        spelling = NULL;
        break;
    case EXPR_UNIT:
        label = "unit";
        spelling = NULL;
        break;
    case EXPR_LEAF:
        if (node->token.kind == TOKEN_IDENTIFIER) {
            label = "name";
        } else if (node->token.kind == TOKEN_INTEGER) {
            label = "integer";
        } else {
            label = "boolean";
        }
        break;
    default:
        return;
    }

    print_indent(depth);
    fputs(label, stdout);
    if (node->kind == EXPR_CAST) {
        putchar(' ');
        write_type(stdout, printer->source, &printer->program->types, node->target_type);
    } else if (spelling != NULL) {
        putchar(' ');
        print_spelling(printer->source, *spelling);
    }
    if (printer->checked) {
        if (node->layout_type) {
            fputs(" [layout ", stdout);
            write_checked_type(stdout, printer->checked, node->layout_type);
            if (node->has_magnitude) printf(" = %" PRIu64, node->magnitude);
            else fputs(" pending", stdout);
            putchar(']');
        } else if (node->bound_trait) {
            Token name = node->bound_trait->name;
            fputs(" [bound ", stdout);
            print_spelling(&printer->checked->sources.items[name.source_id], name);
            putchar(']');
        } else if (node->calls_equality || node->is_function_ref ||
                   (node->kind == EXPR_CALL && !node->is_indirect)) {
            printf(" [function %zu]", node->function_index);
        } else if (node->kind == EXPR_PROJECT && node->token.kind == TOKEN_IDENTIFIER) {
            printf(" [field %zu]", node->position);
        } else if (node->is_module_constant) {
            printf(" [module constant %zu]", node->constant_index);
        } else if (node->kind == EXPR_LEAF && node->token.kind == TOKEN_IDENTIFIER) {
            printf(" [binding %zu]", node->binding_index);
        }
        ValueFlow flow = expression_flow(printer->function, index);
        if (flow == FLOW_EXITS) {
            fputs(" [exits]", stdout);
        } else if (node->type != TYPE_UNKNOWN) {
            fputs(" : ", stdout);
            write_checked_type(stdout, printer->checked, node->type);
        } else {
            fputs(" [type unknown]", stdout);
        }
    }
    putchar('\n');

    for (size_t i = 0; i < node->type_argument_count; i++) {
        const TypeArgument *arg = &node->type_arguments[i];
        print_indent(depth + 1);
        fputs("type argument ", stdout);
        if (arg->label.length) {
            print_spelling(printer->source, arg->label);
            fputs(" = ", stdout);
        }
        write_type(stdout, printer->source, &printer->program->types, arg->type);
        putchar('\n');
    }

    switch (node->kind) {
    case EXPR_TUPLE:
        for (size_t i = 0; i < node->tuple.count; i++)
            print_expression(printer, node->tuple.elements[i], depth + 1);
        break;
    case EXPR_PROJECT:
        print_expression(printer, node->base_index, depth + 1);
        break;
    case EXPR_MEMBER: {
        // A namespace prefix is syntax, not a local binding.
        TreePrinter prefix = *printer;
        prefix.checked = NULL;
        print_expression(&prefix, node->base_index, depth + 1);
        break;
    }
    case EXPR_STRUCT: {
        // The literal head is a type path, even when a local has the same name.
        TreePrinter path = *printer;
        path.checked = NULL;
        if (node->base_index != SIZE_MAX) print_expression(&path, node->base_index, depth + 1);
        for (size_t i = 0; i < node->argument_count; i++) {
            const Argument *field = &node->arguments[i];
            print_indent(depth + 1);
            fputs("field ", stdout);
            print_spelling(printer->source, field->label);
            if (printer->checked) printf(" [field %zu]", field->parameter_index);
            putchar('\n');
            print_expression(printer, field->value_index, depth + 2);
        }
        break;
    }
    case EXPR_CALL:
        if (printer->checked && node->has_receiver) {
            print_indent(depth + 1);
            fputs("receiver [parameter 0]\n", stdout);
            print_expression(printer, node->base_index, depth + 2);
        }
        // A direct call already identifies its declaration in the typed view.
        if (!printer->checked || node->is_indirect) {
            print_expression(printer, node->callee_index, depth + 1);
        }
        for (size_t i = 0; i < node->argument_count; i++) {
            const Argument *argument = &node->arguments[i];
            print_indent(depth + 1);
            if (i >= node->ordinary_argument_count) fputs("contextual ", stdout);
            fputs("argument", stdout);
            if (argument->named) {
                putchar(' ');
                print_spelling(printer->source, argument->label);
            }
            if (printer->checked && !node->layout_type) {
                if (argument->parameter_index != SIZE_MAX) {
                    printf(" [parameter %zu]", argument->parameter_index);
                } else if (argument->word_type != TYPE_UNKNOWN) {
                    printf(" [word %s]", type_names[argument->word_type]);
                } else {
                    fputs(" [exits]", stdout);
                }
            }
            putchar('\n');
            print_expression(printer, argument->value_index, depth + 2);
        }
        if (printer->checked) {
            for (size_t i = 0; i < node->forwarded_count; i++) {
                ForwardedArgument pair = node->forwarded[i];
                print_indent(depth + 1);
                printf("forward [binding %zu] -> [parameter %zu]\n",
                       pair.binding_index, pair.parameter_index);
            }
        }
        break;
    case EXPR_IF:
        print_expression(printer, node->condition_index, depth + 1);
        print_expression(printer, node->then_index, depth + 1);
        if (node->has_else) {
            print_indent(depth + 1);
            puts("else");
            print_expression(printer, node->else_index, depth + 2);
        }
        break;
    case EXPR_BLOCK:
        print_statements(printer, &node->block, depth + 1);
        break;
    case EXPR_UNARY:
    case EXPR_CAST:
        print_expression(printer, node->operand, depth + 1);
        break;
    case EXPR_BINARY:
        print_expression(printer, node->left, depth + 1);
        print_expression(printer, node->right, depth + 1);
        break;
    case EXPR_ANONYMOUS_FUNCTION:
    case EXPR_UNIT:
    case EXPR_LEAF:
        break;
    }
}

static void print_binding(const TreePrinter *printer, Token name, size_t index) {
    print_spelling(printer->source, name);
    if (!printer->checked) return;
    const Binding *binding = &printer->function->bindings.items[index];
    printf(" [binding %zu]", index);
    if (binding->type != TYPE_UNKNOWN) {
        fputs(" : ", stdout);
        write_checked_type(stdout, printer->checked, binding->type);
    } else {
        fputs(" [type unknown]", stdout);
    }
    if (!printer->evaluation || binding->keyword.kind != TOKEN_CONST) return;
    if (!binding->calculation) {
        fputs(" [evaluated with enclosing initialiser]", stdout);
    } else if (!printer->constants) {
        fputs(" [evaluated per visit]", stdout);
    } else {
        fputs(" = ", stdout);
        const SavedValue *saved = &printer->constants[binding->calculation - 1];
        Value value = saved_binding(&printer->checked->types, saved, binding);
        print_checked_value(printer->checked, value, saved->components);
    }
}

static void print_pattern(const TreePrinter *printer, size_t index) {
    const Expression *node = &printer->function->expressions.nodes[index];
    if (is_discard(printer->source, node)) {
        putchar('_');
    } else if (node->kind == EXPR_LEAF) {
        print_binding(printer, node->token, node->binding_index);
    } else {
        putchar('(');
        for (size_t i = 0; i < node->tuple.count; i++) {
            if (i) fputs(", ", stdout);
            print_pattern(printer, node->tuple.elements[i]);
        }
        if (node->tuple.count == 1) putchar(',');
        putchar(')');
    }
}

static void print_statement(const TreePrinter *printer, const Statement *statement,
                            int depth) {
    const Source *source = printer->source;
    switch (statement->kind) {
    case STMT_BREAK:
    case STMT_CONTINUE:
        print_indent(depth);
        print_spelling(source, statement->keyword);
        putchar('\n');
        return;
    case STMT_EXPRESSION:
        print_indent(depth);
        puts("expression");
        break;
    case STMT_WHILE:
        print_indent(depth);
        puts("while");
        print_expression(printer, statement->condition_index, depth + 1);
        print_expression(printer, statement->body_index, depth + 1);
        return;
    case STMT_ASSIGNMENT:
        print_named_token(source, depth, "assignment", statement->assignment_operator);
        if (statement->has_pattern) {
            print_indent(depth + 1);
            print_pattern(printer, statement->target_index);
            putchar('\n');
        } else {
            print_expression(printer, statement->target_index, depth + 1);
        }
        break;
    case STMT_RETURN:
        print_indent(depth);
        puts("return");
        break;
    case STMT_DISCARD:
        print_indent(depth);
        puts("discard");
        break;
    case STMT_RESULT:
        print_indent(depth);
        puts("result");
        break;
    case STMT_DECLARATION:
        print_indent(depth);
        if (statement->is_contextual) fputs("provider ", stdout);
        print_spelling(source, statement->keyword);
        putchar(' ');
        if (statement->has_pattern) print_pattern(printer, statement->target_index);
        else print_binding(printer, statement->name, statement->binding_index);
        putchar('\n');
        if (!printer->checked && statement->has_type) {
            print_named_type(source, &printer->program->types, depth + 1, "type", statement->type);
        }
        break;
    }
    print_expression(printer, statement->value_index, depth + 1);
}

static void print_statements(const TreePrinter *printer, const Block *block, int depth) {
    for (size_t i = 0; i < block->count; i++) {
        print_statement(printer, &block->statements[i], depth);
    }
}

// Typed Ava IR ===============================================================
//
// Instructions refer to computed values by number. Loads and stores refer
// to separate slots for mutable bindings. Tokens locate errors in the source.

typedef enum {
    IR_UNSUPPORTED,
    IR_UNAVAILABLE,
    IR_PARAM,
    IR_FUNCTION_REF,
    IR_CALL,
    IR_CALL_INDIRECT,
    IR_LINUX_SYSCALL,
    IR_DEFAULT,
    IR_FIELD_DEFAULT,
    IR_MODULE_CONST,
    IR_AGGREGATE,
    IR_PROJECT,
    IR_CONST,
    IR_LOAD,
    IR_STORE,
    IR_NEG,
    IR_NOT,
    IR_CAST,
    IR_ADD,
    IR_SUB,
    IR_MUL,
    IR_DIV,
    IR_REM,
    IR_BIT_NOT,
    IR_POP_COUNT,
    IR_BIT_AND,
    IR_BIT_OR,
    IR_BIT_XOR,
    IR_SHL,
    IR_SHR,
    IR_EQ,
    IR_NE,
    IR_LT,
    IR_LE,
    IR_GT,
    IR_GE,
    IR_BLOCK,
    IR_BRANCH,
    IR_JUMP,
    IR_RETURN
} IrOpcode;

// calloc leaves each argument missing until we explicitly supply it.
typedef enum {
    IR_ARGUMENT_MISSING = 0,
    IR_ARGUMENT_VALUE,
    IR_ARGUMENT_UNIT
} IrArgumentKind;

typedef struct {
    IrArgumentKind kind;
    size_t index; // Only IR_ARGUMENT_VALUE names a numbered value.
} IrArgument;

static IrArgument value_argument(size_t index) {
    return (IrArgument){.kind = IR_ARGUMENT_VALUE, .index = index};
}

typedef struct {
    size_t slot;
    size_t depth; // The empty path selects the whole local.
    size_t *fields; // Owned by this instruction.
    ComponentRange selection; // Relative to the local. Used only for a field.
} IrLocation;

typedef struct {
    IrOpcode opcode;
    TypeId callee_type; // IR_CALL_INDIRECT expects this signature in operand.
    union {
        size_t function_index;  // Reference, direct call or parameter default.
        size_t structure_index; // IR_FIELD_DEFAULT, paired with position.
    };
    IrArgument *arguments; // Owned by a call, system call or aggregate constructor.
    size_t argument_count;
    size_t position; // Child position for a projection or a field default.
    size_t parameter_index;
    size_t constant_index;
    TypeId type;
    size_t result;
    uint64_t literal;
    IrLocation location;
    size_t operand;
    size_t left;
    size_t right;
    size_t target;
    size_t otherwise;
    Token token;
} IrInstruction;

// Zero is a real value number. Use this only for an absent IR field.
static const size_t IR_NO_VALUE = SIZE_MAX;

typedef struct {
    const struct IrProgram *owner;
    struct IrCalculation *defaults; // Owned only by evaluation bodies.
    const Token *associated_owner; // Qualify diagnostic names without changing the ABI.
    const Token *default_name; // Borrow the parameter or field name.
    size_t default_index; // Expression in the declaring scope.
    bool field_default;
    const Statement *module_constant;   // Borrow the checked declaration.
    SavedValue *constants; // One owned result per scheduled initialiser.
    size_t constant_count;
    // Borrow the signature while the checked syntax tree is alive.
    TypeId signature_id;
    Token name;
    const Function *external_ava; // Borrowed declaration for provider diagnostics.
    ImplementationKind implementation;
    FunctionAbi abi;
    bool is_c_export; // Selected by the root module for this compilation.
    bool is_ava_export; // Several public names can share this body.
    IntrinsicKind intrinsic_kind;
    const Parameter *parameters;
    size_t parameter_count;
    TypeId result_kind;
    const Statement *initialiser; // Local declaration or import condition.
    IrInstruction *instructions;
    size_t count;
    size_t capacity;
    size_t value_count;
    TypeId *local_types;
    size_t local_count;
} IrFunction;

static BodyPlan body_plan(const IrFunction *fn) {
    return implementation_plan(fn->implementation, fn->intrinsic_kind);
}

typedef struct IrProgram {
    const Sources *sources; // Borrowed for checking source locations.
    const TypeTable *types; // The checker's table outlives both IR programs.
    IrFunction *functions;
    size_t function_count;
    size_t main_index;
    // Indexed by the checker's module constant index, only in evaluation IR.
    struct IrCalculation *module_constants;
    size_t module_constant_count;
    // Evaluation only. Each allocated row follows declaration order.
    struct IrCalculation **field_defaults;
} IrProgram;

static size_t default_rows(const TypeTable *types) {
    return types->structure_count + types->default_count;
}

static const TypeEntry *default_owner(const TypeTable *types, size_t row) {
    if (row < types->structure_count) return NULL;
    return type_entry(types, types->default_owners[row - types->structure_count]);
}

static const AggregateType *default_shape(const TypeTable *types, size_t row) {
    const TypeEntry *owner = default_owner(types, row);
    return owner ? owner->application : &types->structure_shapes[row];
}

static const Signature *ir_signature(const IrProgram *ir, TypeId id) {
    if (!ir || !ir->types) return NULL;
    return signature_for(ir->types, id);
}

static const AggregateType *ir_aggregate(const IrProgram *ir, TypeId id) {
    return ir ? aggregate_for(ir->types, id) : NULL;
}

static const AggregateType *ir_tuple(const IrProgram *ir, TypeId id) {
    return ir ? tuple_for(ir->types, id) : NULL;
}

// Follow the path from its declared root, ignoring the cached range.
// Each child starts relative to its parent. A whole local needs no cache.
static TypeId selected_type(const IrFunction *body, IrLocation loc, ComponentRange *range) {
    if (loc.slot >= body->local_count) return TYPE_UNKNOWN;
    if (loc.depth == 0 && loc.fields) return TYPE_UNKNOWN;
    if (loc.depth != 0 && !loc.fields) return TYPE_UNKNOWN;

    TypeId type = body->local_types[loc.slot];
    *range = (ComponentRange){0};
    for (size_t i = 0; i < loc.depth; i++) {
        const AggregateType *shape = ir_aggregate(body->owner, type);
        size_t field = loc.fields[i];
        if (!shape || field >= shape->count) return TYPE_UNKNOWN;
        ComponentRange child = shape->ranges[field];
        range->first += child.first;
        range->count = child.count;
        type = shape->elements[field];
    }
    return type;
}

typedef enum {
    CALC_UNEVALUATED,
    CALC_EVALUATING,
    CALC_EVALUATED
} CalculationState;

typedef struct IrCalculation {
    CalculationState state;
    IrFunction calculation;
    SavedValue saved;
} IrCalculation;

// Print a literal at its use, switching to its own expression and binding indices.
// An instance keeps the declaration's tokens. Print the substituted
// types beside its checked body so T is never mistaken for a local name.
static void print_function_type(const TreePrinter *printer, int depth, const char *label,
                                TypeSyntaxIndex syntax, TypeId checked) {
    if (printer->function->intrinsic_kind == INTRINSIC_EQUAL ||
        printer->function->type_scope.arguments ||
        (printer->checked && printer->function->is_requirement)) {
        print_indent(depth);
        printf("%s ", label);
        write_checked_type(stdout, printer->checked, checked);
        putchar('\n');
    } else if (syntax != NO_TYPE_SYNTAX) {
        print_named_type(printer->source, &printer->program->types, depth, label, syntax);
    }
}

static void print_header(TreePrinter printer, int depth, const IrCalculation *defaults) {
    const Function *function = printer.function;
    const Source *source = printer.source;
    for (size_t i = 0; i < function->parameter_count; i++) {
        const Parameter *parameter = &function->parameters[i];
        const char *label = parameter->is_mutable ? "var parameter" : "parameter";
        if (i >= function->ordinary_parameter_count) {
            label = parameter->is_mutable ? "contextual var parameter" : "contextual parameter";
        }
        print_named_token(source, depth + 1, label, parameter->name);
        print_function_type(&printer, depth + 2, "type", parameter->type, parameter->type_kind);
        const Parameter *input = &call_header(function)->parameters[i];
        if (input->has_default && (printer.checked || !function->requirement)) {
            print_indent(depth + 2);
            if (printer.checked && function->is_requirement) {
                puts("default (resolved per implementation)");
                continue;
            }
            if (defaults) {
                fputs("default = ", stdout);
                const SavedValue *saved = &defaults[i].saved;
                print_checked_value(printer.checked, saved->value, saved->components);
                putchar('\n');
            } else {
                puts("default");
            }
            if (!function->requirement)
                print_expression(&printer, parameter->default_index, depth + 3);
        }
    }
    if (function->ellipsis.kind == TOKEN_ELLIPSIS) {
        print_named_token(source, depth + 1, "variadic tail", function->ellipsis);
    }
    print_function_type(&printer, depth + 1, "return type", function->return_type,
                        function->result_kind);
}

static void print_type_parameters(const Source *source, const TypeNodes *types,
                                  size_t depth, const TypeParameter *parameters, size_t count) {
    for (size_t i = 0; i < count; i++) {
        const TypeParameter *parameter = &parameters[i];
        print_named_token(source, depth + 1, "type parameter", parameter->name);
        for (size_t j = 0; j < parameter->bound_count; j++)
            print_named_type(source, types, depth + 2, "bound", parameter->bounds[j].path);
        if (parameter->default_type != NO_TYPE_SYNTAX)
            print_named_type(source, types, depth + 2, "default type", parameter->default_type);
    }
}

static void print_function(const TreePrinter *parent, size_t index, int depth) {
    TreePrinter printer = *parent;
    const Function *function = &printer.program->functions[index];
    printer.function = function;
    if (is_template(function)) {
        printer.runtime = printer.evaluation = NULL;
        printer.constants = NULL;
    }
    if (printer.runtime) printer.constants = printer.runtime->functions[index].constants;
    const Source *source = printer.source;
    const TypeNodes *types = &printer.program->types;

    if (function->is_anonymous) {
        print_indent(depth);
        if (function->is_unsafe) fputs("unsafe ", stdout);
        if (function->abi == ABI_C) fputs("abi \"c\" ", stdout);
        printf("anonymous function [%zu]", index);
        if (printer.checked) {
            fputs(" : ", stdout);
            write_checked_type(stdout, printer.checked, function->signature_id);
        }
        putchar('\n');
    } else {
        if (function->impl_id) {
            const ImplBlock *block = &printer.program->impls[function->impl_id - 1];
            const Source *owner = block->derive.length
                ? &printer.checked->sources.items[block->derive.source_id] : source;
            if (block->trait_path != NO_TYPE_SYNTAX)
                print_named_type(owner, types, depth, "implements", block->trait_path);
            print_named_type(owner, types, depth, "impl", block->target);
        }
        if (function->type_scope.arguments) {
            print_indent(depth);
            fputs(function->is_unsafe ? "unsafe function " : "function ", stdout);
            print_spelling(source, function->name);
            print_type_arguments(printer.checked, function);
            putchar('\n');
        } else {
            print_named_token(source, depth, function->is_unsafe ? "unsafe function" : "function",
                              function->name);
        }
    }
    print_type_parameters(source, types, depth, function->type_parameters,
                          function->type_parameter_count);
    if (function->takes_path) {
        print_indent(depth + 1);
        puts("field path operand .path");
    }
    print_header(printer, depth, printer.evaluation
                                ? printer.evaluation->functions[index].defaults : NULL);
    if (function->implementation == IMPL_EXTERNAL) {
        print_named_token(source, depth + 1, "extern", function->abi_name);
        if (is_external_ava(function)) {
            print_named_token(source, depth + 1, "module", function->external_module);
            print_named_token(source, depth + 1, "external name", function->external_name);
        }
        return;
    }
    if (function->implementation == IMPL_INTRINSIC) {
        print_named_token(source, depth + 1, function->derived ? "derived" : "builtin",
                          function->intrinsic_name);
        return;
    }
    print_indent(depth + 1);
    puts("block");
    print_statements(&printer, &function->body, depth + 2);
}

static void print_structure(const Compilation *c, const Structure *decl,
                            const IrCalculation *defaults, bool checked) {
    const Source *source = &c->sources.items[decl->name.source_id];
    TreePrinter printer = {.source = source, .program = &c->program,
                           .function = &decl->defaults, .checked = checked ? c : NULL};
    if (decl->derive_impl)
        print_named_type(source, &c->program.types, 0, "@derive",
                         c->program.impls[decl->derive_impl - 1].trait_path);
    print_named_token(source, 0, decl->is_public ? "pub struct" : "struct", decl->name);
    print_type_parameters(source, &c->program.types, 0, decl->type_parameters,
                          decl->type_parameter_count);
    for (size_t i = 0; i < decl->field_count; i++) {
        const Field *field = &decl->fields[i];
        print_named_token(source, 1, field->is_public ? "pub field" : "field", field->name);
        print_named_type(source, &c->program.types, 2, "type", field->type);
        if (field->has_default) {
            print_indent(2);
            if (defaults) {
                const SavedValue *saved = &defaults[i].saved;
                fputs("default = ", stdout);
                print_checked_value(c, saved->value, saved->components);
                putchar('\n');
            } else {
                puts("default");
            }
            print_expression(&printer, field->default_index, 3);
        }
    }
}

static void print_function_trees(const Compilation *c, bool checked,
                                 const IrProgram *evaluation,
                                 const IrProgram *runtime) {
    TreePrinter printer = {
        .program = &c->program, .checked = checked ? c : NULL,
        .evaluation = evaluation, .runtime = runtime,
    };
    for (size_t i = 0; i < c->program.trait_count; i++) {
        const Trait *trait = &c->program.traits[i];
        printer.source = &c->sources.items[trait->name.source_id];
        if (trait->role.length) print_named_token(printer.source, 0, "builtin", trait->role);
        print_named_token(printer.source, 0, trait->is_public ? "pub trait" : "trait", trait->name);
        for (size_t j = 0; j < trait->count; j++) {
            printer.function = &trait->requirements[j];
            const Function *fn = printer.function;
            print_named_token(printer.source, 1, fn->is_unsafe ? "unsafe function" : "function",
                              fn->name);
            print_header(printer, 1, NULL);
        }
    }
    for (size_t i = 0; i < c->program.count; i++) {
        const Function *function = &c->program.functions[i];
        if (function->is_anonymous) continue;
        printer.source = &c->sources.items[function->name.source_id];
        print_function(&printer, i, 0);
    }
}

static void free_ir_function(IrFunction *function) {
    for (size_t i = 0; i < function->count; i++) {
        IrInstruction *instruction = &function->instructions[i];
        if (instruction->opcode == IR_LOAD || instruction->opcode == IR_STORE)
            free(instruction->location.fields);
        if (instruction->opcode == IR_CALL || instruction->opcode == IR_CALL_INDIRECT ||
            instruction->opcode == IR_LINUX_SYSCALL || instruction->opcode == IR_AGGREGATE)
            free(instruction->arguments);
    }
    if (function->defaults) {
        for (size_t i = 0; i < function->parameter_count; i++) {
            free(function->defaults[i].saved.components);
            free_ir_function(&function->defaults[i].calculation);
        }
        free(function->defaults);
    }
    for (size_t i = 0; i < function->constant_count; i++)
        free(function->constants[i].components);
    free(function->constants);
    free(function->local_types);
    free(function->instructions);
}

static void free_ir_program(IrProgram *program) {
    for (size_t i = 0; i < program->function_count; i++) {
        free_ir_function(&program->functions[i]);
    }
    free(program->functions);
    for (size_t i = 0; i < program->module_constant_count; i++) {
        free(program->module_constants[i].saved.components);
        free_ir_function(&program->module_constants[i].calculation);
    }
    free(program->module_constants);
    if (program->field_defaults) {
        for (size_t i = 0; i < default_rows(program->types); i++) {
            IrCalculation *row = program->field_defaults[i];
            if (!row) continue;
            for (size_t j = 0; j < default_shape(program->types, i)->count; j++) {
                free(row[j].saved.components);
                free_ir_function(&row[j].calculation);
            }
            free(row);
        }
        free(program->field_defaults);
    }
}

static bool is_comparison(IrOpcode opcode) {
    return opcode >= IR_EQ && opcode <= IR_GE;
}

// A store or jump may carry an aggregate without defining a new value.
// A typed block parameter does define one, even for a tuple of units.
static TypeId ir_result_type(const IrInstruction *op) {
    if (op->opcode == IR_STORE || op->opcode == IR_BRANCH ||
        op->opcode == IR_JUMP || op->opcode == IR_RETURN ||
        op->type == TYPE_UNIT) return TYPE_UNKNOWN;
    return is_comparison(op->opcode) ? TYPE_BOOL : op->type;
}

static void print_constant_name(const Compilation *c, size_t index, Token name) {
    printf("@c%zu.", index);
    print_owner(c, &c->program.constants[index].scope);
    print_spelling(&c->sources.items[name.source_id], name);
}

static void print_field_name(const Sources *sources, size_t index, const IrFunction *body) {
    printf("@s%zu.", index);
    print_spelling(&sources->items[body->name.source_id], body->name);
    putchar('.');
    print_spelling(&sources->items[body->default_name->source_id], *body->default_name);
}

static void print_ir_argument(IrArgument argument) {
    switch (argument.kind) {
    case IR_ARGUMENT_VALUE:   printf("%%%zu", argument.index); break;
    case IR_ARGUMENT_UNIT:    fputs("()", stdout); break;
    case IR_ARGUMENT_MISSING: fputs("<missing>", stdout); break;
    }
}

static void print_ir_arguments(const IrInstruction *instruction) {
    putchar('(');
    for (size_t j = 0; j < instruction->argument_count; j++) {
        if (j != 0) fputs(", ", stdout);
        print_ir_argument(instruction->arguments[j]);
    }
    puts(")");
}

// Only the listing needs the source names. The verifier uses the type ID
// and the constructor's operands in declaration order.
static void print_ir_aggregate(const Compilation *c, const IrInstruction *op) {
    const Structure *decl = structure_for(c, op->type);
    printf("    %%%zu = %s ", op->result, decl ? "struct" : "tuple");
    write_checked_type(stdout, c, op->type);
    if (!decl) {
        putchar(' ');
        print_ir_arguments(op);
        return;
    }
    fputs(" {", stdout);
    for (size_t i = 0; i < op->argument_count; i++) {
        Token name = decl->fields[i].name;
        fputs(i ? ", " : " ", stdout);
        print_spelling(&c->sources.items[name.source_id], name);
        fputs(" = ", stdout);
        print_ir_argument(op->arguments[i]);
    }
    puts(op->argument_count ? " }" : "}");
}

// Recover names only for display. A path can mix tuple and structure fields.
static void print_ir_location(const Compilation *c, const IrFunction *body, IrLocation loc) {
    printf(" local.%zu", loc.slot);
    TypeId type = body->local_types[loc.slot];
    for (size_t i = 0; i < loc.depth; i++) {
        const Structure *decl = structure_for(c, type);
        size_t field = loc.fields[i];
        putchar('.');
        if (decl) {
            Token name = decl->fields[field].name;
            print_spelling(&c->sources.items[name.source_id], name);
        } else {
            printf("%zu", field);
        }
        type = ir_aggregate(body->owner, type)->elements[field];
    }
}

static void print_ir(const Compilation *c, size_t index, const IrFunction *program) {
    const Sources *sources = &c->sources;
    static const char *names[] = {
        [IR_ADD] = "add", [IR_SUB] = "sub", [IR_MUL] = "mul",
        [IR_DIV] = "div", [IR_REM] = "rem",
        [IR_BIT_AND] = "bit_and",
        [IR_BIT_OR] = "bit_or",
        [IR_BIT_XOR] = "bit_xor",
        [IR_SHL] = "shl",
        [IR_SHR] = "shr",
        [IR_EQ] = "eq",
        [IR_NE] = "ne",
        [IR_LT] = "lt",
        [IR_LE] = "le",
        [IR_GT] = "gt",
        [IR_GE] = "ge",
    };
    if (program->module_constant) {
        fputs("const ", stdout);
        print_constant_name(c, index, program->name);
    } else if (program->field_default) {
        fputs("field_default ", stdout);
        print_field_name(sources, index, program);
    } else {
        if (program->implementation == IMPL_EXTERNAL)
            fputs(program->abi == ABI_C ? "extern \"c\" " : "extern \"ava\" ", stdout);
        fputs(program->default_name ? "default @" : "fn ", stdout);
        print_ir_name(c, index, program->name);
    }
    if (program->default_name && !program->field_default) {
        putchar('.');
        Token name = *program->default_name;
        print_spelling(&sources->items[name.source_id], name);
    }
    putchar('(');
    for (size_t i = 0; i < program->parameter_count; i++) {
        if (i != 0) fputs(", ", stdout);
        write_checked_type(stdout, c, program->parameters[i].type_kind);
    }
    fputs(") -> ", stdout);
    write_checked_type(stdout, c, program->result_kind);
    if (program->implementation == IMPL_EXTERNAL) {
        putchar('\n');
        return;
    }
    puts(" {");
    for (size_t i = 0; i < program->local_count; i++) {
        printf("    local.%zu: ", i);
        write_checked_type(stdout, c, program->local_types[i]);
        putchar('\n');
    }
    puts("entry:");
    for (size_t i = 0; i < program->count; i++) {
        IrInstruction instruction = program->instructions[i];
        // Only scalar-only instructions use the short spelling below.
        const char *type = instruction.type < FIRST_DYNAMIC ? type_names[instruction.type] : NULL;
        switch (instruction.opcode) {
        case IR_BLOCK:
            printf("\nblock%zu", i);
            if (instruction.type != TYPE_UNKNOWN) {
                printf("(%%%zu: ", instruction.result);
                write_checked_type(stdout, c, instruction.type);
                putchar(')');
            }
            puts(":");
            break;
        case IR_BRANCH:
            printf("    branch %%%zu, block%zu, block%zu\n", instruction.operand,
                   instruction.target, instruction.otherwise);
            break;
        case IR_JUMP:
            printf("    jump block%zu", instruction.target);
            if (instruction.type != TYPE_UNKNOWN) printf("(%%%zu)", instruction.operand);
            putchar('\n');
            break;
        case IR_UNAVAILABLE:
        case IR_UNSUPPORTED:
            abort();
        case IR_LOAD:
        case IR_STORE:
            if (instruction.opcode == IR_LOAD) printf("    %%%zu = load.", instruction.result);
            else fputs("    store.", stdout);
            write_checked_type(stdout, c, instruction.type);
            print_ir_location(c, program, instruction.location);
            if (instruction.opcode == IR_STORE) printf(", %%%zu", instruction.operand);
            putchar('\n');
            break;
        case IR_FIELD_DEFAULT: {
            size_t id = instruction.structure_index;
            const IrCalculation *row = program->owner->field_defaults[id];
            fputs("    ", stdout);
            if (instruction.type != TYPE_UNIT) printf("%%%zu = ", instruction.result);
            fputs("field_default.", stdout);
            write_checked_type(stdout, c, instruction.type);
            putchar(' ');
            print_field_name(sources, id, &row[instruction.position].calculation);
            putchar('\n');
            break;
        }
        case IR_MODULE_CONST: {
            size_t id = instruction.constant_index;
            const IrCalculation *entry = &program->owner->module_constants[id];
            fputs("    ", stdout);
            if (instruction.type != TYPE_UNIT) printf("%%%zu = ", instruction.result);
            fputs("module_const.", stdout);
            write_checked_type(stdout, c, instruction.type);
            putchar(' ');
            print_constant_name(c, id, entry->calculation.name);
            putchar('\n');
            break;
        }
        case IR_AGGREGATE:
            print_ir_aggregate(c, &instruction);
            break;
        case IR_PROJECT:
            fputs("    ", stdout);
            if (instruction.type != TYPE_UNIT) printf("%%%zu = ", instruction.result);
            fputs("project.", stdout);
            write_checked_type(stdout, c, instruction.type);
            printf(" %%%zu, %zu\n", instruction.operand, instruction.position);
            break;
        case IR_LINUX_SYSCALL:
            printf("    %%%zu = linux_syscall.%s %%%zu", instruction.result,
                   type, instruction.operand);
            print_ir_arguments(&instruction);
            break;
        case IR_FUNCTION_REF: {
            size_t id = instruction.function_index;
            printf("    %%%zu = function @", instruction.result);
            print_ir_name(c, id, program->owner->functions[id].name);
            putchar('\n');
            break;
        }
        case IR_CALL_INDIRECT:
            fputs("    ", stdout);
            if (instruction.type != TYPE_UNIT) printf("%%%zu = ", instruction.result);
            fputs("call_indirect.", stdout);
            write_checked_type(stdout, c, instruction.type);
            printf(" %%%zu", instruction.operand);
            print_ir_arguments(&instruction);
            break;
        case IR_CALL:
        case IR_DEFAULT: {
            const IrFunction *callee = &program->owner->functions[instruction.function_index];
            const char *op = "default";
            if (instruction.opcode == IR_CALL) {
                op = callee->abi == ABI_C ? "call.c" : "call";
            }
            fputs("    ", stdout);
            if (instruction.type != TYPE_UNIT) printf("%%%zu = ", instruction.result);
            printf("%s.", op);
            write_checked_type(stdout, c, instruction.type);
            fputs(" @", stdout);
            print_ir_name(c, instruction.function_index, callee->name);
            if (instruction.opcode == IR_DEFAULT) {
                printf(", %zu\n", instruction.parameter_index);
                break;
            }
            print_ir_arguments(&instruction);
            break;
        }
        case IR_PARAM:
            fputs("    ", stdout);
            if (instruction.type != TYPE_UNIT) printf("%%%zu = ", instruction.result);
            fputs("param.", stdout);
            write_checked_type(stdout, c, instruction.type);
            printf(" %zu\n", instruction.parameter_index);
            break;
        case IR_CONST:
            printf("    %%%zu = const.%s ", instruction.result, type);
            print_value(make_value(instruction.type, instruction.literal));
            putchar('\n');
            break;
        case IR_CAST:
            printf("    %%%zu = cast %%%zu to %s\n", instruction.result, instruction.operand, type);
            break;
        case IR_NOT:
            printf("    %%%zu = not.bool %%%zu\n", instruction.result, instruction.operand);
            break;
        case IR_POP_COUNT:
            printf("    %%%zu = pop_count.%s %%%zu\n",
                   instruction.result, type, instruction.operand);
            break;
        case IR_BIT_NOT:
            printf("    %%%zu = bit_not.%s %%%zu\n", instruction.result, type, instruction.operand);
            break;
        case IR_NEG:
            printf("    %%%zu = neg.%s %%%zu\n", instruction.result, type, instruction.operand);
            break;
        case IR_ADD:
        case IR_SUB:
        case IR_MUL:
        case IR_DIV:
        case IR_REM:
        case IR_BIT_AND:
        case IR_BIT_OR:
        case IR_BIT_XOR:
        case IR_SHL:
        case IR_SHR:
        case IR_EQ:
        case IR_NE:
        case IR_LT:
        case IR_LE:
        case IR_GT:
        case IR_GE:
            printf("    %%%zu = %s.%s %%%zu, %%%zu\n", instruction.result,
                   names[instruction.opcode], type, instruction.left, instruction.right);
            break;
        case IR_RETURN:
            if (instruction.type == TYPE_UNIT) puts("    return.void");
            else {
                fputs("    return.", stdout);
                write_checked_type(stdout, c, instruction.type);
                printf(" %%%zu\n", instruction.operand);
            }
            break;
        }
    }
    puts("}");
}

// IR verification ============================================================
//
// Check the same invariants before executing a constant calculation, running
// the program or translating it to machine instructions.

typedef struct {
    size_t pc;
    TypeId type;
} Definition;

typedef struct {
    size_t start;
    size_t end;
    size_t successors[2];
    size_t successor_count;
    bool reachable;
    bool *dominators;
    bool *initialised;
} BasicBlock;

typedef struct {
    BasicBlock *blocks;
    size_t count;
    size_t *block_at;
    Definition *definitions;
    size_t value_count;
} ControlFlow;

static bool add_edge(const IrFunction *program, ControlFlow *flow, size_t pc,
                     size_t target, TypeId argument) {
    if (target >= program->count || program->instructions[target].opcode != IR_BLOCK ||
        program->instructions[target].type != argument) {
        fprintf(stderr, "IR error at instruction %zu: invalid target or block argument\n", pc);
        return false;
    }
    BasicBlock *block = &flow->blocks[flow->block_at[pc]];
    block->successors[block->successor_count++] = flow->block_at[target];
    return true;
}

// A unit instruction can perform work without defining a numbered value.
static bool verify_unit_form(const IrInstruction *instruction, size_t pc) {
    switch (instruction->opcode) {
    case IR_PARAM:
    case IR_CALL:
    case IR_CALL_INDIRECT:
    case IR_PROJECT:
    case IR_MODULE_CONST:
    case IR_DEFAULT:
    case IR_FIELD_DEFAULT:
    case IR_UNAVAILABLE:
        if (instruction->result != IR_NO_VALUE) {
            fprintf(stderr, "IR error at instruction %zu: unit cannot define a numbered value\n", pc);
            return false;
        }
        return true;
    case IR_RETURN:
        if (instruction->operand != IR_NO_VALUE) {
            fprintf(stderr, "IR error at instruction %zu: return.void takes no operand\n", pc);
            return false;
        }
        return true;
    default:
        fprintf(stderr, "IR error at instruction %zu: invalid unit instruction\n", pc);
        return false;
    }
}

static bool build_flow(const IrFunction *program, ControlFlow *flow) {
    if (program->count < program->parameter_count) {
        fputs("IR error: missing parameter instructions\n", stderr);
        return false;
    }
    // Entry begins at instruction zero. Each later block starts at a label.
    size_t block = 0;
    bool terminated = false;
    for (size_t pc = 0; pc < program->count; pc++) {
        IrInstruction instruction = program->instructions[pc];
        IrOpcode op = instruction.opcode;
        if (pc < program->parameter_count) {
            if (op != IR_PARAM || instruction.parameter_index != pc ||
                instruction.type != program->parameters[pc].type_kind) {
                fprintf(stderr, "IR error: expected parameter %zu with its declared type\n", pc);
                return false;
            }
        } else if (op == IR_PARAM) {
            fprintf(stderr, "IR error at instruction %zu: unexpected parameter\n", pc);
            return false;
        }
        if ((op == IR_BLOCK) != terminated) {
            fprintf(stderr, "IR error at instruction %zu: misplaced label or terminator\n", pc);
            return false;
        }
        if (op == IR_BLOCK) {
            block++;
            flow->blocks[block].start = pc;
        }
        flow->block_at[pc] = block;
        terminated = op == IR_BRANCH || op == IR_JUMP || op == IR_RETURN;
        if (terminated) flow->blocks[block].end = pc;

        if (instruction.type == TYPE_UNIT) {
            if (!verify_unit_form(&instruction, pc)) return false;
            continue;
        }
        if (op == IR_BRANCH) continue;
        if ((op == IR_BLOCK || op == IR_JUMP) && instruction.type == TYPE_UNKNOWN) {
            size_t field = op == IR_BLOCK ? instruction.result : instruction.operand;
            if (field != IR_NO_VALUE) {
                fprintf(stderr, "IR error at instruction %zu: unexpected block argument\n", pc);
                return false;
            }
            continue;
        }
        if (ir_signature(program->owner, instruction.type)) {
            // Function values can be moved and called. Arithmetic, comparisons
            // and integer literals cannot manufacture a function value.
            if (op != IR_FUNCTION_REF && op != IR_PARAM && op != IR_CALL &&
                op != IR_CALL_INDIRECT && op != IR_LOAD && op != IR_STORE &&
                op != IR_BLOCK && op != IR_JUMP && op != IR_RETURN &&
                op != IR_DEFAULT && op != IR_FIELD_DEFAULT && op != IR_MODULE_CONST &&
                op != IR_UNAVAILABLE && op != IR_PROJECT) {
                fprintf(stderr, "IR error at instruction %zu: invalid function operation\n", pc);
                return false;
            }
        } else if (ir_aggregate(program->owner, instruction.type)) {
            if (op != IR_AGGREGATE && op != IR_PROJECT && op != IR_LOAD && op != IR_STORE &&
                op != IR_PARAM && op != IR_CALL && op != IR_CALL_INDIRECT && op != IR_DEFAULT &&
                op != IR_BLOCK && op != IR_JUMP && op != IR_RETURN &&
                op != IR_FIELD_DEFAULT && op != IR_MODULE_CONST && op != IR_UNAVAILABLE) {
                fprintf(stderr, "IR error at instruction %zu: invalid aggregate operation\n", pc);
                return false;
            }
        } else if (instruction.type < TYPE_BOOL || instruction.type > TYPE_USIZE) {
            fprintf(stderr, "IR error at instruction %zu: invalid type\n", pc);
            return false;
        }
        if (op == IR_LOAD || op == IR_STORE) {
            IrLocation loc = instruction.location;
            ComponentRange actual;
            if (selected_type(program, loc, &actual) != instruction.type ||
                actual.first != loc.selection.first || actual.count != loc.selection.count) {
                fprintf(stderr, "IR error at instruction %zu: invalid location or type\n", pc);
                return false;
            }
        }
        TypeId type = ir_result_type(&instruction);
        if (type == TYPE_UNKNOWN) continue;

        if (instruction.result != flow->value_count) {
            fprintf(stderr, "IR error at instruction %zu: expected result %%%zu, got %%%zu\n",
                    pc, flow->value_count, instruction.result);
            return false;
        }
        flow->definitions[flow->value_count++] = (Definition){.pc = pc, .type = type};
    }
    if (!terminated || flow->value_count != program->value_count) {
        fputs("IR error: missing terminator or incorrect value count\n", stderr);
        return false;
    }

    // Resolve edges only after recording the position of every label.
    for (size_t i = 0; i < flow->count; i++) {
        size_t pc = flow->blocks[i].end;
        IrInstruction last = program->instructions[pc];
        if (last.opcode == IR_BRANCH) {
            if (!add_edge(program, flow, pc, last.target, TYPE_UNKNOWN) ||
                !add_edge(program, flow, pc, last.otherwise, TYPE_UNKNOWN)) return false;
        } else if (last.opcode == IR_JUMP) {
            if (!add_edge(program, flow, pc, last.target, last.type)) return false;
        }
    }
    return true;
}

// A field update requires an already initialised local, even if it
// happens to cover all components of that local.
static bool stores_whole_local(const IrInstruction *op) {
    return op->opcode == IR_STORE && op->location.depth == 0;
}

// At a join, keep only facts true on every incoming path. A loop can add
// a predecessor after the first visit, so repeat until no facts change.
static bool analyse_paths(const IrFunction *program, ControlFlow *flow, bool stored[]) {
    for (size_t i = 0; i < flow->count; i++) {
        BasicBlock *block = &flow->blocks[i];
        block->dominators = calloc(flow->count, sizeof *block->dominators);
        if (program->local_count > 0) {
            block->initialised = calloc(program->local_count, sizeof *block->initialised);
        }
        if (!block->dominators || (program->local_count && !block->initialised)) {
            perror("calloc");
            return false;
        }

        // Entry has no initialised locals. Elsewhere start with all candidates.
        block->reachable = i == 0;
        for (size_t b = 0; b < flow->count; b++) block->dominators[b] = i != 0 || b == 0;
        for (size_t slot = 0; slot < program->local_count; slot++) {
            block->initialised[slot] = i != 0;
        }
    }

    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < flow->count; i++) {
            BasicBlock *block = &flow->blocks[i];
            if (!block->reachable) continue;

            // Only stores executed before leaving this block reach its successors.
            for (size_t slot = 0; slot < program->local_count; slot++) {
                stored[slot] = block->initialised[slot];
            }
            for (size_t pc = block->start; pc < block->end; pc++) {
                const IrInstruction *op = &program->instructions[pc];
                if (stores_whole_local(op)) stored[op->location.slot] = true;
            }

            for (size_t edge = 0; edge < block->successor_count; edge++) {
                size_t target = block->successors[edge];
                BasicBlock *next = &flow->blocks[target];
                if (!next->reachable) {
                    next->reachable = true;
                    changed = true;
                }
                // Every block dominates itself, even when reached by a back edge.
                for (size_t b = 0; b < flow->count; b++) {
                    if (b != target && next->dominators[b] && !block->dominators[b]) {
                        next->dominators[b] = false;
                        changed = true;
                    }
                }
                for (size_t slot = 0; slot < program->local_count; slot++) {
                    if (next->initialised[slot] && !stored[slot]) {
                        next->initialised[slot] = false;
                        changed = true;
                    }
                }
            }
        }
    } while (changed);

    for (size_t i = 0; i < flow->count; i++) {
        if (!flow->blocks[i].reachable) {
            fprintf(stderr, "IR error: unreachable block%zu\n", flow->blocks[i].start);
            return false;
        }
    }
    return true;
}

// A definition must precede a use in the same block. Across blocks, every
// path from entry to the use must pass through the defining block.
static bool value_available(const ControlFlow *flow, size_t pc, size_t operand) {
    if (operand >= flow->value_count) {
        fprintf(stderr, "IR error at instruction %zu: undefined value %%%zu\n", pc, operand);
        return false;
    }
    size_t definition = flow->definitions[operand].pc;
    size_t from = flow->block_at[definition];
    size_t to = flow->block_at[pc];
    if ((from == to && definition >= pc) || !flow->blocks[to].dominators[from]) {
        fprintf(stderr, "IR error at instruction %zu: %%%zu defined at %zu does not dominate this use\n",
                pc, operand, definition);
        return false;
    }
    return true;
}

static bool verify_operand(const ControlFlow *flow, size_t pc, size_t operand, TypeId expected) {
    if (!value_available(flow, pc, operand)) return false;
    TypeId actual = flow->definitions[operand].type;
    if (actual != expected) {
        if (expected == TYPE_UNKNOWN || actual == TYPE_UNKNOWN ||
            expected >= FIRST_DYNAMIC || actual >= FIRST_DYNAMIC) {
            fprintf(stderr, "IR error at instruction %zu: expected type %u, got type %u for %%%zu\n",
                    pc, (unsigned)expected, (unsigned)actual, operand);
        } else {
            fprintf(stderr, "IR error at instruction %zu: expected %s, got %s for %%%zu\n",
                    pc, type_names[expected], type_names[actual], operand);
        }
        return false;
    }
    return true;
}

typedef enum {
    IR_UNRESOLVED,
    IR_RESOLVED,
    IR_TARGET
} IrStage;

static bool verify_function_ref(const IrFunction *caller, size_t pc) {
    const IrInstruction *op = &caller->instructions[pc];
    const IrProgram *owner = caller->owner;
    if (!owner || op->function_index >= owner->function_count) {
        fprintf(stderr, "IR error at instruction %zu: unknown function reference\n", pc);
        return false;
    }
    const IrFunction *target = &owner->functions[op->function_index];
    BodyPlan plan = body_plan(target);
    if (plan != BODY_LOCAL && plan != BODY_EXTERNAL) {
        fprintf(stderr, "IR error at instruction %zu: function has no callable entry\n", pc);
        return false;
    }
    if (op->type != target->signature_id || !ir_signature(owner, op->type)) {
        fprintf(stderr, "IR error at instruction %zu: incorrect function reference type\n", pc);
        return false;
    }
    return true;
}

// The caller has checked the length. Unit still occupies one position.
static bool verify_operands(const IrInstruction *op, const TypeId *types,
                            const ControlFlow *flow, size_t pc) {
    bool constructor = op->opcode == IR_AGGREGATE;
    const char *item = constructor ? "field" : "argument";
    for (size_t i = 0; i < op->argument_count; i++) {
        TypeId expected = types[i];
        IrArgument argument = op->arguments[i];
        if (argument.kind == IR_ARGUMENT_MISSING) {
            fprintf(stderr, "IR error at instruction %zu: missing %s %zu\n",
                    pc, item, constructor ? i : i + 1);
            return false;
        }
        if (expected == TYPE_UNIT && argument.kind == IR_ARGUMENT_UNIT) continue;
        if (expected == TYPE_UNIT || argument.kind != IR_ARGUMENT_VALUE) {
            fprintf(stderr, "IR error at instruction %zu: wrong kind for %s %zu\n",
                    pc, item, constructor ? i : i + 1);
            return false;
        }
        if (!verify_operand(flow, pc, argument.index, expected)) return false;
    }
    return true;
}

static bool verify_arguments(const IrInstruction *op, const Signature *sig,
                             const ControlFlow *flow, size_t pc) {
    if (!sig || op->type != sig->result || op->argument_count != sig->count ||
        (op->argument_count && !op->arguments)) {
        fprintf(stderr, "IR error at instruction %zu: call does not match signature\n", pc);
        return false;
    }
    return verify_operands(op, sig->parameters, flow, pc);
}

static bool verify_aggregate_operation(const IrFunction *program, const ControlFlow *flow,
                                       size_t pc) {
    const IrInstruction *op = &program->instructions[pc];
    if (op->opcode == IR_AGGREGATE) {
        const AggregateType *shape = ir_aggregate(program->owner, op->type);
        if (!shape || op->argument_count != shape->count ||
            (shape->count && !op->arguments)) {
            fprintf(stderr, "IR error at instruction %zu: constructor does not match aggregate type\n",
                    pc);
            return false;
        }
        return verify_operands(op, shape->elements, flow, pc);
    }

    // For a projection, recover the parent type from the defining instruction.
    if (!value_available(flow, pc, op->operand)) return false;
    TypeId base = flow->definitions[op->operand].type;
    const AggregateType *shape = ir_aggregate(program->owner, base);
    if (!shape || op->position >= shape->count) {
        fprintf(stderr, "IR error at instruction %zu: invalid aggregate selection .%zu\n",
                pc, op->position);
        return false;
    }
    if (op->type != shape->elements[op->position]) {
        fprintf(stderr, "IR error at instruction %zu: wrong result type for .%zu\n",
                pc, op->position);
        return false;
    }
    return true;
}

static bool verify_call_site(const IrFunction *caller, const ControlFlow *flow,
                             size_t pc, IrStage stage) {
    const IrInstruction *op = &caller->instructions[pc];
    const IrProgram *owner = caller->owner;
    if (op->opcode == IR_CALL_INDIRECT) {
        const Signature *sig = ir_signature(owner, op->callee_type);
        if (!sig) {
            fprintf(stderr, "IR error at instruction %zu: expected a function type\n", pc);
            return false;
        }
        if (!verify_operand(flow, pc, op->operand, op->callee_type)) return false;
        return verify_arguments(op, sig, flow, pc);
    }
    if (!owner || op->function_index >= owner->function_count) {
        fprintf(stderr, "IR error at instruction %zu: unknown function\n", pc);
        return false;
    }
    const IrFunction *callee = &owner->functions[op->function_index];
    if (op->opcode == IR_DEFAULT) {
        if (stage != IR_UNRESOLVED) {
            fprintf(stderr, "IR error at instruction %zu: unresolved default\n", pc);
            return false;
        }
        size_t index = op->parameter_index;
        if (index >= callee->parameter_count || !callee->parameters[index].has_default ||
            op->type != callee->parameters[index].type_kind) {
            fprintf(stderr, "IR error at instruction %zu: invalid default request\n", pc);
            return false;
        }
        return true;
    }

    if (body_plan(callee) == BODY_AT_CALL) {
        fprintf(stderr, "IR error at instruction %zu: cannot call linux.syscall as a function\n", pc);
        return false;
    }
    return verify_arguments(op, ir_signature(owner, callee->signature_id), flow, pc);
}

static bool verify_linux_syscall(const IrFunction *body, const ControlFlow *flow, size_t pc) {
    const IrInstruction *op = &body->instructions[pc];
    const Sources *sources = body->owner ? body->owner->sources : NULL;
    Token at = op->token;
    Token origin = body->initialiser ? body->initialiser->name : body->name;
    if (!sources || at.source_id >= sources->count || at.source_id != origin.source_id) {
        fprintf(stderr, "IR error at instruction %zu: invalid system call source\n", pc);
        return false;
    }
    const Source *file = &sources->items[at.source_id];
    if (at.kind != TOKEN_IDENTIFIER || !at.line || !at.column || !at.length ||
        at.start >= file->length || at.length > file->length - at.start) {
        fprintf(stderr, "IR error at instruction %zu: invalid system call location\n", pc);
        return false;
    }

    if (op->type != TYPE_I64 || op->argument_count > LINUX_X64_MAX_WORDS ||
        (op->argument_count && !op->arguments)) {
        fprintf(stderr, "IR error at instruction %zu: invalid Linux system call\n", pc);
        return false;
    }
    if (!verify_operand(flow, pc, op->operand, TYPE_USIZE)) return false;
    for (size_t i = 0; i < op->argument_count; i++) {
        if (op->arguments[i].kind != IR_ARGUMENT_VALUE) {
            fprintf(stderr, "IR error at instruction %zu: expected a system call word\n", pc);
            return false;
        }
        size_t word = op->arguments[i].index;
        if (!value_available(flow, pc, word)) return false;
        TypeId kind = flow->definitions[word].type;
        if (kind != TYPE_I64 && kind != TYPE_USIZE) {
            fprintf(stderr, "IR error at instruction %zu: invalid system call word\n", pc);
            return false;
        }
    }
    return true;
}

static bool verify_instructions(const IrFunction *program, const ControlFlow *flow,
                                bool initialised[], IrStage stage) {
    for (size_t pc = 0; pc < program->count; pc++) {
        IrInstruction instruction = program->instructions[pc];
        TypeId type = instruction.type;
        IrOpcode op = instruction.opcode;
        const BasicBlock *block = &flow->blocks[flow->block_at[pc]];
        if (pc == block->start && program->local_count > 0) {
            memcpy(initialised, block->initialised, program->local_count * sizeof *initialised);
        }
        if (op == IR_BLOCK || op == IR_PARAM) continue;
        if (op == IR_AGGREGATE || op == IR_PROJECT) {
            if (!verify_aggregate_operation(program, flow, pc)) return false;
            continue;
        }
        if (op == IR_FIELD_DEFAULT) {
            const IrProgram *owner = program->owner;
            size_t id = instruction.structure_index;
            size_t field = instruction.position;
            if (stage != IR_UNRESOLVED || !owner || !owner->types || !owner->field_defaults ||
                id >= default_rows(owner->types) || !owner->field_defaults[id] ||
                field >= default_shape(owner->types, id)->count ||
                !owner->field_defaults[id][field].calculation.field_default ||
                type != owner->field_defaults[id][field].calculation.result_kind ||
                type != default_shape(owner->types, id)->elements[field]) {
                fprintf(stderr, "IR error at instruction %zu: invalid field default request\n", pc);
                return false;
            }
            continue;
        }
        if (op == IR_MODULE_CONST) {
            if (stage != IR_UNRESOLVED) {
                fprintf(stderr, "IR error at instruction %zu: unresolved module constant\n", pc);
                return false;
            }

            const IrProgram *owner = program->owner;
            size_t id = instruction.constant_index;
            if (!owner || id >= owner->module_constant_count) {
                fprintf(stderr, "IR error at instruction %zu: unknown module constant\n", pc);
                return false;
            }
            const IrCalculation *entry = &owner->module_constants[id];
            if (type != entry->calculation.result_kind) {
                fprintf(stderr, "IR error at instruction %zu: module constant type mismatch\n", pc);
                return false;
            }
            continue;
        }
        if (op == IR_LINUX_SYSCALL) {
            if (!verify_linux_syscall(program, flow, pc)) return false;
            continue;
        }
        if (op == IR_FUNCTION_REF) {
            if (!verify_function_ref(program, pc)) return false;
            continue;
        }
        if (op == IR_CALL || op == IR_CALL_INDIRECT || op == IR_DEFAULT) {
            if (!verify_call_site(program, flow, pc, stage)) return false;
            continue;
        }
        if (op == IR_BRANCH) {
            if (!verify_operand(flow, pc, instruction.operand, TYPE_BOOL)) return false;
            continue;
        }
        if (op == IR_JUMP) {
            if (type != TYPE_UNKNOWN && !verify_operand(flow, pc, instruction.operand, type)) return false;
            continue;
        }
        if (op == IR_LOAD || op == IR_STORE) {
            size_t slot = instruction.location.slot;
            bool whole_store = stores_whole_local(&instruction);
            if (!whole_store && !initialised[slot]) {
                fprintf(stderr, "IR error at instruction %zu: uninitialised local.%zu\n", pc, slot);
                return false;
            }
            if (op == IR_STORE && !verify_operand(flow, pc, instruction.operand, type)) return false;
            if (whole_store) initialised[slot] = true;
            continue;
        }
        if (type == TYPE_BOOL && op != IR_CONST && op != IR_RETURN && op != IR_UNAVAILABLE &&
            op != IR_NOT && op != IR_EQ && op != IR_NE) {
            fprintf(stderr, "IR error at instruction %zu: expected an integer type\n", pc);
            return false;
        }

        switch (instruction.opcode) {
        case IR_UNAVAILABLE:
            if (!program->initialiser) {
                fputs("IR error: unavailable value in runtime program\n", stderr);
                return false;
            }
            break;
        case IR_CONST:
            if (instruction.literal > value_mask(type)) {
                fprintf(stderr, "IR error at instruction %zu: literal exceeds its width\n", pc);
                return false;
            }
            break;
        case IR_CAST:
            if (!value_available(flow, pc, instruction.operand)) return false;
            if (!is_integer(flow->definitions[instruction.operand].type)) {
                fprintf(stderr, "IR error at instruction %zu: expected an integer operand\n", pc);
                return false;
            }
            break;
        case IR_POP_COUNT:
            if (stage != IR_TARGET) {
                fprintf(stderr, "IR error at instruction %zu: unexpected target operation\n", pc);
                return false;
            }
            if (!verify_operand(flow, pc, instruction.operand, type)) return false;
            break;
        case IR_NOT:
            if (type != TYPE_BOOL) {
                fprintf(stderr, "IR error at instruction %zu: expected bool\n", pc);
                return false;
            }
            // fall through
        case IR_NEG:
        case IR_BIT_NOT:
            if (!verify_operand(flow, pc, instruction.operand, type)) {
                return false;
            }
            break;
        case IR_ADD:
        case IR_SUB:
        case IR_MUL:
        case IR_DIV:
        case IR_REM:
        case IR_BIT_AND:
        case IR_BIT_OR:
        case IR_BIT_XOR:
        case IR_SHL:
        case IR_SHR:
        case IR_EQ:
        case IR_NE:
        case IR_LT:
        case IR_LE:
        case IR_GT:
        case IR_GE: {
            TypeId right_type = (op == IR_SHL || op == IR_SHR) ? TYPE_USIZE : type;
            if (!verify_operand(flow, pc, instruction.left, type) ||
                !verify_operand(flow, pc, instruction.right, right_type)) {
                return false;
            }
            break;
        }
        case IR_RETURN:
            if (type != program->result_kind) {
                fputs("IR error: incorrect return type\n", stderr);
                return false;
            }
            if (type != TYPE_UNIT && !verify_operand(flow, pc, instruction.operand, type)) {
                return false;
            }
            continue;
        default:
            fprintf(stderr, "IR error at instruction %zu: unknown opcode\n", pc);
            return false;
        }

    }
    return true;
}

// Build the control-flow graph before checking operands. A smaller instruction
// index alone cannot prove that a definition ran on the path to a use.
static bool verify_ir(const IrFunction *program, IrStage stage) {
    if (program->count == 0) {
        fputs("IR error: missing return instruction\n", stderr);
        return false;
    }
    ControlFlow flow = {.count = 1};
    for (size_t i = 0; i < program->count; i++) {
        if (program->instructions[i].opcode == IR_BLOCK) flow.count++;
    }
    flow.blocks = calloc(flow.count, sizeof *flow.blocks);
    flow.block_at = calloc(program->count, sizeof *flow.block_at);
    flow.definitions = calloc(program->count, sizeof *flow.definitions);
    bool *locals = NULL;
    if (program->local_count > 0) locals = calloc(program->local_count, sizeof *locals);

    bool ok = false;
    if (!flow.blocks || !flow.block_at || !flow.definitions || (program->local_count && !locals)) {
        perror("calloc");
    } else {
        ok = build_flow(program, &flow) && analyse_paths(program, &flow, locals)
          && verify_instructions(program, &flow, locals, stage);
    }

    if (flow.blocks) {
        for (size_t i = 0; i < flow.count; i++) {
            free(flow.blocks[i].dominators);
            free(flow.blocks[i].initialised);
        }
    }
    free(flow.blocks);
    free(flow.block_at);
    free(flow.definitions);
    free(locals);
    return ok;
}

// IR interpreter =============================================================
//
// Use the same arithmetic at compile time and runtime. Only the handling of
// unavailable inputs, failures and the instruction budget depends on context.

// A let may carry a known value, but it never requires one.
static bool probing_let(const IrFunction *program) {
    return program->initialiser && program->initialiser->keyword.kind == TOKEN_LET;
}

static bool divide_values(const Source *source, IrInstruction instruction,
                          const char *phase, Value left, Value right, Value *result) {
    Token op = instruction.token;
    TypeId type = instruction.type;
    bool quotient = instruction.opcode == IR_DIV;
    if (right.bits == 0) {
        if (!phase) return false;
        fprintf(stderr, "%s:%zu:%zu: %s error: zero divisor\n",
                source->path, op.line, op.column, phase);
        return false;
    }

    uint64_t bits;
    if (is_signed_integer(type)) {
        // The minimum signed value divided by -1 cannot fit in its type.
        if (left.bits == sign_bit(type) && right.bits == value_mask(type)) {
            if (!phase) return false;
            fprintf(stderr, "%s:%zu:%zu: %s error: %s quotient overflow\n",
                    source->path, op.line, op.column, phase, type_names[type]);
            return false;
        }
        int64_t a = signed_value(left);
        int64_t b = signed_value(right);
        bits = (uint64_t)(quotient ? a / b : a % b);
    } else {
        bits = quotient ? left.bits / right.bits : left.bits % right.bits;
    }
    *result = make_value(type, bits);
    return true;
}

static bool shift_value(const Source *source, IrInstruction instruction,
                        const char *phase, Value value, uint64_t count, uint64_t *bits) {
    unsigned width = value_width(value.type);
    if (count >= width) {
        Token op = instruction.token;
        if (!phase) return false;
        fprintf(stderr, "%s:%zu:%zu: %s error: shift count %" PRIu64
                " must be less than %u for %s\n",
                source->path, op.line, op.column, phase, count, width, type_names[value.type]);
        return false;
    }

    if (instruction.opcode == IR_SHL) {
        *bits = value.bits << count;
    } else {
        *bits = value.bits >> count;
        if (is_signed_integer(value.type) && signed_value(value) < 0) {
            // Fill the vacated positions with copies of the original sign bit.
            uint64_t mask = value_mask(value.type);
            uint64_t fill = mask ^ (mask >> count);
            *bits |= fill;
        }
    }
    return true;
}

static bool compare_values(IrOpcode op, Value left, Value right) {
    if (op == IR_EQ) return left.bits == right.bits;
    if (op == IR_NE) return left.bits != right.bits;

    bool less;
    if (is_signed_integer(left.type)) {
        less = signed_value(left) < signed_value(right);
    } else {
        less = left.bits < right.bits;
    }

    bool equal = left.bits == right.bits;
    switch (op) {
    case IR_LT: return less;
    case IR_LE: return less || equal;
    case IR_GT: return !less && !equal;
    case IR_GE: return !less;
    default: abort();
    }
}

typedef enum {
    EXEC_RUNTIME,
    EXEC_REQUIRED,
    EXEC_PROBE
} ExecutionMode;

enum {
    INITIAL_FRAME_CAPACITY = 8,
    FRAME_LIMIT = 1024,
    TRACE_LIMIT = 8,
    CONST_INSTRUCTION_LIMIT = 1000000,
    REQUIRED_INSTRUCTION_LIMIT = 1000000
};

typedef struct {
    const IrFunction *function;
    Value *values;
    Value *locals;
    Value *components; // Scalar leaves of this frame's aggregate results and locals.
    size_t pc;
    size_t return_destination;
    Token call_site;
    IrCalculation *pending;
} Frame;

typedef struct {
    Frame *frames;
    size_t count;
    size_t capacity;
    ExecutionMode mode;
    size_t remaining;
} Interpreter;

static Frame *current_frame(Interpreter *vm) {
    return &vm->frames[vm->count - 1];
}

static void pop_frame(Interpreter *vm) {
    Frame *frame = current_frame(vm);
    free(frame->components);
    free(frame->locals);
    free(frame->values);
    vm->count--;
}

static bool place_aggregate(Value *slot, TypeId type, const AggregateType *shape, size_t *used) {
    if (shape->component_count > SIZE_MAX / sizeof(Value) - *used) {
        fputs("interpreter frame has too many components\n", stderr);
        return false;
    }
    *slot = (Value){.type = type, .first = *used};
    *used += shape->component_count;
    return true;
}

// Each definition has a fixed destination, even if a loop visits it repeatedly.
static bool prepare_components(Frame *frame) {
    const IrFunction *fn = frame->function;
    const TypeTable *types = fn->owner->types;
    if (!types || (!types->tuple_count && !types->structure_count)) return true;
    size_t used = 0;
    for (size_t pc = 0; pc < fn->count; pc++) {
        const IrInstruction *op = &fn->instructions[pc];
        TypeId type = ir_result_type(op);
        const AggregateType *shape = ir_aggregate(fn->owner, type);
        if (shape && !place_aggregate(&frame->values[op->result], type, shape, &used))
            return false;
    }
    for (size_t i = 0; i < fn->local_count; i++) {
        TypeId type = fn->local_types[i];
        const AggregateType *shape = ir_aggregate(fn->owner, type);
        if (shape && !place_aggregate(&frame->locals[i], type, shape, &used)) return false;
    }
    if (used == 0) return true;
    frame->components = calloc(used, sizeof *frame->components);
    if (!frame->components) {
        perror("calloc");
        return false;
    }
    return true;
}

// Each aggregate keeps its own range. Only its components change.
// A move within one frame may have overlapping source and destination ranges.
static void copy_value(Frame *to_frame, Value *to,
                       const Frame *from_frame, const Value *from) {
    const AggregateType *shape = ir_aggregate(from_frame->function->owner, from->type);
    if (!shape) {
        *to = *from;
    } else if (shape->component_count) {
        memmove(to_frame->components + to->first,
                from_frame->components + from->first,
                shape->component_count * sizeof(Value));
    }
}

// A calculation request has no incoming arguments and may have no destination.
static bool push_frame(Interpreter *vm, const IrFunction *function,
                       const IrInstruction *call, IrCalculation *pending) {
    if (vm->count == vm->capacity) {
        size_t capacity = vm->capacity ? vm->capacity * 2 : INITIAL_FRAME_CAPACITY;
        if (capacity > FRAME_LIMIT) capacity = FRAME_LIMIT;
        Frame *frames = realloc(vm->frames, capacity * sizeof *frames);
        if (!frames) {
            perror("realloc");
            return false;
        }
        vm->frames = frames;
        vm->capacity = capacity;
    }

    Frame frame = {.function = function, .pending = pending};
    if (function->value_count > 0) {
        frame.values = calloc(function->value_count, sizeof *frame.values);
        if (!frame.values) {
            perror("calloc");
            return false;
        }
    }
    if (function->local_count > 0) {
        frame.locals = calloc(function->local_count, sizeof *frame.locals);
        if (!frame.locals) {
            perror("calloc");
            free(frame.values);
            return false;
        }
    }

    if (!prepare_components(&frame)) {
        free(frame.locals);
        free(frame.values);
        return false;
    }

    if (call) {
        // Obtain the caller after realloc, while it is still the top frame.
        const Frame *caller = current_frame(vm);
        for (size_t i = 0; i < function->parameter_count; i++) {
            const IrInstruction *parameter = &function->instructions[i];
            if (parameter->type == TYPE_UNIT) continue;

            size_t operand = call->arguments[i].index;
            copy_value(&frame, &frame.values[parameter->result],
                       caller, &caller->values[operand]);
        }
        // Each parameter occupies one instruction, including unit parameters.
        frame.pc = function->parameter_count;
        frame.return_destination = call->result;
        frame.call_site = call->token;
    }
    vm->frames[vm->count++] = frame;
    return true;
}

static void write_diagnostic_name(const Sources *sources, Token name) {
    const Source *file = &sources->items[name.source_id];
    fwrite(file->bytes + name.start, 1, name.length, stderr);
}

// An import may rename the function again after the interface gave it an alias.
static void note_ava_provider(const Sources *sources, Token used, const Function *decl) {
    Token at = decl->external_name;
    const Source *source = &sources->items[at.source_id];
    fprintf(stderr, "%s:%zu:%zu: note: '", source->path, at.line, at.column);
    write_diagnostic_name(sources, used);
    if (same_spelling(sources, used, at)) {
        fputs("' is declared in Ava module ", stderr);
    } else {
        fputs("' refers to '", stderr);
        write_diagnostic_name(sources, at);
        fputs("' in Ava module ", stderr);
    }
    write_diagnostic_name(sources, decl->external_module);
    fputc('\n', stderr);
}

static void write_body_name(const Sources *sources, const IrFunction *body) {
    if (body->associated_owner) {
        write_diagnostic_name(sources, *body->associated_owner);
        fputc('.', stderr);
    }
    write_diagnostic_name(sources, body->name);
}

static void print_calculation_name(const Sources *sources, const IrCalculation *entry) {
    const IrFunction *body = &entry->calculation;
    write_body_name(sources, body);
    if (body->default_name) {
        fputc('.', stderr);
        write_diagnostic_name(sources, *body->default_name);
    }
}

// The checker supplies the declaration indices during lowering. Interpreter
// requests have also passed the unresolved IR verifier.
static IrCalculation *requested_calculation(const IrProgram *owner,
                                            const IrInstruction *op) {
    if (op->opcode == IR_FIELD_DEFAULT)
        return &owner->field_defaults[op->structure_index][op->position];
    if (op->opcode == IR_MODULE_CONST) {
        return &owner->module_constants[op->constant_index];
    }
    IrFunction *function = &owner->functions[op->function_index];
    return &function->defaults[op->parameter_index];
}

// The frame already checked the component count and byte size at allocation.
static bool save_result(const Frame *frame, Value value, SavedValue *saved) {
    const AggregateType *shape = ir_aggregate(frame->function->owner, value.type);
    Value *components = NULL;
    if (shape && shape->component_count) {
        size_t bytes = shape->component_count * sizeof *components;
        components = malloc(bytes);
        if (!components) {
            perror("malloc");
            return false;
        }
        memcpy(components, frame->components + value.first, bytes);
    }
    value.first = 0;
    *saved = (SavedValue){.value = value, .components = components};
    return true;
}

// Both a first request and a cache hit use the caller's own reserved range.
static void restore_result(Frame *frame, size_t destination, const SavedValue *saved) {
    if (destination == IR_NO_VALUE) return;
    Value *to = &frame->values[destination];
    const AggregateType *shape = ir_aggregate(frame->function->owner, saved->value.type);
    if (!shape) {
        *to = saved->value;
    } else if (shape->component_count) {
        memcpy(frame->components + to->first, saved->components,
               shape->component_count * sizeof *saved->components);
    }
}

static bool start_calculation(Interpreter *vm, IrCalculation *entry,
                              const IrInstruction *request) {
    if (!push_frame(vm, &entry->calculation, request, entry)) return false;
    entry->state = CALC_EVALUATING;
    return true;
}

static bool request_calculation(const Sources *sources, Interpreter *vm,
                                const IrInstruction *request) {
    Frame *caller = current_frame(vm);
    IrCalculation *entry = requested_calculation(caller->function->owner, request);
    if (entry->state == CALC_EVALUATED) {
        restore_result(caller, request->result, &entry->saved);
        return true;
    }

    // A speculative let may use a known result, but cannot start a calculation.
    if (vm->mode != EXEC_REQUIRED) return false;
    Token at = request->token;
    const Source *source = &sources->items[at.source_id];
    if (entry->state == CALC_EVALUATING) {
        size_t first = 0;
        while (first < vm->count && vm->frames[first].pending != entry) first++;
        const char *kind = "parameter defaults";
        for (size_t i = first; i < vm->count; i++) {
            const IrCalculation *active = vm->frames[i].pending;
            if (active && (active->calculation.module_constant || active->calculation.field_default))
                kind = "calculation";
        }
        fprintf(stderr, "%s:%zu:%zu: compile-time error: cyclic %s: ",
                source->path, at.line, at.column, kind);
        for (size_t i = first; i < vm->count; i++) {
            const IrCalculation *active = vm->frames[i].pending;
            if (!active) continue;
            print_calculation_name(sources, active);
            fputs(" -> ", stderr);
        }
        print_calculation_name(sources, entry);
        fputc('\n', stderr);
        return false;
    }
    if (vm->count >= FRAME_LIMIT) {
        fprintf(stderr, "%s:%zu:%zu: compile-time error: call depth limit exceeded (%d frames)\n",
                source->path, at.line, at.column, FRAME_LIMIT);
        return false;
    }
    // Pushing the frame can move the array. Do not use caller afterwards.
    return start_calculation(vm, entry, request);
}

static void print_call_trace(const Sources *sources, const Interpreter *vm) {
    size_t i = vm->count;
    size_t shown = 0;
    while (i > 1 && shown < TRACE_LIMIT) {
        const Frame *frame = &vm->frames[--i];
        Token at = frame->call_site;
        const Source *source = &sources->items[at.source_id];
        if (frame->pending) {
            const char *kind = frame->pending->calculation.module_constant ? "constant" : "default";
            fprintf(stderr, "%s:%zu:%zu: note: requested %s '", source->path, at.line, at.column, kind);
            print_calculation_name(sources, frame->pending);
            fputs("' here\n", stderr);
            shown++;
            continue;
        }
        Token name = frame->function->name;
        if (name.kind == TOKEN_FN) {
            name_location(sources, at, "note: called anonymous function here\n");
            shown++;
            continue;
        }
        fprintf(stderr, "%s:%zu:%zu: note: called '", source->path, at.line, at.column);
        write_body_name(sources, frame->function);
        fputs("' here\n", stderr);
        shown++;
    }
    if (i > 1) fprintf(stderr, "note: %zu earlier calls omitted\n", i - 1);
}

// Only ask for the address of a nonempty range. A scalar is its own leaf.
static Value *component_data(Frame *frame, Value *value) {
    if (ir_aggregate(frame->function->owner, value->type))
        return frame->components + value->first;
    return value;
}

static void copy_in_frame(Frame *frame, Value *to, const Value *from) {
    copy_value(frame, to, frame, from);
}

static void construct_aggregate(Frame *frame, const IrInstruction *op) {
    const AggregateType *shape = ir_aggregate(frame->function->owner, op->type);
    Value *result = &frame->values[op->result];
    for (size_t i = 0; i < shape->count; i++) {
        ComponentRange range = shape->ranges[i];
        if (!range.count) continue;
        Value *input = &frame->values[op->arguments[i].index];
        Value *to = frame->components + result->first + range.first;
        memmove(to, component_data(frame, input), range.count * sizeof(Value));
    }
}

static void project_element(Frame *frame, const IrInstruction *op) {
    Value *base = &frame->values[op->operand];
    const AggregateType *shape = ir_aggregate(frame->function->owner, base->type);
    ComponentRange range = shape->ranges[op->position];
    // A unit has no result number. An empty aggregate already has its type.
    if (!range.count) return;
    Value *from = frame->components + base->first + range.first;
    Value *result = &frame->values[op->result];
    memmove(component_data(frame, result), from, range.count * sizeof(Value));
}

// Each iteration fetches from the current frame. Calls can move the array.
static bool interpret_ir(const Sources *sources, Interpreter *vm, SavedValue *result) {
    const char *phase = vm->mode == EXEC_RUNTIME ? "runtime" : "compile-time";
    if (vm->mode == EXEC_PROBE) phase = NULL;
    while (vm->count > 0) {
        Frame *frame = current_frame(vm);
        const IrFunction *program = frame->function;
        Value *values = frame->values;
        Value *locals = frame->locals;
        if (vm->mode != EXEC_RUNTIME) {
            if (vm->remaining == 0) {
                if (!phase) return false;
                const IrFunction *root = vm->frames[0].function;
                Token at = root->name;
                if (root->default_name) at = *root->default_name;
                if (root->initialiser) at = root->initialiser->keyword;
                int limit = vm->frames[0].pending ? REQUIRED_INSTRUCTION_LIMIT
                                                    : CONST_INSTRUCTION_LIMIT;
                fprintf(stderr, "%s:%zu:%zu: compile-time error: instruction limit exceeded (%d)\n",
                        sources->items[at.source_id].path, at.line, at.column, limit);
                return false;
            }
            vm->remaining--;
        }
        IrInstruction instruction = program->instructions[frame->pc++];
        const Source *source = &sources->items[instruction.token.source_id];
        TypeId type = instruction.type;
        uint64_t bits;
        switch (instruction.opcode) {
        case IR_BLOCK:
            continue;
        case IR_BRANCH:
            frame->pc = values[instruction.operand].bits ? instruction.target : instruction.otherwise;
            continue;
        case IR_JUMP:
            frame->pc = instruction.target;
            if (type != TYPE_UNKNOWN) {
                // Pass the value along the edge into the destination block's parameter.
                size_t parameter = program->instructions[frame->pc].result;
                copy_in_frame(frame, &values[parameter], &values[instruction.operand]);
            }
            continue;
        case IR_AGGREGATE:
            construct_aggregate(frame, &instruction);
            continue;
        case IR_PROJECT:
            project_element(frame, &instruction);
            continue;
        case IR_LOAD:
        case IR_STORE: {
            IrLocation loc = instruction.location;
            bool load = instruction.opcode == IR_LOAD;
            Value *local = &locals[loc.slot];
            Value *value = &values[load ? instruction.result : instruction.operand];
            if (!loc.depth) {
                if (load) copy_in_frame(frame, value, local);
                else copy_in_frame(frame, local, value);
            } else if (loc.selection.count) {
                // Empty aggregates have no backing cells to address.
                Value *field = component_data(frame, local) + loc.selection.first;
                Value *data = component_data(frame, value);
                memmove(load ? data : field, load ? field : data,
                        loc.selection.count * sizeof(Value));
            }
            continue;
        }
        case IR_CONST:
            bits = instruction.literal;
            break;
        case IR_CAST:
            values[instruction.result] = cast_integer(values[instruction.operand], type);
            continue;
        case IR_NOT:
            bits = !values[instruction.operand].bits;
            break;
        case IR_BIT_NOT:
            bits = ~values[instruction.operand].bits;
            break;
        case IR_BIT_AND:
            bits = values[instruction.left].bits & values[instruction.right].bits;
            break;
        case IR_BIT_OR:
            bits = values[instruction.left].bits | values[instruction.right].bits;
            break;
        case IR_BIT_XOR:
            bits = values[instruction.left].bits ^ values[instruction.right].bits;
            break;
        case IR_SHL:
        case IR_SHR:
            if (!shift_value(source, instruction, phase, values[instruction.left],
                             values[instruction.right].bits, &bits)) {
                return false;
            }
            break;
        case IR_EQ:
        case IR_NE:
        case IR_LT:
        case IR_LE:
        case IR_GT:
        case IR_GE:
            bits = compare_values(instruction.opcode, values[instruction.left],
                                  values[instruction.right]);
            type = TYPE_BOOL;
            break;
        case IR_NEG:
            bits = 0 - values[instruction.operand].bits;
            break;
        case IR_ADD:
            bits = values[instruction.left].bits + values[instruction.right].bits;
            break;
        case IR_SUB:
            bits = values[instruction.left].bits - values[instruction.right].bits;
            break;
        case IR_MUL:
            bits = values[instruction.left].bits * values[instruction.right].bits;
            break;
        case IR_DIV:
        case IR_REM:
            if (!divide_values(source, instruction, phase, values[instruction.left],
                               values[instruction.right], &values[instruction.result])) {
                return false;
            }
            continue;
        case IR_LINUX_SYSCALL: {
            if (!phase) return false;
            Token at = instruction.token;
            fprintf(stderr, "%s:%zu:%zu: %s error: Linux system calls require native execution\n",
                    source->path, at.line, at.column, phase);
            return false;
        }
        case IR_UNAVAILABLE: {
            if (!phase) return false;
            Token at = instruction.token;
            fprintf(stderr, "%s:%zu:%zu: compile-time error: ", source->path, at.line, at.column);
            if (is_assignment_operator(at.kind)) {
                fputs("external storage is unavailable for assignment\n", stderr);
            } else {
                fputs("value of '", stderr);
                fwrite(&source->bytes[at.start], 1, at.length, stderr);
                fputs("' is unavailable during compilation\n", stderr);
            }
            return false;
        }
        case IR_MODULE_CONST:
        case IR_DEFAULT:
        case IR_FIELD_DEFAULT:
            if (!request_calculation(sources, vm, &instruction)) return false;
            continue;
        case IR_FUNCTION_REF:
            values[instruction.result] = function_value(type, instruction.function_index);
            continue;

        case IR_CALL:
        case IR_CALL_INDIRECT: {
            const IrProgram *owner = program->owner;
            size_t index = instruction.function_index;
            if (instruction.opcode == IR_CALL_INDIRECT) {
                Value target = values[instruction.operand];
                if (target.type != instruction.callee_type ||
                    target.bits >= owner->function_count ||
                    owner->functions[target.bits].signature_id != target.type) {
                    fputs("IR error: invalid indirect call destination\n", stderr);
                    return false;
                }
                index = (size_t)target.bits;
            }

            const IrFunction *callee = &owner->functions[index];
            if (callee->implementation == IMPL_EXTERNAL) {
                if (!phase) return false;
                Token at = instruction.token;
                fprintf(stderr, "%s:%zu:%zu: %s error: external call requires native execution\n",
                        source->path, at.line, at.column, phase);
                if (callee->external_ava) {
                    // An indirect call can be written as an expression such as relay()(21).
                    Token name = instruction.opcode == IR_CALL_INDIRECT ? callee->name : at;
                    note_ava_provider(sources, name, callee->external_ava);
                }
                return false;
            }
            if (vm->count >= FRAME_LIMIT) {
                if (!phase) return false;
                Token at = instruction.token;
                fprintf(stderr, "%s:%zu:%zu: %s error: call depth limit exceeded (%d frames)\n",
                        source->path, at.line, at.column, phase, FRAME_LIMIT);
                return false;
            }
            if (callee->count == 0) {
                fputs("IR error: missing body for interpreter call\n", stderr);
                return false;
            }
            if (!push_frame(vm, callee, &instruction, NULL)) return false;
            continue;
        }
        case IR_RETURN: {
            Value returned = {.type = TYPE_UNIT};
            if (type != TYPE_UNIT) returned = values[instruction.operand];
            size_t destination = frame->return_destination;
            IrCalculation *entry = frame->pending;

            if (entry) {
                if (!save_result(frame, returned, &entry->saved)) return false;
                entry->state = CALC_EVALUATED;
            } else if (vm->count == 1) {
                // A local const, a let probe or the result of the program.
                if (!save_result(frame, returned, result)) return false;
            } else if (destination != IR_NO_VALUE) {
                // Copy while the callee still owns the returned components.
                Frame *caller = &vm->frames[vm->count - 2];
                copy_value(caller, &caller->values[destination], frame, &returned);
            }

            pop_frame(vm);
            if (!vm->count) return true;
            if (entry) restore_result(current_frame(vm), destination, &entry->saved);
            continue;
        }
        default:
            abort();
        }
        values[instruction.result] = make_value(type, bits);
    }
    abort();
}

static bool execute_program(const Sources *sources, const IrFunction *program,
                            SavedValue *result) {
    Interpreter vm = {.mode = EXEC_RUNTIME, .remaining = CONST_INSTRUCTION_LIMIT};
    if (program->initialiser) {
        vm.mode = probing_let(program) ? EXEC_PROBE : EXEC_REQUIRED;
    }

    bool ok = push_frame(&vm, program, NULL, NULL);
    if (ok) {
        ok = interpret_ir(sources, &vm, result);
        if (!ok && vm.mode == EXEC_PROBE) {
            *result = (SavedValue){0};
            ok = true;
        }
    }
    if (!ok) print_call_trace(sources, &vm);
    while (vm.count > 0) pop_frame(&vm);
    free(vm.frames);
    return ok;
}

// Lowering the checked tree to IR ============================================
//
// A binding can denote a known constant, an instruction result or a mutable
// slot. Keep track of which paths can reach the next instruction.

static bool emit_ir(IrFunction *program, IrInstruction instruction) {
    if (program->count == program->capacity) {
        if (program->capacity > SIZE_MAX / sizeof instruction / 2) {
            fputs("IR program is too large\n", stderr);
            return false;
        }

        size_t capacity = program->capacity == 0 ? 8 : program->capacity * 2;
        IrInstruction *instructions = realloc(program->instructions,
                                              capacity * sizeof instruction);
        if (instructions == NULL) {
            perror("realloc");
            return false;
        }
        program->instructions = instructions;
        program->capacity = capacity;
    }

    program->instructions[program->count] = instruction;
    program->count++;
    return true;
}

typedef struct {
    size_t condition;
    size_t last_break;
} Loop;

typedef enum {
    LOWER_EVALUATION,
    LOWER_INITIALISER,
    LOWER_DEFAULT,
    LOWER_MODULE_CONSTANT,
    LOWER_RUNTIME
} LoweringPurpose;

typedef struct {
    const Source *source;
    const Function *function;
    LoweringPurpose purpose;
    const IrProgram *resolved; // Available after all module constants and defaults finish.
    IrFunction *program;
    Loop *loop;
    const SavedValue *constants;
    // Indexed by binding ID. A let names a result, a var names a slot.
    size_t *locations;
    bool terminated; // No path falls through the expression being lowered.
} Lowering;

// Private to lowering. SIZE_MAX already means an unavailable binding.
static const size_t LOWERED_UNIT = SIZE_MAX - 1;

static IrArgument lowered_argument(size_t result) {
    if (result == LOWERED_UNIT) return (IrArgument){.kind = IR_ARGUMENT_UNIT};
    return value_argument(result);
}

static IrOpcode binary_opcode(TokenKind kind) {
    switch (kind) {
    case TOKEN_PLUS: case TOKEN_PLUS_ASSIGN:               return IR_ADD;
    case TOKEN_MINUS: case TOKEN_MINUS_ASSIGN:             return IR_SUB;
    case TOKEN_STAR: case TOKEN_STAR_ASSIGN:               return IR_MUL;
    case TOKEN_SLASH: case TOKEN_SLASH_ASSIGN:             return IR_DIV;
    case TOKEN_PERCENT: case TOKEN_PERCENT_ASSIGN:         return IR_REM;
    case TOKEN_BIT_AND: case TOKEN_BIT_AND_ASSIGN:         return IR_BIT_AND;
    case TOKEN_BIT_OR: case TOKEN_BIT_OR_ASSIGN:           return IR_BIT_OR;
    case TOKEN_BIT_XOR: case TOKEN_BIT_XOR_ASSIGN:         return IR_BIT_XOR;
    case TOKEN_SHIFT_LEFT: case TOKEN_SHIFT_LEFT_ASSIGN:   return IR_SHL;
    case TOKEN_SHIFT_RIGHT: case TOKEN_SHIFT_RIGHT_ASSIGN: return IR_SHR;
    case TOKEN_EQUAL:                                      return IR_EQ;
    case TOKEN_NOT_EQUAL:                                  return IR_NE;
    case TOKEN_LESS:                                       return IR_LT;
    case TOKEN_LESS_EQUAL:                                 return IR_LE;
    case TOKEN_GREATER:                                    return IR_GT;
    case TOKEN_GREATER_EQUAL:                              return IR_GE;
    default: return IR_UNSUPPORTED;
    }
}

static bool emit_result(IrFunction *program, IrInstruction instruction, size_t *result) {
    // Unit instructions still run, but define no numbered result.
    if (instruction.type == TYPE_UNIT) {
        instruction.result = IR_NO_VALUE;
        if (!emit_ir(program, instruction)) return false;
        *result = LOWERED_UNIT;
        return true;
    }

    instruction.result = program->value_count;
    if (!emit_ir(program, instruction)) {
        return false;
    }
    *result = instruction.result;
    program->value_count++;
    return true;
}

static bool lower_block(Lowering *lowering, const Block *block, size_t *result);

static bool lower_expression(Lowering *lowering, size_t index, size_t *result);

static bool start_block(Lowering *lowering, TypeId type, size_t *result) {
    lowering->terminated = false;
    IrInstruction label = {.opcode = IR_BLOCK, .type = type};
    if (type == TYPE_UNKNOWN) {
        label.result = IR_NO_VALUE;
        if (!emit_ir(lowering->program, label)) return false;
        if (result) *result = LOWERED_UNIT;
        return true;
    }
    return emit_result(lowering->program, label, result);
}

static bool jump_to_join(Lowering *lowering, TypeId type, size_t value, size_t *jump) {
    *jump = lowering->program->count;
    IrInstruction instruction = {.opcode = IR_JUMP, .type = type};
    instruction.operand = type == TYPE_UNKNOWN ? IR_NO_VALUE : value;
    return emit_ir(lowering->program, instruction);
}

// Each branch that falls through jumps to the same continuation. When the
// if produces a value, that jump supplies the continuation's parameter.
static bool lower_if (Lowering *lowering, size_t index, size_t *result) {
    const Expression *node = &lowering->function->expressions.nodes[index];
    IrFunction *program = lowering->program;
    size_t condition;
    if (!lower_expression(lowering, node->condition_index, &condition)) return false;
    if (lowering->terminated) return true;

    // Keep indices because emitting an instruction can move the array.
    size_t branch = program->count;
    IrInstruction test = {.opcode = IR_BRANCH, .operand = condition, .token = node->token};
    if (!emit_ir(program, test)) return false;

    TypeId join_type = TYPE_UNKNOWN;
    // A unit join carries no block argument.
    if (node->type != TYPE_UNIT && expression_flow(lowering->function, index) == FLOW_VALUE) {
        join_type = node->type;
    }

    program->instructions[branch].target = program->count;
    if (!start_block(lowering, TYPE_UNKNOWN, NULL)) return false;
    size_t then_value = 0;
    if (!lower_expression(lowering, node->then_index, &then_value)) return false;
    bool then_returns = lowering->terminated;
    size_t then_jump = 0;
    if (!then_returns && !jump_to_join(lowering, join_type, then_value, &then_jump)) return false;

    program->instructions[branch].otherwise = program->count;
    size_t else_jump = 0;
    bool else_returns = false;
    if (node->has_else) {
        if (!start_block(lowering, TYPE_UNKNOWN, NULL)) return false;
        size_t else_value = 0;
        if (!lower_expression(lowering, node->else_index, &else_value)) return false;
        else_returns = lowering->terminated;
        if (!else_returns && !jump_to_join(lowering, join_type, else_value, &else_jump)) return false;
    }

    if (then_returns && else_returns) return true;

    size_t join = program->count;
    if (!then_returns) program->instructions[then_jump].target = join;
    if (node->has_else && !else_returns) program->instructions[else_jump].target = join;
    return start_block(lowering, join_type, result);
}

static bool lower_logical(Lowering *lowering, const Expression *node, size_t *result) {
    IrFunction *program = lowering->program;
    size_t left;
    if (!lower_expression(lowering, node->left, &left)) return false;
    if (lowering->terminated) return true;

    size_t branch = program->count;
    IrInstruction test = {.opcode = IR_BRANCH, .operand = left, .token = node->token};
    if (!emit_ir(program, test)) return false;

    // When we skip the right operand, the left value is already the answer.
    size_t skip = program->count;
    if (!start_block(lowering, TYPE_UNKNOWN, NULL)) return false;
    size_t skip_jump;
    if (!jump_to_join(lowering, TYPE_BOOL, left, &skip_jump)) return false;

    size_t evaluate = program->count;
    bool is_and = node->token.kind == TOKEN_AND;
    program->instructions[branch].target = is_and ? evaluate : skip;
    program->instructions[branch].otherwise = is_and ? skip : evaluate;
    if (!start_block(lowering, TYPE_UNKNOWN, NULL)) return false;
    size_t right;
    if (!lower_expression(lowering, node->right, &right)) return false;
    size_t right_jump = 0;
    if (!lowering->terminated && !jump_to_join(lowering, TYPE_BOOL, right, &right_jump)) {
        return false;
    }

    size_t join = program->count;
    program->instructions[skip_jump].target = join;
    if (!lowering->terminated) program->instructions[right_jump].target = join;
    return start_block(lowering, TYPE_BOOL, result);
}

// Build from the saved leaves. No initialiser expression runs a second time.
static bool emit_saved(IrFunction *body, Token at, Value value, const Value *components,
                       size_t *result) {
    if (value.type == TYPE_UNIT) {
        *result = LOWERED_UNIT;
        return true;
    }

    IrInstruction op = {.type = value.type, .token = at};
    const AggregateType *shape = ir_aggregate(body->owner, value.type);
    if (shape) {
        op.opcode = IR_AGGREGATE;
        op.argument_count = shape->count;
        if (shape->count) {
            op.arguments = calloc(shape->count, sizeof *op.arguments);
            if (!op.arguments) {
                perror("calloc");
                return false;
            }
        }
        for (size_t i = 0; i < shape->count; i++) {
            Value item = saved_element(body->owner->types, components, value, shape, i);
            size_t child;
            if (!emit_saved(body, at, item, components, &child)) {
                free(op.arguments);
                return false;
            }
            op.arguments[i] = lowered_argument(child);
        }
    } else if (ir_signature(body->owner, value.type)) {
        op.opcode = IR_FUNCTION_REF;
        op.function_index = (size_t)value.bits;
    } else if (value.type == TYPE_BOOL || is_integer(value.type)) {
        op.opcode = IR_CONST;
        op.literal = value.bits;
    } else {
        fputs("IR error: invalid saved value\n", stderr);
        return false;
    }
    if (emit_result(body, op, result)) return true;
    free(op.arguments);
    return false;
}

// Expand while lowering. Branches and later values then get their final
// numbers from the same code that handles a source aggregate.
static bool lower_request(Lowering *lowering, IrInstruction request, size_t *result) {
    if (!lowering->resolved)
        return emit_result(lowering->program, request, result);

    const IrCalculation *entry = requested_calculation(lowering->resolved, &request);
    if (entry->state != CALC_EVALUATED || entry->saved.value.type != request.type) {
        fputs("IR error: missing or mistyped calculation result\n", stderr);
        return false;
    }
    return emit_saved(lowering->program, request.token, entry->saved.value,
                      entry->saved.components, result);
}

static bool lower_binding_read(Lowering *lowering, size_t index, Token at, size_t *result) {
    const Binding *binding = &lowering->function->bindings.items[index];
    IrInstruction instruction = {.type = binding->type, .token = at};
    size_t location = lowering->locations[index];
    if (location == SIZE_MAX && lowering->constants && binding->calculation) {
        const SavedValue *saved = &lowering->constants[binding->calculation - 1];
        if (saved->value.type != TYPE_UNKNOWN) {
            Value value = saved_binding(lowering->program->owner->types, saved, binding);
            return emit_saved(lowering->program, at, value, saved->components, result);
        }
    }
    if (location == SIZE_MAX) {
        // Only an executed read requires the value.
        instruction.opcode = IR_UNAVAILABLE;
        return emit_result(lowering->program, instruction, result);
    }
    // An available unit binding has no slot, even if it is mutable.
    if (!binding->is_mutable || location == LOWERED_UNIT) {
        *result = location;
        return true;
    }
    instruction.opcode = IR_LOAD;
    instruction.location.slot = location;
    return emit_result(lowering->program, instruction, result);
}

static bool lower_linux_syscall(Lowering *lowering, const Expression *node, size_t *result) {
    IrFunction *caller = lowering->program;
    IrInstruction request = {
        .opcode = IR_LINUX_SYSCALL,
        .type = TYPE_I64,
        .token = node->token,
        .argument_count = node->ordinary_argument_count - 1
    };

    // The checker guarantees one fixed argument, even when supplied by name.
    size_t number = node->arguments[0].value_index;
    if (!lower_expression(lowering, number, &request.operand)) return false;
    if (lowering->terminated) return true;

    if (request.argument_count > 0) {
        request.arguments = calloc(request.argument_count, sizeof *request.arguments);
        if (!request.arguments) {
            perror("calloc");
            return false;
        }
    }

    for (size_t i = 0; i < request.argument_count; i++) {
        const Argument *argument = &node->arguments[i + 1];
        size_t value;
        bool ok = lower_expression(lowering, argument->value_index, &value);
        if (!ok || lowering->terminated) {
            free(request.arguments);
            return ok;
        }

        // Widen the completed result, preserving the argument's source location.
        const Expression *expr = &lowering->function->expressions.nodes[argument->value_index];
        if (expr->type != argument->word_type) {
            IrInstruction cast = {
                .opcode = IR_CAST, .operand = value,
                .type = argument->word_type, .token = expr->token
            };
            if (!emit_result(caller, cast, &value)) {
                free(request.arguments);
                return false;
            }
        }
        request.arguments[i] = value_argument(value);
    }

    // Successful emission transfers ownership to the caller's IR.
    if (emit_result(caller, request, result)) return true;
    free(request.arguments);
    return false;
}

static bool lower_call(Lowering *lowering, const Expression *node, size_t *result) {
    IrFunction *caller = lowering->program;
    // A later const cannot force an earlier ordinary let call.
    if (probing_let(caller)) {
        IrInstruction unknown = {.opcode = IR_UNAVAILABLE, .type = node->type,
                                 .token = node->token};
        return emit_result(caller, unknown, result);
    }
    IrInstruction call = {.type = node->type, .token = node->token};
    if (node->is_indirect) {
        // Save the destination before an argument can change its binding.
        call.opcode = IR_CALL_INDIRECT;
        if (!lower_expression(lowering, node->callee_index, &call.operand)) return false;
        if (lowering->terminated) return true;
        call.callee_type = lowering->function->expressions.nodes[node->callee_index].type;
        const Signature *sig = ir_signature(caller->owner, call.callee_type);
        if (!sig) return false;
        call.argument_count = sig->count;
    } else {
        const IrFunction *callee = &caller->owner->functions[node->function_index];
        if (callee->intrinsic_kind == INTRINSIC_LINUX_SYSCALL)
            return lower_linux_syscall(lowering, node, result);
        call.opcode = IR_CALL;
        call.function_index = node->function_index;
        call.argument_count = callee->parameter_count;
    }
    if (call.argument_count > 0) {
        call.arguments = calloc(call.argument_count, sizeof *call.arguments);
        if (!call.arguments) {
            perror("calloc");
            return false;
        }
    }

    // Save the receiver before an argument can replace the original binding.
    if (node->has_receiver) {
        size_t receiver;
        bool ok = lower_expression(lowering, node->base_index, &receiver);
        if (!ok || lowering->terminated) {
            free(call.arguments);
            return ok;
        }
        call.arguments[0] = lowered_argument(receiver);
    }

    // Visit expressions in source order. Only their results change places.
    for (size_t i = 0; i < node->argument_count; i++) {
        const Argument *argument = &node->arguments[i];
        size_t value;
        bool ok = lower_expression(lowering, argument->value_index, &value);
        if (!ok || lowering->terminated) {
            free(call.arguments);
            return ok;
        }
        call.arguments[argument->parameter_index] = lowered_argument(value);
    }

    // The checker recorded pairs in parameter order. Read after all written arguments.
    for (size_t i = 0; i < node->forwarded_count; i++) {
        ForwardedArgument pair = node->forwarded[i];
        // An implicit read has no written identifier at the call site.
        Token provider = lowering->function->bindings.items[pair.binding_index].name;
        size_t value;
        if (!lower_binding_read(lowering, pair.binding_index, provider, &value)) {
            free(call.arguments);
            return false;
        }
        call.arguments[pair.parameter_index] = lowered_argument(value);
    }

    // Only a direct call can request a default from a declaration.
    for (size_t i = 0; i < call.argument_count; i++) {
        if (call.arguments[i].kind != IR_ARGUMENT_MISSING) continue;
        if (node->is_indirect) {
            free(call.arguments);
            fputs("IR error: missing argument in checked indirect call\n", stderr);
            return false;
        }
        const IrFunction *callee = &caller->owner->functions[node->function_index];
        IrInstruction request = {
            .opcode = IR_DEFAULT,
            .function_index = node->function_index,
            .parameter_index = i,
            .type = callee->parameters[i].type_kind,
            .token = node->token
        };
        size_t value;
        if (!lower_request(lowering, request, &value)) {
            free(call.arguments);
            return false;
        }
        call.arguments[i] = lowered_argument(value);
    }

    // Successful emission transfers the operand array to the caller's IR.
    if (emit_result(caller, call, result)) return true;
    free(call.arguments);
    return false;
}

static bool lower_aggregate(Lowering *lowering, const Expression *node, size_t *result) {
    bool named = node->kind == EXPR_STRUCT;
    size_t supplied_count = named ? node->argument_count : node->tuple.count;
    size_t count = supplied_count;
    const AggregateType *shape = NULL;
    size_t structure_index = 0;
    if (named) {
        const IrProgram *ir = lowering->program->owner;
        const TypeEntry *entry = type_entry(ir->types, node->type);
        if (!entry || entry->kind != KIND_STRUCTURE ||
            entry->index >= ir->types->structure_count) return false;
        structure_index = entry->argument_count ? entry->default_row : entry->index;
        shape = aggregate_for(ir->types, node->type);
        if (!shape) return false;
        count = shape->count;
    }
    IrInstruction op = {
        .opcode = IR_AGGREGATE, .type = node->type, .token = node->token,
        .argument_count = count
    };
    if (count) {
        op.arguments = calloc(count, sizeof *op.arguments);
        if (!op.arguments) {
            perror("calloc");
            return false;
        }
    }

    // Evaluate in written order. Place only the resulting operands in
    // declaration order, using the field positions recorded by the checker.
    for (size_t i = 0; i < supplied_count; i++) {
        size_t child = named ? node->arguments[i].value_index : node->tuple.elements[i];
        size_t position = named ? node->arguments[i].parameter_index : i;
        size_t value;
        bool ok = lower_expression(lowering, child, &value);
        if (!ok || lowering->terminated) {
            free(op.arguments);
            return ok;
        }
        op.arguments[position] = lowered_argument(value);
    }

    // Only omitted fields request a default. An explicit () occupies its slot.
    if (shape && supplied_count < count) {
        for (size_t i = 0; i < count; i++) {
            if (op.arguments[i].kind != IR_ARGUMENT_MISSING) continue;
            IrInstruction request = {
                .opcode = IR_FIELD_DEFAULT, .structure_index = structure_index,
                .position = i, .type = shape->elements[i], .token = node->token
            };
            size_t value;
            if (!lower_request(lowering, request, &value)) {
                free(op.arguments);
                return false;
            }
            op.arguments[i] = lowered_argument(value);
        }
    }

    if (emit_result(lowering->program, op, result)) return true;
    free(op.arguments);
    return false;
}

static bool emit_projection(IrFunction *program, size_t base, size_t position,
                            TypeId type, Token at, size_t *result) {
    IrInstruction field = {
        .opcode = IR_PROJECT, .type = type, .operand = base,
        .position = position, .token = at
    };
    return emit_result(program, field, result);
}

// Use a saved pair once, whether the call was written or generated.
static bool emit_equal_call(IrFunction *body, Token at, size_t method,
                            size_t left, size_t right, size_t *result) {
    IrInstruction call = {
        .opcode = IR_CALL, .type = TYPE_BOOL, .token = at,
        .function_index = method, .argument_count = 2
    };
    call.arguments = calloc(2, sizeof *call.arguments);
    if (!call.arguments) {
        perror("calloc");
        return false;
    }
    call.arguments[0] = lowered_argument(left);
    call.arguments[1] = lowered_argument(right);
    if (!emit_result(body, call, result)) {
        free(call.arguments);
        return false;
    }
    return true;
}

typedef struct {
    size_t last_branch; // Linked through otherwise until the mismatch block exists.
    size_t equal;       // IR_NO_VALUE until the first actual comparison.
} Equality;

// A new test gives us a reason to branch on the previous answer. The
// final answer needs no branch. Neither decision depends on storage size.
static bool continue_equality(Lowering *lowering, Equality *test, Token at) {
    if (test->equal == IR_NO_VALUE) return true;
    IrFunction *program = lowering->program;
    size_t branch = program->count;
    IrInstruction next = {
        .opcode = IR_BRANCH, .operand = test->equal, .token = at,
        .target = branch + 1, .otherwise = test->last_branch
    };
    if (!emit_ir(program, next) || !start_block(lowering, TYPE_UNKNOWN, NULL)) return false;
    test->last_branch = branch;
    test->equal = IR_NO_VALUE;
    return true;
}

// Only tuples expand recursively. Each named field has one operation,
// including a structure whose entire representation occupies zero cells.
static bool compare_fields(Lowering *lowering, Equality *test, const AggregateType *shape,
                           const Structure *decl, Token op, size_t left, size_t right) {
    IrFunction *program = lowering->program;
    for (size_t i = 0; i < shape->count; i++) {
        TypeId type = shape->elements[i];
        if (type == TYPE_UNIT) continue;
        const AggregateType *child = ir_tuple(program->owner, type);
        if (child && !child->needs_test) continue;
        Token at = decl ? decl->fields[i].name : op;
        if (!continue_equality(lowering, test, at)) return false;
        size_t a, b;
        if (!emit_projection(program, left, i, type, at, &a) ||
            !emit_projection(program, right, i, type, at, &b)) return false;
        if (child) {
            if (!compare_fields(lowering, test, child, NULL, at, a, b)) return false;
            continue;
        }
        const TypeEntry *entry = type_entry(program->owner->types, type);
        if (entry && entry->equal_slot) {
            size_t method = entry->equal_slot - 1;
            if (!emit_equal_call(program, at, method, a, b, &test->equal)) return false;
        } else {
            IrInstruction eq = {
                .opcode = IR_EQ, .type = type, .left = a, .right = b, .token = at
            };
            if (!emit_result(program, eq, &test->equal)) return false;
        }
    }
    return true;
}

static bool lower_aggregate_equality(Lowering *lowering, const AggregateType *shape,
                                     const Structure *decl, Token op,
                                     size_t left, size_t right, size_t *result) {
    IrFunction *program = lowering->program;
    Equality test = {.equal = IR_NO_VALUE, .last_branch = SIZE_MAX};
    IrInstruction known = {.opcode = IR_CONST, .type = TYPE_BOOL, .token = op};
    if (!compare_fields(lowering, &test, shape, decl, op, left, right)) return false;
    if (test.equal == IR_NO_VALUE) {
        // Both operands finished. An empty field list has no mismatch.
        known.literal = 1;
        if (!emit_result(program, known, &test.equal)) return false;
    }

    if (test.last_branch != SIZE_MAX) {
        // The final comparison supplies the answer unless an earlier pair differed.
        size_t last, mismatch;
        if (!jump_to_join(lowering, TYPE_BOOL, test.equal, &last)) return false;
        for (size_t i = test.last_branch; i != SIZE_MAX; ) {
            size_t previous = program->instructions[i].otherwise;
            program->instructions[i].otherwise = program->count;
            i = previous;
        }
        known.literal = 0;
        size_t different;
        if (!start_block(lowering, TYPE_UNKNOWN, NULL) ||
            !emit_result(program, known, &different) ||
            !jump_to_join(lowering, TYPE_BOOL, different, &mismatch)) return false;
        program->instructions[last].target = program->count;
        program->instructions[mismatch].target = program->count;
        if (!start_block(lowering, TYPE_BOOL, &test.equal)) return false;
    }

    if (op.kind == TOKEN_NOT_EQUAL) {
        IrInstruction invert = {
            .opcode = IR_NOT, .type = TYPE_BOOL, .operand = test.equal, .token = op
        };
        return emit_result(program, invert, result);
    }
    *result = test.equal;
    return true;
}

// Both operands have already run in source order. A handwritten method
// can do real work, so != must invert its one result.
static bool lower_equal_call(Lowering *lowering, const Expression *node,
                             size_t left, size_t right, size_t *result) {
    IrFunction *body = lowering->program;
    if (!emit_equal_call(body, node->token, node->function_index, left, right, result))
        return false;
    if (node->token.kind == TOKEN_EQUAL) return true;
    IrInstruction invert = {
        .opcode = IR_NOT, .type = TYPE_BOOL, .token = node->token, .operand = *result
    };
    return emit_result(body, invert, result);
}

// Only a chain of static selections rooted in an available var has a slot.
// Computed bases and saved values still need ordinary expression lowering.
static size_t local_field_slot(const Lowering *lowering, const Expression *field,
                               size_t *depth) {
    const Expression *root = field;
    *depth = 0;
    while (root->kind == EXPR_PROJECT) {
        (*depth)++;
        root = &lowering->function->expressions.nodes[root->base_index];
    }
    if (root->kind != EXPR_LEAF || root->token.kind != TOKEN_IDENTIFIER ||
        root->is_module_constant || root->is_function_ref) return SIZE_MAX;

    const Binding *binding = &lowering->function->bindings.items[root->binding_index];
    return binding->is_mutable ? lowering->locations[root->binding_index] : SIZE_MAX;
}

// The tree leads from the selected field to the local. Store the steps in
// the opposite order so that the verifier can start with the local's type.
static bool emit_field_access(Lowering *lowering, const Expression *field, IrOpcode opcode,
                              IrLocation loc, size_t operand, size_t *result) {
    IrFunction *body = lowering->program;
    loc.fields = calloc(loc.depth, sizeof *loc.fields);
    if (!loc.fields) {
        perror("calloc");
        return false;
    }
    const Expression *node = field;
    for (size_t i = loc.depth; i > 0; i--) {
        loc.fields[i - 1] = node->position;
        node = &lowering->function->expressions.nodes[node->base_index];
    }
    if (selected_type(body, loc, &loc.selection) != field->type) {
        fputs("IR error: invalid checked field path\n", stderr);
        free(loc.fields);
        return false;
    }

    // Each emitted instruction owns its path, even in a compound assignment.
    IrInstruction op = {.opcode = opcode, .location = loc, .operand = operand,
                        .type = field->type, .token = field->token};
    bool ok = opcode == IR_STORE ? emit_ir(body, op) : emit_result(body, op, result);
    if (!ok) free(loc.fields);
    return ok;
}

static bool lower_expression(Lowering *lowering, size_t index, size_t *result) {
    const Source *source = lowering->source;
    const Expressions *expressions = &lowering->function->expressions;
    const Expression *node = &expressions->nodes[index];
    IrInstruction instruction = {.type = node->type, .token = node->token};

    if (node->kind == EXPR_TUPLE || node->kind == EXPR_STRUCT)
        return lower_aggregate(lowering, node, result);

    if (node->kind == EXPR_PROJECT) {
        IrLocation loc = {0};
        loc.slot = local_field_slot(lowering, node, &loc.depth);
        if (loc.slot != SIZE_MAX) {
            // A static path has no effects. A computed base must still run below.
            if (node->type == TYPE_UNIT) {
                *result = LOWERED_UNIT;
                return true;
            }
            return emit_field_access(lowering, node, IR_LOAD, loc, IR_NO_VALUE, result);
        }

        size_t base;
        if (!lower_expression(lowering, node->base_index, &base)) return false;
        if (lowering->terminated) return true;
        return emit_projection(lowering->program, base, node->position, node->type,
                               node->token, result);
    }

    if (node->kind == EXPR_UNIT) {
        *result = LOWERED_UNIT;
        return true;
    }

    // Like a written call, an overloaded comparison in a runtime let
    // cannot be forced by a later const.
    if ((node->calls_equality || node->compares_with_calls) && probing_let(lowering->program)) {
        instruction.opcode = IR_UNAVAILABLE;
        return emit_result(lowering->program, instruction, result);
    }

    // Named and anonymous functions use the same reference instruction.
    if (node->is_function_ref || node->kind == EXPR_ANONYMOUS_FUNCTION) {
        instruction.opcode = IR_FUNCTION_REF;
        instruction.function_index = node->function_index;
        return emit_result(lowering->program, instruction, result);
    }

    // Both a bare name and a qualified member can refer to this declaration.
    if (node->is_module_constant) {
        instruction.opcode = IR_MODULE_CONST;
        instruction.constant_index = node->constant_index;
        return lower_request(lowering, instruction, result);
    }

    if (node->kind == EXPR_CALL) {
        if (node->layout_type) {
            if (!node->has_magnitude)
                return declaration_error(source, node->token, "unresolved layout query reached lowering");
            instruction.opcode = IR_CONST;
            instruction.literal = node->magnitude;
            return emit_result(lowering->program, instruction, result);
        }
        return lower_call(lowering, node, result);
    }

    if (node->kind == EXPR_IF) {
        return lower_if(lowering, index, result);
    }

    if (node->kind == EXPR_BLOCK) {
        return lower_block(lowering, &node->block, result);
    }

    if (node->kind == EXPR_LEAF && node->token.kind == TOKEN_IDENTIFIER) {
        return lower_binding_read(lowering, node->binding_index, node->token, result);
    }

    if (node->kind == EXPR_LEAF && node->token.kind == TOKEN_INTEGER) {
        instruction.opcode = IR_CONST;
        instruction.literal = node->magnitude;
    } else if (node->kind == EXPR_LEAF && node->type == TYPE_BOOL &&
               (node->token.kind == TOKEN_TRUE || node->token.kind == TOKEN_FALSE)) {
        instruction.opcode = IR_CONST;
        instruction.literal = node->token.kind == TOKEN_TRUE;
    } else if (node->kind == EXPR_CAST ||
               (node->kind == EXPR_UNARY &&
                (node->token.kind == TOKEN_NOT || node->token.kind == TOKEN_BIT_NOT))) {
        if (node->kind == EXPR_CAST) {
            instruction.opcode = IR_CAST;
        } else {
            instruction.opcode = node->token.kind == TOKEN_NOT ? IR_NOT : IR_BIT_NOT;
        }
        if (!lower_expression(lowering, node->operand, &instruction.operand)) {
            return false;
        }
        if (lowering->terminated) return true;
    } else if (node->kind == EXPR_UNARY && node->token.kind == TOKEN_PLUS) {
        return lower_expression(lowering, node->operand, result);
    } else if (node->kind == EXPR_UNARY && node->token.kind == TOKEN_MINUS) {
        const Expression *operand = &expressions->nodes[node->operand];
        // A signed minimum cannot stand alone as a positive literal.
        if (operand->kind == EXPR_LEAF && operand->token.kind == TOKEN_INTEGER &&
            is_signed_integer(node->type) && operand->magnitude == sign_bit(node->type)) {
            instruction.opcode = IR_CONST;
            instruction.literal = operand->magnitude;
        } else {
            instruction.opcode = IR_NEG;
            if (!lower_expression(lowering, node->operand, &instruction.operand)) {
                return false;
            }
            if (lowering->terminated) return true;
        }
    } else if (node->kind == EXPR_BINARY) {
        if (node->token.kind == TOKEN_AND || node->token.kind == TOKEN_OR) {
            return lower_logical(lowering, node, result);
        }
        instruction.opcode = binary_opcode(node->token.kind);
        if (instruction.opcode == IR_UNSUPPORTED) {
            fprintf(stderr, "%s:%zu:%zu: operator not supported by IR generation yet\n",
                    source->path, node->token.line, node->token.column);
            return false;
        }

        // Comparison suffixes describe the operands. Their result is always bool.
        if (is_comparison(instruction.opcode)) {
            instruction.type = expressions->nodes[node->left].type;
        }
        size_t left, right;
        if (!lower_expression(lowering, node->left, &left)) return false;
        if (lowering->terminated) return true;
        if (!lower_expression(lowering, node->right, &right)) return false;
        if (lowering->terminated) return true;

        if (node->calls_equality)
            return lower_equal_call(lowering, node, left, right, result);

        // A mismatch may skip later tests only after both operands finish.
        const AggregateType *tuple = ir_tuple(lowering->program->owner, instruction.type);
        if (tuple)
            return lower_aggregate_equality(lowering, tuple, NULL, node->token, left, right, result);

        // Only == and != accept unit. Both operands have now finished.
        if (instruction.type == TYPE_UNIT) {
            IrInstruction known = {
                .opcode = IR_CONST, .type = TYPE_BOOL,
                .literal = instruction.opcode == IR_EQ, .token = node->token
            };
            return emit_result(lowering->program, known, result);
        }
        instruction.left = left;
        instruction.right = right;
    } else {
        fprintf(stderr, "%s:%zu:%zu: expression not supported by IR generation yet\n",
                source->path, node->token.line, node->token.column);
        return false;
    }

    return emit_result(lowering->program, instruction, result);
}

static bool emit_store(IrFunction *program, size_t slot, size_t value, Token token) {
    IrInstruction store = {
        .opcode = IR_STORE,
        .type = program->local_types[slot],
        .location.slot = slot,
        .operand = value,
        .token = token
    };
    return emit_ir(program, store);
}

static bool lower_binding(Lowering *lowering, size_t index, size_t value) {
    const Binding *binding = &lowering->function->bindings.items[index];
    if (!binding->is_mutable || binding->type == TYPE_UNIT) {
        lowering->locations[index] = value;
        return true;
    }
    IrFunction *program = lowering->program;
    size_t slot = program->local_count++;
    program->local_types[slot] = binding->type;
    lowering->locations[index] = slot;
    return emit_store(program, slot, value, binding->keyword);
}

// In a required calculation the assignment must have access to every
// destination, including a unit binding that needs no physical store.
static bool pattern_available(const Lowering *lowering, size_t index) {
    const Expression *node = &lowering->function->expressions.nodes[index];
    if (is_discard(lowering->source, node)) return true;
    if (node->kind == EXPR_LEAF)
        return lowering->locations[node->binding_index] != SIZE_MAX;
    for (size_t i = 0; i < node->tuple.count; i++)
        if (!pattern_available(lowering, node->tuple.elements[i])) return false;
    return true;
}

// The whole right side has run. Project from that saved value whether we
// are creating bindings or writing into existing storage.
static bool lower_pattern(Lowering *lowering, size_t index, size_t value, bool assign) {
    const Expression *nodes = lowering->function->expressions.nodes;
    const Expression *node = &nodes[index];
    if (node->kind == EXPR_LEAF) {
        size_t binding = node->binding_index;
        if (!assign) return lower_binding(lowering, binding, value);
        return node->type == TYPE_UNIT ||
               emit_store(lowering->program, lowering->locations[binding], value, node->token);
    }

    for (size_t i = 0; i < node->tuple.count; i++) {
        size_t child = node->tuple.elements[i];
        const Expression *part = &nodes[child];
        if (is_discard(lowering->source, part)) continue;
        size_t field = LOWERED_UNIT;
        if (part->type != TYPE_UNIT &&
            !emit_projection(lowering->program, value, i, part->type, part->token, &field))
            return false;
        if (!lower_pattern(lowering, child, field, assign)) return false;
    }
    return true;
}

static bool lower_declaration(Lowering *lowering, const Statement *statement) {
    Token keyword = statement->keyword;
    // A nested const still runs when its enclosing calculation reaches it.
    if (lowering->purpose != LOWER_EVALUATION &&
        keyword.kind == TOKEN_CONST && statement->calculation) return true;

    size_t value;
    if (!lower_expression(lowering, statement->value_index, &value)) return false;
    if (lowering->terminated) return true;

    // Probing a let cannot create private storage for a runtime variable.
    if (keyword.kind == TOKEN_VAR && probing_let(lowering->program)) {
        IrInstruction unavailable = {.opcode = IR_UNAVAILABLE, .type = TYPE_BOOL, .token = keyword};
        size_t unused;
        return emit_result(lowering->program, unavailable, &unused);
    }
    if (statement->has_pattern)
        return lower_pattern(lowering, statement->target_index, value, false);
    return lower_binding(lowering, statement->binding_index, value);
}

// The interpreter diagnoses the write only if this instruction is reached.
static bool unavailable_assignment(Lowering *lowering, Token op, TypeId type) {
    IrInstruction unavailable = {.opcode = IR_UNAVAILABLE, .type = type, .token = op};
    size_t unused;
    return emit_result(lowering->program, unavailable, &unused);
}

static bool lower_assignment(Lowering *lowering, const Statement *statement) {
    const Expression *target = &lowering->function->expressions.nodes[statement->target_index];
    Token op = statement->assignment_operator;
    size_t value;

    // Plain assignment reads no old operand. Today's field paths are static,
    // so finding the destination after evaluating the right side is harmless.
    if (op.kind == TOKEN_ASSIGN) {
        if (!lower_expression(lowering, statement->value_index, &value)) return false;
        if (lowering->terminated) return true;
        if (statement->has_pattern) {
            if (!pattern_available(lowering, statement->target_index))
                return unavailable_assignment(lowering, op, target->type);
            return lower_pattern(lowering, statement->target_index, value, true);
        }
    }

    IrLocation loc = {0};
    if (target->kind == EXPR_PROJECT)
        loc.slot = local_field_slot(lowering, target, &loc.depth);
    else
        loc.slot = lowering->locations[target->binding_index];
    if (loc.slot == SIZE_MAX) return unavailable_assignment(lowering, op, target->type);

    // A unit destination has no payload. Its right side has already run.
    if (target->type == TYPE_UNIT) return true;

    if (op.kind != TOKEN_ASSIGN) {
        // Read the old value before evaluating the right operand.
        IrInstruction operation = {
            .opcode = binary_opcode(op.kind),
            .type = target->type,
            .token = op
        };
        if (loc.depth) {
            if (!emit_field_access(lowering, target, IR_LOAD, loc, IR_NO_VALUE, &operation.left))
                return false;
        } else if (!lower_expression(lowering, statement->target_index, &operation.left)) {
            return false;
        }
        if (!lower_expression(lowering, statement->value_index, &operation.right)) {
            return false;
        }
        if (lowering->terminated) return true;
        if (!emit_result(lowering->program, operation, &value)) {
            return false;
        }
    }
    if (loc.depth)
        return emit_field_access(lowering, target, IR_STORE, loc, value, NULL);
    return emit_store(lowering->program, loc.slot, value, op);
}

static bool emit_return(Lowering *lowering, size_t value) {
    IrInstruction ret = {
        .opcode = IR_RETURN,
        .type = lowering->program->result_kind
    };
    ret.operand = value == LOWERED_UNIT ? IR_NO_VALUE : value;
    if (!emit_ir(lowering->program, ret)) {
        return false;
    }
    lowering->terminated = true;
    return true;
}

// A return or outer loop exit in a let belongs to the enclosing program.
// If the probe reaches it, the expression cannot supply a known value.
static bool probe_exit(Lowering *lowering, Token keyword) {
    IrInstruction exit = {
        .opcode = IR_UNAVAILABLE,
        .type = lowering->program->result_kind,
        .token = keyword
    };
    size_t value;
    return emit_result(lowering->program, exit, &value) && emit_return(lowering, value);
}

static bool emit_jump(IrFunction *program, size_t target) {
    IrInstruction jump = {.opcode = IR_JUMP, .target = target, .operand = IR_NO_VALUE};
    return emit_ir(program, jump);
}

// The condition is the target of continue. Patch breaks once we know the
// first instruction after the loop.
static bool lower_while(Lowering *lowering, const Statement *statement) {
    IrFunction *program = lowering->program;
    if (!emit_jump(program, program->count + 1)) return false;
    size_t condition_block = program->count;
    if (!start_block(lowering, TYPE_UNKNOWN, NULL)) return false;

    size_t condition;
    if (!lower_expression(lowering, statement->condition_index, &condition)) return false;
    if (lowering->terminated) return true;

    size_t branch = program->count;
    IrInstruction test = {.opcode = IR_BRANCH, .operand = condition, .target = branch + 1};
    if (!emit_ir(program, test)) return false;
    if (!start_block(lowering, TYPE_UNKNOWN, NULL)) return false;

    Loop loop = {.condition = condition_block, .last_break = SIZE_MAX};
    Loop *outer = lowering->loop;
    lowering->loop = &loop;
    size_t discarded;
    bool ok = lower_expression(lowering, statement->body_index, &discarded);
    lowering->loop = outer;
    if (!ok) return false;
    if (!lowering->terminated && !emit_jump(program, condition_block)) return false;

    size_t exit_block = program->count;
    program->instructions[branch].otherwise = exit_block;
    // Until the exit is known, each break points to the previous break.
    size_t jump = loop.last_break;
    while (jump != SIZE_MAX) {
        size_t previous = program->instructions[jump].target;
        program->instructions[jump].target = exit_block;
        jump = previous;
    }
    return start_block(lowering, TYPE_UNKNOWN, NULL);
}

static bool lower_block(Lowering *lowering, const Block *block, size_t *result) {
    for (size_t i = 0; i < block->count; i++) {
        const Statement *statement = &block->statements[i];
        size_t value;
        switch (statement->kind) {
        case STMT_DECLARATION:
            if (!lower_declaration(lowering, statement)) return false;
            break;
        case STMT_ASSIGNMENT:
            if (!lower_assignment(lowering, statement)) return false;
            break;
        case STMT_WHILE:
            if (!lower_while(lowering, statement)) return false;
            break;
        case STMT_BREAK: {
            if (!lowering->loop) return probe_exit(lowering, statement->keyword);
            size_t jump = lowering->program->count;
            if (!emit_jump(lowering->program, lowering->loop->last_break)) return false;
            lowering->loop->last_break = jump;
            lowering->terminated = true;
            return true;
        }
        case STMT_CONTINUE:
            if (!lowering->loop) return probe_exit(lowering, statement->keyword);
            lowering->terminated = true;
            return emit_jump(lowering->program, lowering->loop->condition);
        case STMT_EXPRESSION:
        case STMT_DISCARD:
            if (!lower_expression(lowering, statement->value_index, &value)) return false;
            break;
        case STMT_RESULT:
            // A final expression supplies a value to the enclosing expression.
            return lower_expression(lowering, statement->value_index, result);
        case STMT_RETURN:
            if (lowering->program->initialiser) return probe_exit(lowering, statement->keyword);
            if (!lower_expression(lowering, statement->value_index, &value)) return false;
            if (lowering->terminated) return true;
            return emit_return(lowering, value);
        default:
            fprintf(stderr, "%s:%zu:%zu: statement not supported by IR generation yet\n",
                    lowering->source->path, statement->keyword.line, statement->keyword.column);
            return false;
        }
        if (lowering->terminated) return true;
    }

    // Reaching the end without a final expression supplies unit.
    *result = LOWERED_UNIT;
    return true;
}

static bool lower_parameters(Lowering *lowering) {
    IrFunction *ir = lowering->program;
    // The implementation owns the bindings, including a local var self.
    // The call header only describes the arguments visible to callers.
    // Define every incoming value before emitting any stores.
    for (size_t i = 0; i < ir->parameter_count; i++) {
        const Parameter *parameter = &lowering->function->parameters[i];
        IrInstruction input = {
            .opcode = IR_PARAM,
            .parameter_index = i,
            .type = parameter->type_kind,
            .token = parameter->name
        };
        if (!emit_result(ir, input, &lowering->locations[i])) return false;
    }

    for (size_t i = 0; i < ir->parameter_count; i++) {
        const Parameter *parameter = &lowering->function->parameters[i];
        if (!parameter->is_mutable || parameter->type_kind == TYPE_UNIT) continue;

        size_t incoming = lowering->locations[i];
        size_t slot = ir->local_count++;
        ir->local_types[slot] = parameter->type_kind;
        if (!emit_store(ir, slot, incoming, parameter->name)) return false;
        lowering->locations[i] = slot;
    }
    return true;
}

static bool emit_literal(Lowering *lowering, TypeId type, uint64_t bits, size_t *result) {
    IrInstruction op = {
        .opcode = IR_CONST, .type = type, .literal = bits,
        .token = lowering->function->intrinsic_name
    };
    return emit_result(lowering->program, op, result);
}

static bool emit_binary(Lowering *lowering, IrOpcode opcode, TypeId type,
                        size_t left, size_t right, size_t *result) {
    IrInstruction op = {
        .opcode = opcode, .type = type, .left = left, .right = right,
        .token = lowering->function->intrinsic_name
    };
    return emit_result(lowering->program, op, result);
}

static bool emit_pop_count32(Lowering *lowering, size_t x, size_t *result) {
    size_t shift, mask, upper, lower, pairs, nibbles, sum, bytes, factor, product;

    // Count the ones in each pair.
    if (!emit_literal(lowering, TYPE_USIZE, 1, &shift) ||
        !emit_binary(lowering, IR_SHR, TYPE_U32, x, shift, &upper) ||
        !emit_literal(lowering, TYPE_U32, 0x55555555, &mask) ||
        !emit_binary(lowering, IR_BIT_AND, TYPE_U32, upper, mask, &lower) ||
        !emit_binary(lowering, IR_SUB, TYPE_U32, x, lower, &pairs)) return false;

    // Add neighbouring pair counts.
    if (!emit_literal(lowering, TYPE_U32, 0x33333333, &mask) ||
        !emit_binary(lowering, IR_BIT_AND, TYPE_U32, pairs, mask, &lower) ||
        !emit_literal(lowering, TYPE_USIZE, 2, &shift) ||
        !emit_binary(lowering, IR_SHR, TYPE_U32, pairs, shift, &upper) ||
        !emit_binary(lowering, IR_BIT_AND, TYPE_U32, upper, mask, &upper) ||
        !emit_binary(lowering, IR_ADD, TYPE_U32, lower, upper, &nibbles)) return false;

    // Keep one count per byte.
    if (!emit_literal(lowering, TYPE_USIZE, 4, &shift) ||
        !emit_binary(lowering, IR_SHR, TYPE_U32, nibbles, shift, &upper) ||
        !emit_binary(lowering, IR_ADD, TYPE_U32, nibbles, upper, &sum) ||
        !emit_literal(lowering, TYPE_U32, 0x0f0f0f0f, &mask) ||
        !emit_binary(lowering, IR_BIT_AND, TYPE_U32, sum, mask, &bytes)) return false;

    // The high byte of the wrapping product holds the total.
    return emit_literal(lowering, TYPE_U32, 0x01010101, &factor)
        && emit_binary(lowering, IR_MUL, TYPE_U32, bytes, factor, &product)
        && emit_literal(lowering, TYPE_USIZE, 24, &shift)
        && emit_binary(lowering, IR_SHR, TYPE_U32, product, shift, result);
}

static bool emit_cast(Lowering *lowering, size_t value, TypeId type, size_t *result) {
    IrInstruction cast = {
        .opcode = IR_CAST, .type = type, .operand = value,
        .token = lowering->function->intrinsic_name
    };
    return emit_result(lowering->program, cast, result);
}

static bool emit_pop_count64(Lowering *lowering, size_t bits, size_t *result) {
    size_t low, shift, shifted, high, low_count, high_count;
    return emit_cast(lowering, bits, TYPE_U32, &low)
        && emit_literal(lowering, TYPE_USIZE, 32, &shift)
        && emit_binary(lowering, IR_SHR, TYPE_U64, bits, shift, &shifted)
        && emit_cast(lowering, shifted, TYPE_U32, &high)
        && emit_pop_count32(lowering, low, &low_count)
        && emit_pop_count32(lowering, high, &high_count)
        && emit_binary(lowering, IR_ADD, TYPE_U32, low_count, high_count, result);
}

// A saved Equal.equal needs an address. Its two immutable parameters
// feed the same IR operations we use for the operator.
static bool lower_equal_function(Lowering *lowering) {
    size_t values[2], result;
    lowering->locations = values;
    if (!lower_parameters(lowering)) return false;
    IrFunction *ir = lowering->program;
    TypeId type = ir->parameters[0].type_kind;
    Token op = lowering->function->name;
    op.kind = TOKEN_EQUAL;
    const AggregateType *shape = ir_aggregate(ir->owner, type);
    if (shape) {
        const Structure *decl = lowering->function->derived;
        if (decl) op = decl->name;
        if (!lower_aggregate_equality(lowering, shape, decl, op, values[0], values[1], &result))
            return false;
    } else {
        IrInstruction test = {.opcode = IR_EQ, .type = type, .token = op,
                              .left = values[0], .right = values[1]};
        if (type == TYPE_UNIT)
            test = (IrInstruction){.opcode = IR_CONST, .type = TYPE_BOOL, .literal = 1, .token = op};
        if (!emit_result(ir, test, &result)) return false;
    }
    return emit_return(lowering, result);
}

static bool lower_intrinsic(Lowering *lowering) {
    const Function *fn = lowering->function;
    if (fn->intrinsic_kind == INTRINSIC_EQUAL) return lower_equal_function(lowering);
    if (fn->intrinsic_kind != INTRINSIC_POP_COUNT)
        return declaration_error(lowering->source, fn->intrinsic_name,
                               "unsupported intrinsic");

    TypeId type = fn->parameters[0].type_kind;
    IrInstruction input = {
        .opcode = IR_PARAM, .parameter_index = 0,
        .type = type, .token = fn->parameters[0].name
    };
    size_t bits, count;
    if (!emit_result(lowering->program, input, &bits)) return false;

    // Preserve the original bit pattern before widening a signed byte or word.
    if (type == TYPE_I8 && !emit_cast(lowering, bits, TYPE_U8, &bits)) return false;
    if (type == TYPE_I16 && !emit_cast(lowering, bits, TYPE_U16, &bits)) return false;

    if (value_width(type) == 64) {
        if (type != TYPE_U64 && !emit_cast(lowering, bits, TYPE_U64, &bits)) return false;
        if (!emit_pop_count64(lowering, bits, &count)) return false;
    } else {
        if (type != TYPE_U32 && !emit_cast(lowering, bits, TYPE_U32, &bits)) return false;
        if (!emit_pop_count32(lowering, bits, &count)) return false;
    }

    if (type != TYPE_U32 && !emit_cast(lowering, count, type, &count)) return false;
    return emit_return(lowering, count);
}

// Lower either a single initialiser or the entire function. The caller owns
// the instruction and local-type arrays even if lowering stops with an error.
static bool lower_function(const Source *source, const Function *function,
                           LoweringPurpose purpose, const IrProgram *resolved,
                           const SavedValue *constants, IrFunction *program) {
    Lowering lowering = {
        .source = source, .function = function, .program = program,
        .purpose = purpose, .resolved = resolved, .constants = constants
    };
    if (function->implementation == IMPL_INTRINSIC) return lower_intrinsic(&lowering);

    size_t count = function->bindings.count;
    if (count > 0) {
        lowering.locations = calloc(count, sizeof *lowering.locations);
        // At most one slot per binding.
        program->local_types = calloc(count, sizeof *program->local_types);
        if (lowering.locations == NULL || program->local_types == NULL) {
            perror("calloc");
            free(lowering.locations);
            return false;
        }
    }
    // A binding outside this unit has no local slot or SSA value here.
    for (size_t i = 0; i < count; i++) lowering.locations[i] = SIZE_MAX;

    size_t result;
    bool ok;
    if (purpose == LOWER_INITIALISER) {
        ok = lower_expression(&lowering, program->initialiser->value_index, &result);
    } else if (purpose == LOWER_DEFAULT) {
        ok = lower_expression(&lowering, program->default_index, &result);
    } else if (purpose == LOWER_MODULE_CONSTANT) {
        ok = lower_expression(&lowering, program->module_constant->value_index, &result);
    } else {
        ok = lower_parameters(&lowering) && lower_block(&lowering, &function->body, &result);
    }
    if (ok && !lowering.terminated) {
        // The checker guarantees a final value when the function falls through.
        ok = emit_return(&lowering, result);
    }
    free(lowering.locations);
    return ok;
}

// Compile-time evaluation ====================================================
//
// Each outer const gets its own IR and temporary storage. Nested constants
// share that calculation, so they can read its current local values.

// A root has no caller. Its completed value is retained in the same entry.
static bool evaluate_root(const Sources *sources, Interpreter *vm, IrCalculation *entry) {
    if (entry->state == CALC_EVALUATED) return true;
    if (start_calculation(vm, entry, NULL) && interpret_ir(sources, vm, NULL)) {
        return true;
    }
    print_call_trace(sources, vm);
    const IrFunction *body = &entry->calculation;
    Token at = body->default_name ? *body->default_name : body->name;
    const char *kind = body->module_constant ? "constant" : "default";
    fprintf(stderr, "%s:%zu:%zu: note: while evaluating %s '",
            sources->items[at.source_id].path, at.line, at.column, kind);
    print_calculation_name(sources, entry);
    fputs("'\n", stderr);
    return false;
}

static bool evaluate_required(const Sources *sources, IrProgram *evaluation) {
    // One instruction allowance covers all roots and their dependencies.
    Interpreter vm = {.mode = EXEC_REQUIRED, .remaining = REQUIRED_INSTRUCTION_LIMIT};
    bool ok = true;
    for (size_t i = 0; ok && i < evaluation->module_constant_count; i++) {
        if (!evaluation->module_constants[i].calculation.module_constant) continue;
        ok = evaluate_root(sources, &vm, &evaluation->module_constants[i]);
    }
    for (size_t i = 0; ok && i < evaluation->function_count; i++) {
        IrFunction *function = &evaluation->functions[i];
        if (!function->defaults) continue;
        for (size_t j = 0; ok && j < function->parameter_count; j++) {
            if (!function->parameters[j].has_default) continue;
            ok = evaluate_root(sources, &vm, &function->defaults[j]);
        }
    }
    if (evaluation->field_defaults) {
        for (size_t i = 0; ok && i < default_rows(evaluation->types); i++) {
            IrCalculation *row = evaluation->field_defaults[i];
            if (!row) continue;
            for (size_t j = 0; ok && j < default_shape(evaluation->types, i)->count; j++) {
                if (row[j].calculation.field_default) ok = evaluate_root(sources, &vm, &row[j]);
            }
        }
    }
    while (vm.count > 0) pop_frame(&vm);
    free(vm.frames);
    return ok;
}

// Evaluation bodies keep their verified requests. When a later calculation
// calls one of them, request_calculation can read the completed entries.

// Schedule by declaration. The result belongs to the whole pattern, including
// discarded positions. A failed probe leaves a let for runtime evaluation.
static bool evaluate_constants(const Sources *sources, const Function *function,
                               const IrProgram *evaluation, SavedValue *constants) {
    const Source *source = &sources->items[function->name.source_id];
    size_t count = function->bindings.initialiser_count;
    const Statement *const *initialisers = function->bindings.initialisers;
    // Stop after the last const. Later declarations cannot supply any of its inputs.
    while (count > 0 && initialisers[count - 1]->keyword.kind != TOKEN_CONST) count--;

    for (size_t i = 0; i < count; i++) {
        const Statement *decl = initialisers[i];
        if (decl->keyword.kind == TOKEN_LET && decl->declared_type == TYPE_UNKNOWN) continue;
        IrFunction calculation = {
            .owner = evaluation,
            .initialiser = decl,
            .result_kind = decl->declared_type
        };
        bool ok = lower_function(source, function, LOWER_INITIALISER,
                                 evaluation, constants, &calculation)
               && verify_ir(&calculation, IR_RESOLVED)
               && execute_program(sources, &calculation, &constants[i]);
        free_ir_function(&calculation);
        if (!ok) {
            if (decl->keyword.kind == TOKEN_CONST) note_constant(source, decl->name);
            return false;
        }
    }
    return true;
}

// Machine instructions and operands ==========================================
//
// Keep the operation, register and operand width explicit until encoding.
// The assembly printer and byte encoder read the same instruction list.

typedef enum {
    X64_RAX, X64_RCX, X64_RDI, X64_RSI, X64_RDX, X64_RBP, X64_RSP,
    X64_R8, X64_R9, X64_R10, X64_RBX
} MachineRegister;

typedef enum {
    WIDTH_8 = 8,
    WIDTH_16 = 16,
    WIDTH_32 = 32,
    WIDTH_64 = 64
} RegisterWidth;

typedef enum {
    OPERAND_NONE,
    OPERAND_REGISTER,
    OPERAND_IMMEDIATE,
    OPERAND_LABEL,
    OPERAND_TRACE_LOAD, // Saved frame field or call-table word.
    OPERAND_STACK,     // Private slot below rbp.
    OPERAND_INCOMING,  // Stack argument above rbp.
    OPERAND_OUTGOING,  // Stack argument at or above rsp.
    OPERAND_INDIRECT,  // A word at [base register - offset].
    OPERAND_DIVISION_LABEL,
    OPERAND_BLOCK_LABEL
} OperandKind;

typedef struct {
    OperandKind kind;
    MachineRegister reg;
    RegisterWidth width;
    uint64_t immediate;
    const char *label;
    size_t offset;
    size_t id;
    size_t function_index; // Scope of a block or division label.
} MachineOperand;

typedef enum {
    MACHINE_LABEL,
    X64_MOV,
    X64_CALL,
    X64_CALL_INDIRECT,
    X64_FUNCTION_ADDRESS,
    X64_STACK_ADDRESS, // Address of a private slot, with no link-time fixup.
    X64_GOT_LOAD,
    X64_RET,
    X64_SYSCALL,
    X64_PUSH, X64_POP, X64_ADD, X64_SUB, X64_IMUL, X64_MOVSXD,
    X64_MOVSX, X64_MOVZX,
    X64_NEG, X64_NOT, X64_POPCNT, X64_AND, X64_OR, X64_XOR,
    X64_SHL, X64_SHR, X64_SAR, X64_CMP, X64_JAE,
    X64_JE, X64_JNE, X64_JMP, X64_LEA, X64_CDQ, X64_CQO, X64_DIV, X64_IDIV,
    X64_SETE, X64_SETNE, X64_SETL, X64_SETLE, X64_SETG, X64_SETGE,
    X64_SETB, X64_SETBE, X64_SETA, X64_SETAE
} MachineOpcode;

typedef struct {
    MachineOpcode opcode;
    MachineOperand first;
    MachineOperand second;
    Token token;
    size_t function_index; // Named call or address, unused for a call through a slot.
} MachineInstruction;

typedef enum {
    BAD_SHIFT,
    ZERO_DIVISOR,
    QUOTIENT_OVERFLOW,
    NULL_CALLBACK_ARGUMENT,
    NULL_CALLBACK_RESULT,
    FAULT_COUNT
} RuntimeFault;

static const char *const fault_text[FAULT_COUNT] = {
    [BAD_SHIFT] = "shift count out of range",
    [ZERO_DIVISOR] = "zero divisor",
    [QUOTIENT_OVERFLOW] = "signed quotient overflow",
    [NULL_CALLBACK_ARGUMENT] = "null callback argument from C",
    [NULL_CALLBACK_RESULT] = "null callback result from C"
};

enum { LABEL_CAPACITY = sizeof ".Lfault_" + 20 }; // At most 20 decimal digits for a 64-bit index.

typedef struct Diagnostic {
    size_t branch; // Instruction that owns this diagnostic.
    RuntimeFault fault;
    char handler[LABEL_CAPACITY];
    char data[LABEL_CAPACITY];
    char *text;
    struct Diagnostic *next;
} Diagnostic;

// Indexed by IR function number. Only a local body has an instruction range.
typedef struct {
    char *symbol;
    bool external;
    bool is_c_export;
    Token name; // Original declaration, before name mangling.
    size_t begin;      // First instruction, including the entry label.
    size_t params_end; // First instruction after the incoming parameter moves.
    size_t end;   // First instruction after the body.
    TypeId *value_types;    // A projection needs the type of its source aggregate.
    ComponentRange *values; // Indexed by IR value number.
    ComponentRange *locals; // Indexed by IR local number.
    ComponentRange result_address; // One saved address for a wide return, otherwise empty.
    size_t slot_count;      // Values and locals only, before padding and outgoing arguments.
    size_t frame_size;      // Complete reservation in bytes.
} MachineFunction;

typedef struct {
    MachineFunction *functions;
    size_t function_count;
    size_t current_function;
    size_t trace_count; // Zero when no fault handler can use the table.
    size_t startup_end; // First body instruction. Zero for a library.
    MachineInstruction *instructions;
    size_t count;
    size_t capacity;
    const Sources *sources; // Borrowed until machine code generation finishes.
    const TypeTable *types; // Same type identities as the verified IR.
    const Module *root; // Borrow the public bindings until emission finishes.
    const Program *declarations; // Member exports belong to their named types.
    Diagnostic *diagnostics;
} MachineProgram;

static void free_machine(MachineProgram *machine) {
    while (machine->diagnostics) {
        Diagnostic *message = machine->diagnostics;
        machine->diagnostics = message->next;
        free(message->text);
        free(message);
    }
    for (size_t i = 0; i < machine->function_count; i++) {
        free(machine->functions[i].value_types);
        free(machine->functions[i].values);
        free(machine->functions[i].locals);
        free(machine->functions[i].symbol);
    }
    free(machine->functions);
    free(machine->instructions);
}

static MachineOperand reg(MachineRegister id, RegisterWidth width) {
    return (MachineOperand){
        .kind = OPERAND_REGISTER,
        .reg = id,
        .width = width
    };
}

static MachineOperand imm(uint64_t value) {
    return (MachineOperand){.kind = OPERAND_IMMEDIATE, .immediate = value};
}

static MachineOperand label(const char *name) {
    return (MachineOperand){.kind = OPERAND_LABEL, .label = name};
}

static bool emit_machine(MachineProgram *program, MachineInstruction instruction) {
    if (program->count == program->capacity) {
        if (program->capacity > SIZE_MAX / sizeof instruction / 2) {
            fputs("machine program is too large\n", stderr);
            return false;
        }

        size_t capacity = program->capacity == 0 ? 8 : program->capacity * 2;
        MachineInstruction *instructions = realloc(program->instructions,
                                                    capacity * sizeof instruction);
        if (instructions == NULL) {
            perror("realloc");
            return false;
        }
        program->instructions = instructions;
        program->capacity = capacity;
    }

    program->instructions[program->count] = instruction;
    program->count++;
    return true;
}

static bool emit0(MachineProgram *program, MachineOpcode opcode) {
    return emit_machine(program, (MachineInstruction){.opcode = opcode});
}

static bool emit1(MachineProgram *program, MachineOpcode opcode, MachineOperand first) {
    return emit_machine(program, (MachineInstruction){
        .opcode = opcode,
        .first = first
    });
}

static bool emit2(MachineProgram *program, MachineOpcode opcode,
                  MachineOperand first, MachineOperand second) {
    return emit_machine(program, (MachineInstruction){
        .opcode = opcode,
        .first = first,
        .second = second
    });
}

// Selecting x86-64 instructions ==============================================
//
// Emit startup once, then each runtime body. Arithmetic uses scratch
// registers and saves intermediate results in the stack frame.

// Offset zero in this object's text, even when the host supplies startup.
static const char code_base[] = ".Lcode";

enum {
    LINUX_X64_WRITE = 1,
    LINUX_X64_EXIT = 60,
    LINUX_X64_EXIT_GROUP = 231
};

// Save main's result in edi before loading the Linux exit number into eax.
static bool emit_start(MachineProgram *program, const char *entry) {
    MachineOperand eax = reg(X64_RAX, WIDTH_32);
    MachineOperand edi = reg(X64_RDI, WIDTH_32);

    return emit1(program, MACHINE_LABEL, label("_start"))
        && emit2(program, X64_XOR, reg(X64_RBP, WIDTH_32), reg(X64_RBP, WIDTH_32))
        && emit1(program, X64_CALL, label(entry))
        && emit2(program, X64_MOV, edi, eax)
        && emit2(program, X64_MOV, eax, imm(LINUX_X64_EXIT))
        && emit0(program, X64_SYSCALL);
}

// Both sides of a private Ava call transfer the complete, normalised slot.
static const MachineRegister argument_registers[] = {
    X64_RDI, X64_RSI, X64_RDX, X64_RCX, X64_R8, X64_R9
};

// In field order, return one normalised word in each of these registers.
static const MachineRegister result_registers[] = {X64_RAX, X64_RDX};

// Linux uses r10 for the fourth word. The request number goes in rax.
static const MachineRegister syscall_registers[LINUX_X64_MAX_WORDS] = {
    X64_RDI, X64_RSI, X64_RDX, X64_R10, X64_R8, X64_R9
};

enum {
    REGISTER_ARGUMENTS = sizeof argument_registers / sizeof argument_registers[0],
    REGISTER_RESULTS = sizeof result_registers / sizeof result_registers[0]
};

enum {
    SLOT_BYTES = 8,
    STACK_ALIGNMENT = 16,
    MAX_FRAME_SLOTS = (INT32_MAX / STACK_ALIGNMENT) * STACK_ALIGNMENT / SLOT_BYTES,
    FIRST_STACK_ARGUMENT = 2 * SLOT_BYTES // Saved rbp and return address.
};

static size_t component_slots(const IrFunction *ir, TypeId type) {
    if (type == TYPE_UNIT) return 0;
    const AggregateType *shape = ir_aggregate(ir->owner, type);
    return shape ? shape->component_count : 1;
}

// Both call forms have a verified signature, even when the destination varies.
static const Signature *call_signature(const IrProgram *owner, const IrInstruction *call) {
    TypeId type = call->opcode == IR_CALL_INDIRECT ? call->callee_type
                                                  : owner->functions[call->function_index].signature_id;
    return ir_signature(owner, type);
}

// A wide input consumes one ordinary argument location for its address.
// Its private frame range still holds all its components.
enum { INLINE_ARGUMENT_WORDS = 2 };

static size_t argument_words(size_t components) {
    return components > INLINE_ARGUMENT_WORDS ? 1 : components;
}

// Count physical words after the IR verifier has matched the arguments.
static size_t physical_argument_count(const IrFunction *ir, const Signature *signature) {
    size_t count = 0;
    for (size_t i = 0; i < signature->count; i++) {
        count += argument_words(component_slots(ir, signature->parameters[i]));
    }
    return count;
}

// Calls in one invocation take turns using the same outgoing area.
static size_t outgoing_slots(const IrFunction *ir) {
    size_t largest = 0;
    for (size_t i = 0; i < ir->count; i++) {
        const IrInstruction *op = &ir->instructions[i];
        if (op->opcode != IR_CALL && op->opcode != IR_CALL_INDIRECT) continue;

        size_t count = physical_argument_count(ir, call_signature(ir->owner, op));
        if (count > largest) largest = count;
    }
    if (largest <= REGISTER_ARGUMENTS) return 0;
    return largest - REGISTER_ARGUMENTS;
}

// The reservation and the displacements must fit signed 32-bit fields.
static bool frame_size(size_t slots, size_t outgoing, size_t *bytes) {
    if (slots > MAX_FRAME_SLOTS || outgoing > MAX_FRAME_SLOTS - slots) {
        fputs("backend: stack frame is too large to encode\n", stderr);
        return false;
    }
    size_t size = (slots + outgoing) * SLOT_BYTES;
    size_t remainder = size % STACK_ALIGNMENT;
    if (remainder) size += STACK_ALIGNMENT - remainder;
    *bytes = size;
    return true;
}

static bool place_slots(MachineFunction *fn, ComponentRange *range, size_t count) {
    if (count > MAX_FRAME_SLOTS - fn->slot_count) {
        fputs("backend: stack frame is too large to encode\n", stderr);
        return false;
    }
    *range = (ComponentRange){.first = fn->slot_count, .count = count};
    fn->slot_count += count;
    return true;
}

// Give every definition its own range, then place the mutable locals.
// An empty range records a position without reserving a word there.
static bool plan_frame(const IrFunction *ir, MachineFunction *fn) {
    if (ir->value_count) {
        fn->value_types = calloc(ir->value_count, sizeof *fn->value_types);
        fn->values = calloc(ir->value_count, sizeof *fn->values);
    }
    if (ir->local_count) fn->locals = calloc(ir->local_count, sizeof *fn->locals);
    if ((ir->value_count && (!fn->value_types || !fn->values)) ||
        (ir->local_count && !fn->locals)) {
        perror("calloc");
        return false;
    }

    for (size_t pc = 0; pc < ir->count; pc++) {
        const IrInstruction *op = &ir->instructions[pc];
        TypeId type = ir_result_type(op);
        if (type == TYPE_UNKNOWN) continue;
        fn->value_types[op->result] = type;
        if (!place_slots(fn, &fn->values[op->result], component_slots(ir, type))) return false;
    }
    for (size_t i = 0; i < ir->local_count; i++) {
        size_t count = component_slots(ir, ir->local_types[i]);
        if (!place_slots(fn, &fn->locals[i], count)) return false;
    }
    // Append the address after the values and locals, leaving their offsets intact.
    bool wide = component_slots(ir, ir->result_kind) > REGISTER_RESULTS;
    if (!place_slots(fn, &fn->result_address, wide ? 1 : 0)) return false;
    return frame_size(fn->slot_count, outgoing_slots(ir), &fn->frame_size);
}

static MachineOperand stack_slot(size_t index) {
    size_t offset = (index + 1) * SLOT_BYTES;
    return (MachineOperand){.kind = OPERAND_STACK, .offset = offset};
}

// Only scalar uses ask for one slot by value number.
static MachineOperand value_slot(const MachineFunction *fn, size_t value) {
    return stack_slot(fn->values[value].first);
}

// Save the caller's frame pointer before reserving
// space for the values and locals of this invocation.
static bool emit_prologue(MachineProgram *machine, const MachineFunction *function) {
    MachineOperand rbp = reg(X64_RBP, WIDTH_64);
    MachineOperand rsp = reg(X64_RSP, WIDTH_64);

    return emit1(machine, MACHINE_LABEL, label(function->symbol))
        && emit1(machine, X64_PUSH, rbp)
        && emit2(machine, X64_MOV, rbp, rsp)
        && emit2(machine, X64_SUB, rsp, imm(function->frame_size));
}

static bool emit_epilogue(MachineProgram *machine) {
    MachineOperand rbp = reg(X64_RBP, WIDTH_64);
    MachineOperand rsp = reg(X64_RSP, WIDTH_64);

    return emit2(machine, X64_MOV, rsp, rbp)
        && emit1(machine, X64_POP, rbp)
        && emit0(machine, X64_RET);
}

// Narrow the result after each operation, then extend it to fill a stack slot.
// For example, 255u8 + 1 must become zero before a later cast to i32.
static bool normalise_result(MachineProgram *machine, TypeId type) {
    if (signature_for(machine->types, type)) return true; // Preserve the full code address.
    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    MachineOperand eax = reg(X64_RAX, WIDTH_32);
    MachineOperand ax = reg(X64_RAX, WIDTH_16);
    MachineOperand al = reg(X64_RAX, WIDTH_8);

    switch (type) {
    case TYPE_I8:  return emit2(machine, X64_MOVSX, rax, al);
    case TYPE_I16: return emit2(machine, X64_MOVSX, rax, ax);
    case TYPE_I32: return emit2(machine, X64_MOVSXD, rax, eax);
    case TYPE_U8:  return emit2(machine, X64_MOVZX, eax, al);
    case TYPE_U16: return emit2(machine, X64_MOVZX, eax, ax);
    case TYPE_U32: return emit2(machine, X64_MOV, eax, eax);

    case TYPE_BOOL: // Ava Boolean producers already supply a full slot of 0 or 1.
    case TYPE_I64:
    case TYPE_U64:
    case TYPE_USIZE:
        return true;

    default:
        fputs("backend: invalid result type\n", stderr);
        return false;
    }
}

static RegisterWidth arithmetic_width(TypeId type) {
    return value_width(type) == 64 ? WIDTH_64 : WIDTH_32;
}

static MachineOpcode binary_machine_op(IrOpcode op) {
    switch (op) {
    case IR_ADD:     return X64_ADD;
    case IR_SUB:     return X64_SUB;
    case IR_MUL:     return X64_IMUL;
    case IR_BIT_AND: return X64_AND;
    case IR_BIT_OR:  return X64_OR;
    case IR_BIT_XOR: return X64_XOR;
    default: abort();
    }
}

static bool emit_fault_branch(MachineProgram *machine, MachineOpcode jump,
                              RuntimeFault fault, Token token) {
    const char *format = "%s:%zu:%zu: runtime error: %s\n";
    const char *reason = fault_text[fault];
    const char *path = machine->sources->items[token.source_id].path;
    int length = snprintf(NULL, 0, format, path, token.line, token.column, reason);
    if (length < 0) {
        fputs("backend: cannot format diagnostic\n", stderr);
        return false;
    }

    Diagnostic *message = malloc(sizeof *message);
    if (!message) {
        perror("malloc");
        return false;
    }
    size_t size = (size_t)length + 1;
    message->text = malloc(size);
    if (!message->text) {
        perror("malloc");
        free(message);
        return false;
    }
    snprintf(message->text, size, format, path, token.line, token.column, reason);

    // The branch index is unique even when one operator has two failure paths.
    size_t id = machine->count;
    message->branch = id;
    message->fault = fault;
    snprintf(message->handler, sizeof message->handler, ".Lfault_%zu", id);
    snprintf(message->data, sizeof message->data, ".Ltext_%zu", id);
    message->next = machine->diagnostics;
    machine->diagnostics = message;

    return emit_machine(machine, (MachineInstruction){
        .opcode = jump, .first = label(message->handler), .token = token
    });
}

enum { STANDARD_ERROR = 2, FAILURE_STATUS = 1 };
enum { CALL_RECORD_SIZE = 12 };

static MachineOperand trace_load(MachineRegister base, size_t offset) {
    return (MachineOperand){
        .kind = OPERAND_TRACE_LOAD, .reg = base, .offset = offset,
        .width = base == X64_RBP ? WIDTH_64 : WIDTH_32
    };
}

// Only the fatal path may consume rbp and use rbx without restoring it.
static bool emit_trace(MachineProgram *m) {
    if (!m->trace_count) return true;
    MachineOperand eax = reg(X64_RAX, WIDTH_32);
    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    MachineOperand rbp = reg(X64_RBP, WIDTH_64);
    MachineOperand rcx = reg(X64_RCX, WIDTH_64);
    MachineOperand rsi = reg(X64_RSI, WIDTH_64);
    MachineOperand edi = reg(X64_RDI, WIDTH_32);
    MachineOperand edx = reg(X64_RDX, WIDTH_32);
    MachineOperand rdx = reg(X64_RDX, WIDTH_64);
    MachineOperand ebx = reg(X64_RBX, WIDTH_32);

    // Stop at a return address outside this object. A C caller may reuse rbp.
    return emit2(m, X64_MOV, ebx, imm(TRACE_LIMIT))
        && emit1(m, MACHINE_LABEL, label(".Lwalk"))
        && emit2(m, X64_MOV, rcx, trace_load(X64_RBP, 8))
        && emit2(m, X64_LEA, rax, label(code_base))
        && emit2(m, X64_SUB, rcx, rax)

        // Keep the table base in rsi while rdx advances by one record.
        && emit2(m, X64_LEA, rsi, label(".Ltable"))
        && emit2(m, X64_MOV, rdx, rsi)
        && emit2(m, X64_MOV, edi, imm(m->trace_count))
        && emit1(m, MACHINE_LABEL, label(".Lfind"))
        && emit2(m, X64_MOV, eax, trace_load(X64_RDX, 0))
        && emit2(m, X64_CMP, rcx, rax)
        && emit1(m, X64_JE, label(".Lfound"))
        && emit2(m, X64_MOV, eax, imm(CALL_RECORD_SIZE))
        && emit2(m, X64_ADD, rdx, rax)
        && emit2(m, X64_MOV, eax, imm(1))
        && emit2(m, X64_SUB, edi, eax)
        && emit1(m, X64_JNE, label(".Lfind"))
        && emit1(m, X64_JMP, label(".Lexit"))

        // Linux write clobbers rcx. The next iteration reloads it.
        && emit1(m, MACHINE_LABEL, label(".Lfound"))
        && emit2(m, X64_MOV, eax, trace_load(X64_RDX, 4))
        && emit2(m, X64_MOVSXD, rax, eax)
        && emit2(m, X64_ADD, rsi, rax)
        && emit2(m, X64_MOV, edx, trace_load(X64_RDX, 8))
        && emit2(m, X64_MOV, eax, imm(LINUX_X64_WRITE))
        && emit2(m, X64_MOV, edi, imm(STANDARD_ERROR))
        && emit0(m, X64_SYSCALL)
        && emit2(m, X64_MOV, eax, imm(1))
        && emit2(m, X64_SUB, ebx, eax)
        && emit1(m, X64_JE, label(".Lexit"))

        // Only a matching local call lets us continue into the caller.
        && emit2(m, X64_MOV, rbp, trace_load(X64_RBP, 0))
        && emit2(m, X64_CMP, rbp, imm(0))
        && emit1(m, X64_JNE, label(".Lwalk"))
        && emit1(m, MACHINE_LABEL, label(".Lexit"));
}

static bool emit_diagnostics(MachineProgram *machine) {
    MachineOperand eax = reg(X64_RAX, WIDTH_32);
    MachineOperand edi = reg(X64_RDI, WIDTH_32);
    MachineOperand rsi = reg(X64_RSI, WIDTH_64);
    MachineOperand edx = reg(X64_RDX, WIDTH_32);
    if (!machine->diagnostics) return true;
    for (Diagnostic *m = machine->diagnostics; m; m = m->next) {
        if (!emit1(machine, MACHINE_LABEL, label(m->handler)) ||
            !emit2(machine, X64_LEA, rsi, label(m->data)) ||
            !emit2(machine, X64_MOV, edx, imm(strlen(m->text))) ||
            !emit1(machine, X64_JMP, label(".Lreport"))) {
            return false;
        }
    }
    return emit1(machine, MACHINE_LABEL, label(".Lreport"))
        && emit2(machine, X64_MOV, eax, imm(LINUX_X64_WRITE))
        && emit2(machine, X64_MOV, edi, imm(STANDARD_ERROR))
        && emit0(machine, X64_SYSCALL)
        && emit_trace(machine)
        && emit2(machine, X64_MOV, eax, imm(LINUX_X64_EXIT_GROUP))
        && emit2(machine, X64_MOV, edi, imm(FAILURE_STATUS))
        && emit0(machine, X64_SYSCALL);
}

static bool emit_division(MachineProgram *machine, IrInstruction instruction) {
    TypeId type = instruction.type;
    RegisterWidth width = arithmetic_width(type);
    MachineOperand quotient = reg(X64_RAX, width);
    MachineOperand divisor = reg(X64_RCX, width);
    MachineOperand remainder = reg(X64_RDX, width);
    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    MachineOperand rcx = reg(X64_RCX, WIDTH_64);
    MachineOperand rdx = reg(X64_RDX, WIDTH_64);

    if (!emit2(machine, X64_CMP, rcx, imm(0)) ||
        !emit_fault_branch(machine, X64_JE, ZERO_DIVISOR, instruction.token)) {
        return false;
    }

    if (is_signed_integer(type)) {
        MachineOperand ready = {
            .kind = OPERAND_DIVISION_LABEL, .id = instruction.result,
            .function_index = machine->current_function
        };
        uint64_t minimum = 0 - sign_bit(type);
        if (!emit2(machine, X64_MOV, rdx, imm(minimum)) ||
            !emit2(machine, X64_CMP, rax, rdx) ||
            !emit1(machine, X64_JNE, ready) ||
            !emit2(machine, X64_MOV, rdx, imm(UINT64_MAX)) ||
            !emit2(machine, X64_CMP, rcx, rdx) ||
            !emit_fault_branch(machine, X64_JE, QUOTIENT_OVERFLOW, instruction.token) ||
            !emit1(machine, MACHINE_LABEL, ready)) {
            return false;
        }
        MachineOpcode extend = width == WIDTH_64 ? X64_CQO : X64_CDQ;
        if (!emit0(machine, extend) || !emit1(machine, X64_IDIV, divisor)) {
            return false;
        }
    } else {
        if (!emit2(machine, X64_MOV, remainder, imm(0)) ||
            !emit1(machine, X64_DIV, divisor)) {
            return false;
        }
    }

    if (instruction.opcode == IR_REM) {
        return emit2(machine, X64_MOV, quotient, remainder);
    }
    return true;
}

static bool emit_shift(MachineProgram *machine, IrInstruction instruction) {
    TypeId type = instruction.type;
    MachineOperand value = reg(X64_RAX, arithmetic_width(type));
    MachineOperand count = reg(X64_RCX, WIDTH_64);
    MachineOperand cl = reg(X64_RCX, WIDTH_8);

    MachineOpcode op = X64_SHL;
    if (instruction.opcode == IR_SHR) {
        op = is_signed_integer(type) ? X64_SAR : X64_SHR;
    }

    // Check the full count before x86 masks it down to a few low bits.
    return emit2(machine, X64_CMP, count, imm(value_width(type)))
        && emit_fault_branch(machine, X64_JAE, BAD_SHIFT, instruction.token)
        && emit2(machine, op, value, cl);
}

static MachineOpcode comparison_opcode(IrOpcode op, TypeId type) {
    bool signed_order = is_signed_integer(type);

    switch (op) {
    case IR_EQ: return X64_SETE;
    case IR_NE: return X64_SETNE;
    case IR_LT: return signed_order ? X64_SETL  : X64_SETB;
    case IR_LE: return signed_order ? X64_SETLE : X64_SETBE;
    case IR_GT: return signed_order ? X64_SETG  : X64_SETA;
    case IR_GE: return signed_order ? X64_SETGE : X64_SETAE;
    default: abort();
    }
}

static bool emit_boolean(MachineProgram *machine, MachineOpcode condition) {
    MachineOperand al = reg(X64_RAX, WIDTH_8);
    MachineOperand eax = reg(X64_RAX, WIDTH_32);

    return emit1(machine, condition, al)
        && emit2(machine, X64_MOVZX, eax, al);
}

static MachineOperand block_label(const MachineProgram *machine, size_t index) {
    return (MachineOperand){
        .kind = OPERAND_BLOCK_LABEL, .id = index,
        .function_index = machine->current_function
    };
}

static bool emit_branch(MachineProgram *machine, IrInstruction branch) {
    const MachineFunction *fn = &machine->functions[machine->current_function];
    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    MachineOperand condition = value_slot(fn, branch.operand);

    return emit2(machine, X64_MOV, rax, condition)
        && emit2(machine, X64_CMP, rax, imm(0))
        && emit1(machine, X64_JNE, block_label(machine, branch.target))
        && emit1(machine, X64_JMP, block_label(machine, branch.otherwise));
}

// A memory-to-memory transfer needs a scratch register.
// rax is never one of our six input registers.
static bool transfer_word(MachineProgram *machine, MachineOperand destination,
                          MachineOperand source) {
    if (source.kind == OPERAND_REGISTER || destination.kind == OPERAND_REGISTER) {
        return emit2(machine, X64_MOV, destination, source);
    }
    MachineOperand scratch = reg(X64_RAX, WIDTH_64);
    return emit2(machine, X64_MOV, scratch, source)
        && emit2(machine, X64_MOV, destination, scratch);
}

// The type gives a relative range. The same field has a different starting
// slot in each copy of the aggregate.
static ComponentRange field_slots(const MachineProgram *machine, size_t value, size_t field) {
    const MachineFunction *fn = &machine->functions[machine->current_function];
    const AggregateType *shape = aggregate_for(machine->types, fn->value_types[value]);
    ComponentRange range = shape->ranges[field];
    range.first += fn->values[value].first;
    return range;
}

// Distinct IR values and locals have disjoint ranges. A field occupies a
// subrange of its parent. Each component already holds a normalised word.
static bool move_components(MachineProgram *machine, ComponentRange to, ComponentRange from) {
    if (to.count != from.count) {
        fputs("backend: incompatible component ranges\n", stderr);
        return false;
    }
    for (size_t i = 0; i < to.count; i++) {
        if (!transfer_word(machine, stack_slot(to.first + i), stack_slot(from.first + i)))
            return false;
    }
    return true;
}

static bool emit_block_jump(const IrFunction *ir, MachineProgram *machine,
                            IrInstruction jump) {
    const MachineFunction *fn = &machine->functions[machine->current_function];
    if (jump.type != TYPE_UNKNOWN) {
        IrInstruction block = ir->instructions[jump.target];
        if (!move_components(machine, fn->values[block.result], fn->values[jump.operand]))
            return false;
    }
    return emit1(machine, X64_JMP, block_label(machine, jump.target));
}

// A required callback must be present even if the body never calls it.
static bool require_callback(MachineProgram *machine, MachineOperand address,
                             RuntimeFault fault, Token at) {
    return emit2(machine, X64_CMP, address, imm(0))
        && emit_fault_branch(machine, X64_JE, fault, at);
}

// A C caller supplies the declared bits. Establish Ava's full-slot invariant
// before the body can use the parameter, even when it came from the stack.
static bool receive_argument(MachineProgram *machine, FunctionAbi abi,
                             const IrInstruction *param, MachineOperand input,
                             MachineOperand slot) {
    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    TypeId type = param->type;
    if (abi == ABI_AVA) return transfer_word(machine, slot, input);

    if (signature_for(machine->types, type)) {
        // Load a stack argument once. Check and save the same register.
        if (input.kind == OPERAND_INCOMING) {
            if (!emit2(machine, X64_MOV, rax, input)) return false;
            input = rax;
        }
        return require_callback(machine, input, NULL_CALLBACK_ARGUMENT, param->token)
            && emit2(machine, X64_MOV, slot, input);
    }
    if (value_width(type) == 64) return transfer_word(machine, slot, input);

    // A valid C Boolean has a low byte of 0 or 1.
    TypeId extension = type == TYPE_BOOL ? TYPE_U8 : type;
    return emit2(machine, X64_MOV, rax, input)
        && normalise_result(machine, extension)
        && emit2(machine, X64_MOV, slot, rax);
}

static MachineOperand argument_location(size_t index, OperandKind stack_kind) {
    if (index < REGISTER_ARGUMENTS) return reg(argument_registers[index], WIDTH_64);

    size_t offset = (index - REGISTER_ARGUMENTS) * SLOT_BYTES;
    if (stack_kind == OPERAND_INCOMING) offset += FIRST_STACK_ARGUMENT;
    return (MachineOperand){.kind = stack_kind, .offset = offset};
}

// The argument was evaluated earlier. Its IR value already owns a snapshot.
static bool send_address(MachineProgram *machine, MachineOperand destination,
                         ComponentRange range) {
    MachineOperand first = stack_slot(range.first);
    if (destination.kind == OPERAND_REGISTER)
        return emit2(machine, X64_STACK_ADDRESS, destination, first);

    MachineOperand scratch = reg(X64_RAX, WIDTH_64);
    return emit2(machine, X64_STACK_ADDRESS, scratch, first)
        && emit2(machine, X64_MOV, destination, scratch);
}

// A wide result address has already been saved. For a stack argument we
// can now borrow r10 as the base, leaving rax free to copy each word.
static bool receive_wide_argument(MachineProgram *machine, MachineOperand input,
                                  ComponentRange range) {
    MachineRegister base = input.reg;
    if (input.kind == OPERAND_INCOMING) {
        base = X64_R10;
        if (!emit2(machine, X64_MOV, reg(base, WIDTH_64), input)) return false;
    }
    for (size_t k = 0; k < range.count; k++) {
        MachineOperand source = {
            .kind = OPERAND_INDIRECT, .reg = base, .width = WIDTH_64,
            .offset = k * SLOT_BYTES
        };
        if (!transfer_word(machine, stack_slot(range.first + k), source)) return false;
    }
    return true;
}

static bool emit_call(MachineProgram *machine, const IrInstruction *call) {
    const MachineFunction *fn = &machine->functions[machine->current_function];
    size_t physical = 0;
    for (size_t i = 0; i < call->argument_count; i++) {
        IrArgument argument = call->arguments[i];
        if (argument.kind == IR_ARGUMENT_UNIT) continue;

        ComponentRange range = fn->values[argument.index];
        if (range.count > INLINE_ARGUMENT_WORDS) {
            MachineOperand destination = argument_location(physical++, OPERAND_OUTGOING);
            if (!send_address(machine, destination, range)) return false;
            continue;
        }
        for (size_t k = 0; k < range.count; k++) {
            MachineOperand destination = argument_location(physical++, OPERAND_OUTGOING);
            if (!transfer_word(machine, destination, stack_slot(range.first + k))) return false;
        }
    }

    // Let the callee write straight into the result's private slots.
    if (call->type != TYPE_UNIT) {
        ComponentRange result = fn->values[call->result];
        if (result.count > REGISTER_RESULTS &&
            !emit2(machine, X64_STACK_ADDRESS, reg(X64_R10, WIDTH_64),
                   stack_slot(result.first))) return false;
    }

    // The saved callee is separate from the arguments just transferred.
    if (call->opcode == IR_CALL_INDIRECT) {
        return emit_machine(machine, (MachineInstruction){
            .opcode = X64_CALL_INDIRECT,
            .first = value_slot(fn, call->operand),
            .token = call->token
        });
    }

    const MachineFunction *callee = &machine->functions[call->function_index];
    return emit_machine(machine, (MachineInstruction){
        .opcode = X64_CALL,
        .first = label(callee->symbol),
        .token = call->token,
        .function_index = call->function_index
    });
}

// All input expressions have finished. Their values are safe in frame slots.
// syscall clobbers rcx and r11. The common result path saves rax.
static bool emit_linux_syscall(MachineProgram *machine, const IrInstruction *request) {
    const MachineFunction *fn = &machine->functions[machine->current_function];
    for (size_t i = 0; i < request->argument_count; i++) {
        MachineOperand destination = reg(syscall_registers[i], WIDTH_64);
        MachineOperand value = value_slot(fn, request->arguments[i].index);
        if (!emit2(machine, X64_MOV, destination, value)) return false;
    }

    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    if (!emit2(machine, X64_MOV, rax, value_slot(fn, request->operand))) return false;

    return emit_machine(machine, (MachineInstruction){
        .opcode = X64_SYSCALL,
        .token = request->token
    });
}

static bool emit_popcnt(MachineProgram *machine, IrInstruction instruction) {
    const MachineFunction *fn = &machine->functions[machine->current_function];
    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    if (!emit2(machine, X64_MOV, rax, value_slot(fn, instruction.operand))) return false;

    // Count only the declared bits, even when the slot is sign-extended.
    unsigned width = value_width(instruction.type);
    if (width < 32) {
        MachineOperand narrow = reg(X64_RAX, width == 8 ? WIDTH_8 : WIDTH_16);
        if (!emit2(machine, X64_MOVZX, reg(X64_RAX, WIDTH_32), narrow)) return false;
    }

    MachineOperand value = reg(X64_RAX, arithmetic_width(instruction.type));
    return emit2(machine, X64_POPCNT, value, value);
}

typedef enum { RETURN_WORDS, COLLECT_WORDS } ResultTransfer;

// The two frames have different ranges. Each side starts with its own first slot.
static bool emit_result_words(MachineProgram *machine, ComponentRange range,
                              ResultTransfer direction) {
    if (range.count > REGISTER_RESULTS) {
        fputs("backend: result needs a caller-provided destination\n", stderr);
        return false;
    }
    for (size_t i = 0; i < range.count; i++) {
        MachineOperand slot = stack_slot(range.first + i);
        MachineOperand word = reg(result_registers[i], WIDTH_64);
        if (direction == RETURN_WORDS) {
            if (!emit2(machine, X64_MOV, word, slot)) return false;
        } else {
            if (!emit2(machine, X64_MOV, slot, word)) return false;
        }
    }
    return true;
}

// Another call or a Linux request may have reused r10 since entry.
static bool emit_wide_return(MachineProgram *machine, const MachineFunction *fn,
                             ComponentRange result) {
    if (!emit2(machine, X64_MOV, reg(X64_R10, WIDTH_64),
               stack_slot(fn->result_address.first))) return false;
    for (size_t k = 0; k < result.count; k++) {
        MachineOperand destination = {
            .kind = OPERAND_INDIRECT, .reg = X64_R10, .width = WIDTH_64,
            .offset = k * SLOT_BYTES
        };
        if (!transfer_word(machine, destination, stack_slot(result.first + k))) return false;
    }
    return true;
}

static bool select_function(const IrFunction *ir, MachineProgram *machine) {
    MachineFunction *function = &machine->functions[machine->current_function];
    function->begin = machine->count;
    if (!plan_frame(ir, function) || !emit_prologue(machine, function)) {
        return false;
    }

    MachineOperand rax = reg(X64_RAX, WIDTH_64);
    MachineOperand rcx = reg(X64_RCX, WIDTH_64);

    if (function->result_address.count &&
        !emit2(machine, X64_MOV, stack_slot(function->result_address.first),
               reg(X64_R10, WIDTH_64))) return false;

    function->params_end = machine->count;
    size_t physical = 0;
    for (size_t i = 0; i < ir->count; i++) {
        IrInstruction instruction = ir->instructions[i];
        TypeId result_type = instruction.type;
        switch (instruction.opcode) {
        case IR_AGGREGATE:
            for (size_t j = 0; j < instruction.argument_count; j++) {
                ComponentRange to = field_slots(machine, instruction.result, j);
                // A unit argument has no value index. Its effects have already run.
                if (!to.count) continue;
                size_t source = instruction.arguments[j].index;
                if (!move_components(machine, to, function->values[source])) return false;
            }
            continue;

        case IR_PROJECT: {
            ComponentRange from = field_slots(machine, instruction.operand, instruction.position);
            // A unit projection has no result number.
            if (from.count && !move_components(machine, function->values[instruction.result], from))
                return false;
            continue;
        }

        case IR_PARAM: {
            if (instruction.type == TYPE_UNIT) continue;
            ComponentRange range = function->values[instruction.result];
            if (range.count > INLINE_ARGUMENT_WORDS) {
                MachineOperand input = argument_location(physical++, OPERAND_INCOMING);
                if (!receive_wide_argument(machine, input, range)) return false;
            } else {
                for (size_t k = 0; k < range.count; k++) {
                    MachineOperand input = argument_location(physical++, OPERAND_INCOMING);
                    MachineOperand slot = stack_slot(range.first + k);
                    if (!receive_argument(machine, ir->abi, &instruction, input, slot)) return false;
                }
            }
            function->params_end = machine->count;
            continue;
        }

        case IR_POP_COUNT:
            if (!emit_popcnt(machine, instruction)) return false;
            break;

        case IR_LINUX_SYSCALL:
            if (!emit_linux_syscall(machine, &instruction)) return false;
            break;

        case IR_FUNCTION_REF: {
            size_t index = instruction.function_index;
            const MachineFunction *target = &machine->functions[index];
            if (!emit_machine(machine, (MachineInstruction){
                    .opcode = target->external ? X64_GOT_LOAD : X64_FUNCTION_ADDRESS,
                    .first = rax,
                    .second = label(target->symbol),
                    .token = instruction.token,
                    .function_index = index
                })) return false;
            break;
        }

        case IR_CALL:
        case IR_CALL_INDIRECT: {
            if (!emit_call(machine, &instruction)) return false;
            if (instruction.type == TYPE_UNIT) continue;

            if (ir_aggregate(ir->owner, instruction.type)) {
                ComponentRange result = function->values[instruction.result];
                if (result.count > REGISTER_RESULTS) continue; // Already in our frame.
                if (!emit_result_words(machine, result, COLLECT_WORDS)) return false;
                continue; // The component producers already normalised each word.
            }

            if (call_signature(ir->owner, &instruction)->abi == ABI_C) {
                // A direct call to an Ava body already guarantees its result.
                bool foreign = instruction.opcode == IR_CALL_INDIRECT ||
                    ir->owner->functions[instruction.function_index].implementation == IMPL_EXTERNAL;
                if (foreign && signature_for(machine->types, instruction.type) &&
                    !require_callback(machine, rax, NULL_CALLBACK_RESULT, instruction.token))
                    return false;

                // A C Boolean occupies al. Zero-extend it before saving the slot.
                if (instruction.type == TYPE_BOOL) result_type = TYPE_U8;
            }
            break;
        }

        case IR_CONST:
            if (!emit2(machine, X64_MOV, rax, imm(instruction.literal))) {
                return false;
            }
            break;

        case IR_CAST:
            if (!emit2(machine, X64_MOV, rax, value_slot(function, instruction.operand))) {
                return false;
            }
            break;

        case IR_LOAD:
        case IR_STORE: {
            IrLocation loc = instruction.location;
            ComponentRange storage = function->locals[loc.slot];
            if (loc.depth) {
                storage.first += loc.selection.first;
                storage.count = loc.selection.count;
            }
            bool load = instruction.opcode == IR_LOAD;
            size_t index = load ? instruction.result : instruction.operand;
            ComponentRange value = function->values[index];
            if (!move_components(machine, load ? value : storage, load ? storage : value))
                return false;
            continue;
        }

        case IR_NOT:
            if (!emit2(machine, X64_MOV, rax, value_slot(function, instruction.operand)) ||
                !emit2(machine, X64_CMP, rax, imm(0)) ||
                !emit_boolean(machine, X64_SETE)) {
                return false;
            }
            break;

        case IR_NEG:
        case IR_BIT_NOT: {
            MachineOpcode op = instruction.opcode == IR_NEG ? X64_NEG : X64_NOT;
            MachineOperand result = reg(X64_RAX, arithmetic_width(instruction.type));
            if (!emit2(machine, X64_MOV, rax, value_slot(function, instruction.operand)) ||
                !emit1(machine, op, result)) {
                return false;
            }
            break;
        }

        case IR_EQ:
        case IR_NE:
        case IR_LT:
        case IR_LE:
        case IR_GT:
        case IR_GE:
        case IR_ADD:
        case IR_SUB:
        case IR_MUL:
        case IR_BIT_AND:
        case IR_BIT_OR:
        case IR_BIT_XOR:
        case IR_DIV:
        case IR_REM:
        case IR_SHL:
        case IR_SHR:
            if (!emit2(machine, X64_MOV, rax, value_slot(function, instruction.left)) ||
                !emit2(machine, X64_MOV, rcx, value_slot(function, instruction.right))) {
                return false;
            }
            if (is_comparison(instruction.opcode)) {
                result_type = TYPE_BOOL;
                MachineOpcode condition = comparison_opcode(instruction.opcode, instruction.type);
                if (!emit2(machine, X64_CMP, rax, rcx) ||
                    !emit_boolean(machine, condition)) {
                    return false;
                }
            } else if (instruction.opcode == IR_SHL || instruction.opcode == IR_SHR) {
                if (!emit_shift(machine, instruction)) return false;
            } else if (instruction.opcode == IR_DIV || instruction.opcode == IR_REM) {
                if (!emit_division(machine, instruction)) return false;
            } else {
                RegisterWidth width = arithmetic_width(instruction.type);
                MachineOperand left = reg(X64_RAX, width);
                MachineOperand right = reg(X64_RCX, width);
                MachineOpcode op = binary_machine_op(instruction.opcode);
                if (!emit2(machine, op, left, right)) return false;
            }
            break;

        case IR_BLOCK:
            if (!emit1(machine, MACHINE_LABEL, block_label(machine, i))) return false;
            continue;

        case IR_BRANCH:
            if (!emit_branch(machine, instruction)) return false;
            continue;

        case IR_JUMP:
            if (!emit_block_jump(ir, machine, instruction)) return false;
            continue;

        case IR_RETURN:
            if (instruction.type != TYPE_UNIT) {
                ComponentRange result = function->values[instruction.operand];
                if (result.count > REGISTER_RESULTS) {
                    if (!emit_wide_return(machine, function, result)) return false;
                } else if (!emit_result_words(machine, result, RETURN_WORDS)) return false;
            }
            if (!emit_epilogue(machine)) return false;
            continue;

        default:
            fprintf(stderr, "backend: unsupported IR instruction at index %zu\n", i);
            return false;
        }

        MachineOperand destination = value_slot(function, instruction.result);
        if (!normalise_result(machine, result_type) ||
            !emit2(machine, X64_MOV, destination, rax)) {
            return false;
        }
    }

    function->end = machine->count;
    return true;
}

// Keep the original spelling for C. Private names include the function index.
static char *function_symbol(const IrProgram *ir, size_t index) {
    const IrFunction *fn = &ir->functions[index];
    if (fn->external_ava) {
        // Each machine function owns its symbol, even when two names agree.
        const char *name = fn->external_ava->external_symbol;
        if (!name) {
            fputs("backend: missing external Ava symbol\n", stderr);
            return NULL;
        }
        char *symbol = strdup(name);
        if (!symbol) perror("strdup");
        return symbol;
    }

    Token name = fn->name;
    const Source *source = &ir->sources->items[name.source_id];
    char prefix[LABEL_CAPACITY] = {0};
    size_t length = 0;
    if (body_plan(fn) == BODY_LOCAL && !fn->is_c_export) {
        length = snprintf(prefix, sizeof prefix, "__ava_%zu_", index);
    }
    if (length >= sizeof prefix || name.length > SIZE_MAX - length - 1) {
        fputs("backend: function name too long\n", stderr);
        return NULL;
    }
    char *symbol = malloc(length + name.length + 1);
    if (!symbol) {
        perror("malloc");
        return NULL;
    }
    memcpy(symbol, prefix, length);
    memcpy(symbol + length, &source->bytes[name.start], name.length);
    symbol[length + name.length] = '\0';

    // A C function may itself be named __ava_1_main. A dot cannot occur
    // in a source identifier, so changing the private separator is enough.
    if (length != 0) {
        for (size_t i = 0; i < ir->function_count; i++) {
            const IrFunction *other = &ir->functions[i];
            if (other->abi != ABI_C) continue;
            if (body_plan(other) != BODY_EXTERNAL && !other->is_c_export) continue;
            Token external = other->name;
            const Source *file = &ir->sources->items[external.source_id];
            if (spelling_equals(file, &external, symbol)) {
                symbol[length - 1] = '.';
                break;
            }
        }
    }
    return symbol;
}

// An indirect call can re-enter this object. Its site needs no target name.
static bool has_trace_site(const MachineProgram *program, size_t i) {
    if (i < program->startup_end) return false;
    const MachineInstruction *call = &program->instructions[i];
    if (call->opcode == X64_CALL_INDIRECT) return true;
    return call->opcode == X64_CALL &&
           call->function_index < program->function_count &&
           !program->functions[call->function_index].external;
}

static bool select_machine(const IrProgram *ir, MachineProgram *machine) {
    machine->functions = calloc(ir->function_count, sizeof *machine->functions);
    if (!machine->functions) {
        perror("calloc");
        return false;
    }
    machine->function_count = ir->function_count;

    // Assign names before emitting calls, including forward references.
    for (size_t i = 0; i < ir->function_count; i++) {
        const IrFunction *body = &ir->functions[i];
        MachineFunction *fn = &machine->functions[i];
        fn->external = body_plan(body) == BODY_EXTERNAL;
        fn->is_c_export = body->is_c_export;
        if (!body->count && !fn->external) continue;
        fn->name = body->name;
        fn->symbol = function_symbol(ir, i);
        if (!fn->symbol) return false;
    }

    if (ir->main_index != NO_MAIN) {
        if (!emit_start(machine, machine->functions[ir->main_index].symbol)) return false;
    }
    machine->startup_end = machine->count;
    for (size_t i = 0; i < ir->function_count; i++) {
        if (!ir->functions[i].count) continue;
        machine->current_function = i;
        if (!select_function(&ir->functions[i], machine)) return false;
    }
    if (machine->diagnostics) {
        for (size_t i = machine->startup_end; i < machine->count; i++) {
            if (has_trace_site(machine, i)) machine->trace_count++;
        }
        if (machine->trace_count > INT32_MAX / CALL_RECORD_SIZE) {
            fputs("backend: too many call sites\n", stderr);
            return false;
        }
    }
    return emit_diagnostics(machine);
}

// Machine instruction verification ===========================================
//
// Validate the register widths, addressing modes and operand combinations
// before printing or encoding the program.

static const char *register_name(MachineOperand operand) {
    if (operand.kind != OPERAND_REGISTER) {
        return NULL;
    }
    if (operand.reg == X64_RCX && operand.width == WIDTH_8) return "cl";
    if (operand.reg == X64_RAX && operand.width == WIDTH_8) return "al";
    if (operand.reg == X64_RAX && operand.width == WIDTH_16) return "ax";
    if (operand.width != WIDTH_32 && operand.width != WIDTH_64) {
        return NULL;
    }

    bool wide = operand.width == WIDTH_64;
    switch (operand.reg) {
    case X64_RBX: return wide ? "rbx" : "ebx";
    case X64_RBP: return wide ? "rbp" : "ebp";
    case X64_RSP: return wide ? "rsp" : "esp";
    case X64_RAX: return wide ? "rax" : "eax";
    case X64_RCX: return wide ? "rcx" : "ecx";
    case X64_RDX: return wide ? "rdx" : "edx";
    case X64_RSI: return wide ? "rsi" : "esi";
    case X64_RDI: return wide ? "rdi" : "edi";
    case X64_R8:  return wide ? "r8" : "r8d";
    case X64_R9:  return wide ? "r9" : "r9d";
    case X64_R10: return wide ? "r10" : "r10d";
    }
    return NULL;
}

static bool valid_slot(MachineOperand operand) {
    if (operand.offset > INT32_MAX || operand.offset % SLOT_BYTES != 0) return false;
    switch (operand.kind) {
    case OPERAND_STACK:    return operand.offset > 0;
    case OPERAND_INCOMING: return operand.offset >= FIRST_STACK_ARGUMENT;
    case OPERAND_OUTGOING: return true;
    default: return false;
    }
}

static bool extended_register(MachineOperand operand) {
    return operand.kind == OPERAND_REGISTER &&
           (operand.reg == X64_R8 || operand.reg == X64_R9 || operand.reg == X64_R10);
}

static bool is_register64(MachineOperand operand, MachineRegister id) {
    return operand.kind == OPERAND_REGISTER && operand.reg == id && operand.width == WIDTH_64;
}

static bool argument_register(MachineRegister id) {
    for (size_t i = 0; i < REGISTER_ARGUMENTS; i++) {
        if (argument_registers[i] == id) return true;
    }
    return false;
}

static bool valid_indirect_word(MachineOperand memory) {
    return memory.width == WIDTH_64 && memory.offset <= INT32_MAX &&
           memory.offset % SLOT_BYTES == 0;
}

// Check the operand forms supported by this encoder, a subset of x86-64.
static bool valid_instruction(MachineInstruction instruction) {
    MachineOperand first = instruction.first;
    MachineOperand second = instruction.second;

    // The fifth and sixth incoming arguments can be callback addresses.
    if (extended_register(first) && instruction.opcode != X64_STACK_ADDRESS) {
        if (instruction.opcode == X64_CMP)
            return first.width == WIDTH_64 && first.reg != X64_R10 &&
                   second.kind == OPERAND_IMMEDIATE && second.immediate == 0;
        return instruction.opcode == X64_MOV && first.width == WIDTH_64 && valid_slot(second);
    }
    if (extended_register(second)) {
        if (instruction.opcode != X64_MOV || second.width != WIDTH_64) return false;
        if (valid_slot(first)) return true;
        return first.kind == OPERAND_REGISTER && first.reg == X64_RAX &&
               first.width == WIDTH_64 && (second.reg == X64_R8 || second.reg == X64_R9);
    }

    switch (instruction.opcode) {
    case MACHINE_LABEL:
    case X64_JNE:
    case X64_JMP:
        if (first.kind == OPERAND_BLOCK_LABEL) return second.kind == OPERAND_NONE;
        if (first.kind == OPERAND_DIVISION_LABEL) return second.kind == OPERAND_NONE;
        return first.kind == OPERAND_LABEL && first.label && first.label[0]
            && second.kind == OPERAND_NONE;
    case X64_STACK_ADDRESS:
        return first.kind == OPERAND_REGISTER && first.width == WIDTH_64 &&
               (first.reg == X64_R10 || first.reg == X64_RAX || argument_register(first.reg)) &&
               second.kind == OPERAND_STACK && valid_slot(second);
    case X64_CALL_INDIRECT:
        return first.kind == OPERAND_STACK && valid_slot(first)
            && second.kind == OPERAND_NONE;
    case X64_GOT_LOAD:
    case X64_FUNCTION_ADDRESS:
    case X64_LEA:
        return register_name(first) && first.width == WIDTH_64
            && second.kind == OPERAND_LABEL && second.label && second.label[0];
    case X64_DIV:
    case X64_IDIV:
        return register_name(first) && first.width >= WIDTH_32 && second.kind == OPERAND_NONE;
    case X64_JE:
    case X64_JAE:
    case X64_CALL:
        return first.kind == OPERAND_LABEL && first.label != NULL
            && first.label[0] != '\0' && second.kind == OPERAND_NONE;

    case X64_PUSH:
    case X64_POP:
        return register_name(first) && first.width == WIDTH_64
            && second.kind == OPERAND_NONE;
    case X64_MOVSX:
    case X64_MOVZX:
        return register_name(first) && first.width >= WIDTH_32
            && register_name(second)
            && (second.width == WIDTH_8 || second.width == WIDTH_16);
    case X64_MOVSXD:
        return register_name(first) && first.width == WIDTH_64
            && register_name(second) && second.width == WIDTH_32;
    case X64_SETE:
    case X64_SETNE:
    case X64_SETL:
    case X64_SETLE:
    case X64_SETG:
    case X64_SETGE:
    case X64_SETB:
    case X64_SETBE:
    case X64_SETA:
    case X64_SETAE:
        return register_name(first) && first.width == WIDTH_8
            && second.kind == OPERAND_NONE;
    case X64_POPCNT:
        return register_name(first) && register_name(second)
            && (first.width == WIDTH_32 || first.width == WIDTH_64)
            && second.width == first.width;
    case X64_NEG:
    case X64_NOT:
        return register_name(first) && first.width >= WIDTH_32
            && second.kind == OPERAND_NONE;
    case X64_SHL:
    case X64_SHR:
    case X64_SAR:
        return register_name(first) && first.width >= WIDTH_32
            && second.kind == OPERAND_REGISTER && second.reg == X64_RCX
            && second.width == WIDTH_8;
    case X64_CMP:
        if (!register_name(first) || first.width != WIDTH_64) return false;
        if (second.kind == OPERAND_IMMEDIATE) return second.immediate <= INT32_MAX;
        return register_name(second) && second.width == WIDTH_64;
    case X64_AND:
    case X64_OR:
    case X64_XOR:
    case X64_ADD:
    case X64_SUB:
    case X64_IMUL:
        if (!register_name(first) || first.width < WIDTH_32) return false;
        if (instruction.opcode == X64_SUB && first.width == WIDTH_64
            && second.kind == OPERAND_IMMEDIATE) {
            return second.immediate <= INT32_MAX;
        }
        return register_name(second) && first.width == second.width;

    case X64_MOV:
        if (first.kind == OPERAND_INDIRECT)
            return is_register64(second, X64_RAX) && first.reg == X64_R10 &&
                   valid_indirect_word(first);
        if (second.kind == OPERAND_INDIRECT)
            return is_register64(first, X64_RAX) && valid_indirect_word(second) &&
                   (second.reg == X64_R10 || argument_register(second.reg));
        if (second.kind == OPERAND_TRACE_LOAD) {
            if (!register_name(first) || first.width != second.width) return false;
            if (second.reg == X64_RBP && second.width == WIDTH_64)
                return second.offset == 0 || second.offset == 8;
            return second.reg == X64_RDX && second.width == WIDTH_32
                && (second.offset == 0 || second.offset == 4 || second.offset == 8);
        }
        if (valid_slot(first)) {
            return register_name(second) && second.width == WIDTH_64;
        }
        if (valid_slot(second)) {
            return register_name(first) && first.width == WIDTH_64;
        }
        if (!register_name(first) || first.width < WIDTH_32) {
            return false;
        }
        if (second.kind == OPERAND_IMMEDIATE) {
            return first.width == WIDTH_64 || second.immediate <= UINT32_MAX;
        }
        return register_name(second) != NULL && first.width == second.width;

    case X64_CDQ:
    case X64_CQO:
    case X64_RET:
    case X64_SYSCALL:
        return first.kind == OPERAND_NONE && second.kind == OPERAND_NONE;
    }
    return false;
}

// Check the ranges against definitions in order. Checking the byte total alone
// would miss two values assigned to the same slots.
static bool verify_frame(const MachineFunction *fn, const IrFunction *body, size_t outgoing) {
    if ((body->value_count && (!fn->value_types || !fn->values)) ||
        (body->local_count && !fn->locals) ||
        fn->slot_count > MAX_FRAME_SLOTS) return false;
    size_t next = 0;
    for (size_t pc = 0; pc < body->count; pc++) {
        const IrInstruction *op = &body->instructions[pc];
        TypeId type = ir_result_type(op);
        if (type == TYPE_UNKNOWN) continue;
        if (fn->value_types[op->result] != type) return false;
        ComponentRange range = fn->values[op->result];
        if (range.first != next || range.count != component_slots(body, type) ||
            range.count > fn->slot_count - next) return false;
        next += range.count;
    }
    for (size_t i = 0; i < body->local_count; i++) {
        ComponentRange range = fn->locals[i];
        if (range.first != next || range.count != component_slots(body, body->local_types[i]) ||
            range.count > fn->slot_count - next) return false;
        next += range.count;
    }
    size_t saved = component_slots(body, body->result_kind) > 2 ? 1 : 0;
    if (fn->result_address.first != next || fn->result_address.count != saved) return false;
    next += saved;
    // Check the size independently of the planner's rounding calculation.
    if (next != fn->slot_count || outgoing > MAX_FRAME_SLOTS - next ||
        fn->frame_size % STACK_ALIGNMENT != 0) return false;
    size_t minimum = (next + outgoing) * SLOT_BYTES;
    return fn->frame_size >= minimum && fn->frame_size - minimum < STACK_ALIGNMENT;
}

// valid_instruction has already checked the width and alignment of each move.
static bool slot_in_frame(MachineOperand operand, const MachineFunction *fn,
                          size_t incoming, size_t outgoing) {
    size_t slot = operand.offset / SLOT_BYTES;
    switch (operand.kind) {
    case OPERAND_STACK:
        return slot > 0 && slot <= fn->slot_count;
    case OPERAND_INCOMING: {
        size_t index = (operand.offset - FIRST_STACK_ARGUMENT) / SLOT_BYTES;
        return index < incoming;
    }
    case OPERAND_OUTGOING:
        return slot < outgoing;
    default:
        return true;
    }
}

// Match address producers, calls and returns in program order.
static const char *site_name(IrOpcode op) {
    switch (op) {
    case IR_FUNCTION_REF:  return "function address";
    case IR_CALL:          return "call";
    case IR_CALL_INDIRECT: return "indirect call";
    case IR_LINUX_SYSCALL: return "syscall";
    case IR_RETURN:        return "return";
    default:               return NULL;
    }
}

static bool same_location(Token a, Token b) {
    return a.source_id == b.source_id && a.start == b.start &&
           a.length == b.length && a.line == b.line && a.column == b.column;
}

// A load reads the slot. A store writes it.
static bool moves_word(MachineInstruction move, MachineRegister id, size_t index, bool load) {
    MachineOperand r = load ? move.first : move.second;
    MachineOperand slot = load ? move.second : move.first;
    return move.opcode == X64_MOV &&
           r.kind == OPERAND_REGISTER && r.reg == id && r.width == WIDTH_64 &&
           slot.kind == OPERAND_STACK && slot.offset == (index + 1) * SLOT_BYTES;
}

static bool moves_slot(const MachineFunction *fn, MachineInstruction move,
                       MachineRegister id, size_t value, bool load) {
    return moves_word(move, id, fn->values[value].first, load);
}

// The selector places the loads and the result store next to syscall.
static bool verify_syscall(const MachineProgram *program, const MachineFunction *fn,
                           size_t i, const IrInstruction *request) {
    const MachineInstruction *code = program->instructions;
    size_t n = request->argument_count;
    if (n > LINUX_X64_MAX_WORDS || i - fn->begin < n + 1 || fn->end - i < 2) {
        fprintf(stderr, "backend: incomplete syscall in %s at instruction %zu\n", fn->symbol, i);
        return false;
    }

    size_t first = i - 1 - n;
    for (size_t j = 0; j < n; j++) {
        if (!moves_slot(fn, code[first + j], syscall_registers[j], request->arguments[j].index, true)) {
            fprintf(stderr, "backend: wrong syscall argument %zu in %s at instruction %zu\n",
                    j + 1, fn->symbol, first + j);
            return false;
        }
    }
    if (!moves_slot(fn, code[i - 1], X64_RAX, request->operand, true)) {
        fprintf(stderr, "backend: wrong syscall number load in %s at instruction %zu\n",
                fn->symbol, i - 1);
        return false;
    }
    if (!moves_slot(fn, code[i + 1], X64_RAX, request->result, false)) {
        fprintf(stderr, "backend: wrong syscall result store in %s at instruction %zu\n",
                fn->symbol, i + 1);
        return false;
    }
    return true;
}

// Both sides of the verifier use the ABI order independently of the selector.
static const MachineRegister expected_registers[] = {
    X64_RDI, X64_RSI, X64_RDX, X64_RCX, X64_R8, X64_R9
};

enum {
    EXPECTED_REGISTERS = sizeof expected_registers / sizeof expected_registers[0]
};

static bool forms_address(MachineInstruction op, MachineRegister id, size_t first) {
    return op.opcode == X64_STACK_ADDRESS && is_register64(op.first, id) &&
           op.second.kind == OPERAND_STACK && op.second.offset == (first + 1) * SLOT_BYTES;
}

// The selector emits a contiguous sequence of argument moves before each call.
// Derive the destinations from the ABI independently of argument_location.
static bool verify_call_arguments(const MachineProgram *program, const MachineFunction *fn,
                                  size_t i, const IrInstruction *call, size_t count,
                                  size_t addresses) {
    const MachineInstruction *code = program->instructions;
    size_t cursor = i;

    // The last argument may itself be an address. Only a wide result
    // requires an extra address in r10 immediately before the call.
    if (call->type != TYPE_UNIT && fn->values[call->result].count > 2) {
        if (!addresses || cursor == fn->begin ||
            !forms_address(code[--cursor], X64_R10, fn->values[call->result].first)) {
            fprintf(stderr, "backend: wrong result destination in %s at instruction %zu\n",
                    fn->symbol, i);
            return false;
        }
        addresses--;
    }

    size_t stack = count > EXPECTED_REGISTERS ? count - EXPECTED_REGISTERS : 0;
    size_t available = cursor - fn->begin;
    if (count > available || stack > available - count) {
        fprintf(stderr, "backend: incomplete arguments in %s at instruction %zu\n", fn->symbol, i);
        return false;
    }

    // Work backwards from the call. Stack arguments need two moves.
    size_t physical = count;
    for (size_t n = call->argument_count; n > 0; n--) {
        IrArgument argument = call->arguments[n - 1];
        if (argument.kind == IR_ARGUMENT_UNIT) continue;

        ComponentRange range = fn->values[argument.index];
        bool indirect = range.count > 2;
        size_t words = indirect ? 1 : range.count;
        if (words > physical) return false;
        // The last component of the last argument is closest to the call.
        for (size_t k = words; k > 0; k--) {
            size_t j = --physical;
            MachineRegister dest;
            if (j < EXPECTED_REGISTERS) {
                dest = expected_registers[j];
            } else {
                MachineInstruction store = code[--cursor];
                if (store.opcode != X64_MOV || store.first.kind != OPERAND_OUTGOING ||
                    store.first.offset != (j - EXPECTED_REGISTERS) * SLOT_BYTES ||
                    store.second.kind != OPERAND_REGISTER || store.second.reg != X64_RAX ||
                    store.second.width != WIDTH_64) {
                    fprintf(stderr, "backend: wrong outgoing argument %zu in %s at instruction %zu\n",
                            n, fn->symbol, cursor);
                    return false;
                }
                dest = X64_RAX;
            }
            if (indirect) {
                if (!addresses || !forms_address(code[--cursor], dest, range.first)) {
                    fprintf(stderr, "backend: wrong argument %zu address in %s at instruction %zu\n",
                            n, fn->symbol, cursor);
                    return false;
                }
                addresses--;
            } else if (!moves_word(code[--cursor], dest, range.first + k - 1, true)) {
                fprintf(stderr, "backend: wrong argument %zu load in %s at instruction %zu\n",
                        n, fn->symbol, cursor);
                return false;
            }
        }
    }
    if (addresses) {
        fprintf(stderr, "backend: unexpected address before call in %s\n", fn->symbol);
        return false;
    }
    return physical == 0;
}

// Both operands must be views of the return register.
static bool result_move(MachineInstruction move, MachineOpcode opcode,
                        RegisterWidth to, RegisterWidth from) {
    return move.opcode == opcode &&
           move.first.kind == OPERAND_REGISTER && move.first.reg == X64_RAX &&
           move.first.width == to &&
           move.second.kind == OPERAND_REGISTER && move.second.reg == X64_RAX &&
           move.second.width == from;
}

static bool valid_result_extension(MachineInstruction move, TypeId type) {
    switch (type) {
    case TYPE_I8:   return result_move(move, X64_MOVSX, WIDTH_64, WIDTH_8);
    case TYPE_I16:  return result_move(move, X64_MOVSX, WIDTH_64, WIDTH_16);
    case TYPE_I32:  return result_move(move, X64_MOVSXD, WIDTH_64, WIDTH_32);
    case TYPE_BOOL:
    case TYPE_U8:   return result_move(move, X64_MOVZX, WIDTH_32, WIDTH_8);
    case TYPE_U16:  return result_move(move, X64_MOVZX, WIDTH_32, WIDTH_16);
    case TYPE_U32:  return result_move(move, X64_MOV, WIDTH_32, WIDTH_32);
    default:        return false;
    }
}

static bool reads_return_register(MachineInstruction move) {
    if (move.opcode != X64_MOV && move.opcode != X64_MOVSX &&
        move.opcode != X64_MOVZX && move.opcode != X64_MOVSXD) return false;
    return move.second.kind == OPERAND_REGISTER &&
           (move.second.reg == X64_RAX || move.second.reg == X64_RDX);
}

// The branch must reach this site's diagnostic, even when several checks
// in the same function compare the same register against zero.
static bool verify_callback_check(const MachineProgram *program, size_t cursor, size_t end,
                                  MachineRegister reg_id, RuntimeFault fault, Token at) {
    if (cursor >= end || end - cursor < 2) return false;
    const MachineInstruction *cmp = &program->instructions[cursor];
    const MachineInstruction *jump = cmp + 1;
    if (cmp->opcode != X64_CMP || !is_register64(cmp->first, reg_id) ||
        cmp->second.kind != OPERAND_IMMEDIATE || cmp->second.immediate != 0 ||
        jump->opcode != X64_JE || !same_location(jump->token, at)) return false;

    // valid_instruction has already checked the jump's label operand.
    for (const Diagnostic *d = program->diagnostics; d; d = d->next) {
        if (d->branch == cursor + 1)
            return d->fault == fault && string_equals(d->handler, jump->first.label);
    }
    return false;
}

// Check the convention independently of the selector's register table.
static bool verify_result_words(const MachineInstruction *code, size_t available,
                                ComponentRange range, ResultTransfer direction) {
    if (range.count > 2 || range.count > available) return false;
    for (size_t i = 0; i < range.count; i++) {
        MachineRegister expected = i == 0 ? X64_RAX : X64_RDX;
        if (!moves_word(code[i], expected, range.first + i, direction == RETURN_WORDS))
            return false;
    }
    return true;
}

// At ret, walk back over pop rbp and mov rsp, rbp to the completed result.
static bool verify_return(const MachineProgram *program, const MachineFunction *fn,
                          size_t i, const IrInstruction *op) {
    const MachineInstruction *code = program->instructions;
    if (i - fn->begin < 2) return false;
    MachineInstruction reset = code[i - 2];
    MachineInstruction pop = code[i - 1];
    if (reset.opcode != X64_MOV || !is_register64(reset.first, X64_RSP) ||
        !is_register64(reset.second, X64_RBP) ||
        pop.opcode != X64_POP || !is_register64(pop.first, X64_RBP)) return false;

    ComponentRange range = {0};
    if (op->type != TYPE_UNIT) range = fn->values[op->operand];
    if (range.count > 2) {
        // One reload and two moves per component precede the epilogue.
        size_t available = i - fn->begin - 2;
        if (available == 0 || range.count > (available - 1) / 2) return false;
        size_t cursor = i - 2 - (1 + 2 * range.count);
        if (!moves_word(code[cursor++], X64_R10, fn->result_address.first, true)) return false;
        for (size_t k = 0; k < range.count; k++) {
            if (!moves_word(code[cursor++], X64_RAX, range.first + k, true)) return false;
            MachineInstruction store = code[cursor++];
            if (store.first.kind != OPERAND_INDIRECT || store.first.offset != k * SLOT_BYTES)
                return false;
        }
        return true;
    }
    if (range.count > i - fn->begin - 2) return false;
    size_t start = i - 2 - range.count;
    return verify_result_words(&code[start], range.count, range, RETURN_WORDS);
}

static bool verify_call_result(const MachineProgram *program, const MachineFunction *fn,
                               size_t i, const IrInstruction *call, FunctionAbi abi) {
    const MachineInstruction *code = program->instructions;
    size_t cursor = i + 1;
    TypeId type = call->type;
    if (type == TYPE_UNIT) {
        // The selector places result moves immediately after the call.
        if (cursor < fn->end && reads_return_register(code[cursor])) {
            fprintf(stderr, "backend: unexpected result move in %s after unit call at instruction %zu\n",
                    fn->symbol, i);
            return false;
        }
        return true;
    }

    if (aggregate_for(program->types, type)) {
        ComponentRange range = fn->values[call->result];
        // Only a register result needs collection after the call.
        if (range.count > REGISTER_RESULTS) range.count = 0;
        if (abi != ABI_AVA ||
            !verify_result_words(&code[cursor], fn->end - cursor, range, COLLECT_WORDS)) {
            fprintf(stderr, "backend: invalid aggregate result in %s after call at instruction %zu\n",
                    fn->symbol, i);
            return false;
        }
        cursor += range.count;
        if (cursor < fn->end && reads_return_register(code[cursor])) {
            fprintf(stderr, "backend: extra result move in %s after call at instruction %zu\n",
                    fn->symbol, i);
            return false;
        }
        return true;
    }

    bool callback = signature_for(program->types, type) != NULL;
    if (callback && abi == ABI_C &&
        (call->opcode == IR_CALL_INDIRECT || program->functions[call->function_index].external)) {
        if (!verify_callback_check(program, cursor, fn->end, X64_RAX,
                                   NULL_CALLBACK_RESULT, call->token)) {
            fprintf(stderr, "backend: invalid callback result check in %s after call at instruction %zu\n",
                    fn->symbol, i);
            return false;
        }
        cursor += 2;
    }

    bool full_slot = callback || type == TYPE_I64 ||
                     type == TYPE_U64 || type == TYPE_USIZE ||
                     (type == TYPE_BOOL && abi == ABI_AVA);
    if (!full_slot) {
        if (cursor >= fn->end || !valid_result_extension(code[cursor], type)) {
            fprintf(stderr, "backend: wrong result extension in %s after call at instruction %zu\n",
                    fn->symbol, i);
            return false;
        }
        cursor++;
    }
    if (cursor >= fn->end || !moves_slot(fn, code[cursor], X64_RAX, call->result, false)) {
        fprintf(stderr, "backend: wrong result store in %s after call at instruction %zu\n",
                fn->symbol, i);
        return false;
    }
    return true;
}

// Skip the saved rbp and the return address before the stack arguments.
static size_t incoming_offset(size_t position) {
    return (2 + position - EXPECTED_REGISTERS) * SLOT_BYTES;
}

static bool loads_input(MachineInstruction move, size_t position) {
    if (move.opcode != X64_MOV || !is_register64(move.first, X64_RAX)) return false;
    if (position < EXPECTED_REGISTERS)
        return is_register64(move.second, expected_registers[position]);

    return move.second.kind == OPERAND_INCOMING && move.second.offset == incoming_offset(position);
}

// The address lives in its incoming register, or arrives on the stack.
// Check the base and each offset as well as the receiving private slots.
static bool verify_wide_input(const MachineInstruction *code, size_t *cursor, size_t end,
                              size_t position, ComponentRange range) {
    MachineRegister base;
    if (position < EXPECTED_REGISTERS) {
        base = expected_registers[position];
    } else {
        base = X64_R10;
        if (*cursor >= end) return false;
        MachineInstruction load = code[(*cursor)++];
        if (load.opcode != X64_MOV || !is_register64(load.first, base) ||
            load.second.kind != OPERAND_INCOMING ||
            load.second.offset != incoming_offset(position)) return false;
    }
    if (range.count > (end - *cursor) / 2) return false;
    for (size_t k = 0; k < range.count; k++) {
        MachineInstruction load = code[(*cursor)++];
        if (load.opcode != X64_MOV || !is_register64(load.first, X64_RAX) ||
            load.second.kind != OPERAND_INDIRECT || load.second.reg != base ||
            load.second.offset != k * SLOT_BYTES) return false;
        if (!moves_word(code[(*cursor)++], X64_RAX, range.first + k, false)) return false;
    }
    return true;
}

// The IR verifier has checked the parameter prefix and its result numbers.
static bool verify_parameters(const MachineProgram *program, const MachineFunction *fn,
                              const IrFunction *body, size_t cursor) {
    const MachineInstruction *code = program->instructions;
    size_t end = fn->params_end;
    if (end < cursor || end > fn->end) {
        fprintf(stderr, "backend: invalid parameter range in %s\n", fn->symbol);
        return false;
    }

    size_t physical = 0;
    for (size_t i = 0; i < body->parameter_count; i++) {
        const IrInstruction *param = &body->instructions[i];
        TypeId type = param->type;
        if (type == TYPE_UNIT) continue;

        bool callback = signature_for(program->types, type) != NULL;
        bool extend = body->abi == ABI_C && !callback &&
                      type != TYPE_I64 && type != TYPE_U64 && type != TYPE_USIZE;
        ComponentRange range = fn->values[param->result];
        if (range.count > 2) {
            if (body->abi != ABI_AVA ||
                !verify_wide_input(code, &cursor, end, physical, range)) {
                fprintf(stderr, "backend: wrong copy for parameter %zu of %s\n", i + 1, fn->symbol);
                return false;
            }
            physical++;
            continue;
        }
        for (size_t k = 0; k < range.count; k++) {
            MachineRegister source;
            if (extend || physical >= EXPECTED_REGISTERS) {
                if (cursor >= end || !loads_input(code[cursor], physical)) {
                    fprintf(stderr, "backend: parameter %zu of %s: expected mov rax, ",
                            i + 1, fn->symbol);
                    if (physical < EXPECTED_REGISTERS)
                        fprintf(stderr, "%s\n", register_name(reg(expected_registers[physical], WIDTH_64)));
                    else
                        fprintf(stderr, "[rbp + %zu]\n", incoming_offset(physical));
                    return false;
                }
                cursor++;
                source = X64_RAX;
            } else {
                source = expected_registers[physical];
            }

            if (extend) {
                if (cursor >= end || !valid_result_extension(code[cursor], type)) {
                    fprintf(stderr, "backend: parameter %zu of %s: expected extension for %s\n",
                            i + 1, fn->symbol, type_names[type]);
                    return false;
                }
                cursor++;
            }
            if (body->abi == ABI_C && callback) {
                if (!verify_callback_check(program, cursor, end, source,
                                           NULL_CALLBACK_ARGUMENT, param->token)) {
                    fprintf(stderr, "backend: invalid callback check for parameter %zu of %s\n",
                            i + 1, fn->symbol);
                    return false;
                }
                cursor += 2;
            }
            if (cursor >= end || !moves_word(code[cursor], source, range.first + k, false)) {
                fprintf(stderr, "backend: parameter %zu of %s: expected mov [rbp - %zu], %s\n",
                        i + 1, fn->symbol, (range.first + k + 1) * SLOT_BYTES,
                        register_name(reg(source, WIDTH_64)));
                return false;
            }
            cursor++;
            physical++;
        }
    }

    if (cursor != end) {
        fprintf(stderr, "backend: extra parameter instructions in %s\n", fn->symbol);
        return false;
    }
    return true;
}

// The address source, destination register and saved result must all agree.
static bool verify_function_address(const MachineProgram *program,
                                    const MachineFunction *fn, size_t i,
                                    const IrInstruction *op) {
    MachineInstruction item = program->instructions[i];
    const MachineFunction *target = &program->functions[op->function_index];
    if (item.function_index != op->function_index ||
        (item.opcode == X64_GOT_LOAD) != target->external ||
        !target->symbol || !string_equals(item.second.label, target->symbol) ||
        !is_register64(item.first, X64_RAX) || i + 1 >= fn->end ||
        !moves_slot(fn, program->instructions[i + 1], X64_RAX, op->result, false)) {
        fprintf(stderr, "backend: wrong function address in %s at instruction %zu\n",
                fn->symbol, i);
        return false;
    }
    return true;
}

static bool verify_body(const MachineProgram *program, size_t index,
                        const IrFunction *body) {
    const MachineFunction *function = &program->functions[index];
    size_t begin = function->begin;
    size_t end = function->end;
    size_t inputs = 0;
    for (size_t i = 0; i < body->parameter_count; i++) {
        size_t components = component_slots(body, body->parameters[i].type_kind);
        inputs += components > 2 ? 1 : components;
    }
    size_t incoming = inputs > EXPECTED_REGISTERS ? inputs - EXPECTED_REGISTERS : 0;
    size_t outgoing = outgoing_slots(body);
    if (!verify_frame(function, body, outgoing)) {
        fprintf(stderr, "backend: invalid frame layout in %s\n", function->symbol);
        return false;
    }

    // The entry label, push rbp and mov rbp, rsp precede the reservation.
    if (end - begin < 4) {
        fprintf(stderr, "backend: incomplete prologue in %s\n", function->symbol);
        return false;
    }
    MachineInstruction push = program->instructions[begin + 1];
    MachineInstruction frame = program->instructions[begin + 2];
    if (push.opcode != X64_PUSH || !is_register64(push.first, X64_RBP) ||
        frame.opcode != X64_MOV || !is_register64(frame.first, X64_RBP) ||
        !is_register64(frame.second, X64_RSP)) {
        fprintf(stderr, "backend: invalid frame setup in %s\n", function->symbol);
        return false;
    }
    MachineInstruction reserve = program->instructions[begin + 3];
    if (reserve.opcode != X64_SUB || reserve.first.kind != OPERAND_REGISTER ||
        reserve.first.reg != X64_RSP || reserve.first.width != WIDTH_64 ||
        reserve.second.kind != OPERAND_IMMEDIATE ||
        reserve.second.immediate != function->frame_size) {
        fprintf(stderr, "backend: invalid stack reservation in %s\n", function->symbol);
        return false;
    }

    size_t parameters = begin + 4;
    if (function->result_address.count) {
        if (parameters == end ||
            !moves_word(program->instructions[parameters], X64_R10,
                        function->result_address.first, false)) {
            fprintf(stderr, "backend: missing saved result address in %s\n", function->symbol);
            return false;
        }
        parameters++;
    }
    if (!verify_parameters(program, function, body, parameters)) return false;
    size_t stores = 0;
    size_t addresses = 0;

    size_t pc = 0;
    for (size_t i = begin; i < end; i++) {
        MachineInstruction item = program->instructions[i];
        if (item.first.kind == OPERAND_INCOMING || item.second.kind == OPERAND_OUTGOING ||
            !slot_in_frame(item.first, function, incoming, outgoing) ||
            !slot_in_frame(item.second, function, incoming, outgoing)) {
            fprintf(stderr, "backend: invalid stack slot in %s at instruction %zu\n",
                    function->symbol, i);
            return false;
        }
        if (function->result_address.count && i != begin + 4 &&
            item.first.kind == OPERAND_STACK && item.opcode == X64_MOV &&
            item.first.offset == (function->result_address.first + 1) * SLOT_BYTES) {
            fprintf(stderr, "backend: saved result address overwritten in %s\n", function->symbol);
            return false;
        }
        if (item.opcode == X64_STACK_ADDRESS) addresses++;
        if (item.second.kind == OPERAND_INDIRECT &&
            (i < parameters || i >= function->params_end)) {
            fprintf(stderr, "backend: misplaced argument load in %s\n", function->symbol);
            return false;
        }
        if (item.first.kind == OPERAND_INDIRECT) stores++;
        IrOpcode expected;
        switch (item.opcode) {
        case X64_GOT_LOAD:
        case X64_FUNCTION_ADDRESS: expected = IR_FUNCTION_REF; break;
        case X64_CALL:             expected = IR_CALL; break;
        case X64_CALL_INDIRECT:    expected = IR_CALL_INDIRECT; break;
        case X64_SYSCALL:          expected = IR_LINUX_SYSCALL; break;
        case X64_RET:              expected = IR_RETURN; break;
        default: continue;
        }

        while (pc < body->count && !site_name(body->instructions[pc].opcode)) pc++;
        const char *kind = site_name(expected);
        if (pc == body->count) {
            fprintf(stderr, "backend: unexpected %s in %s\n", kind, function->symbol);
            return false;
        }

        const IrInstruction *op = &body->instructions[pc++];
        if (op->opcode != expected) {
            fprintf(stderr, "backend: wrong call order in %s at instruction %zu\n",
                    function->symbol, i);
            return false;
        }
        if (expected == IR_RETURN) {
            size_t words = component_slots(body, op->type);
            if (stores != (words > 2 ? words : 0) || !verify_return(program, function, i, op)) {
                fprintf(stderr, "backend: invalid return in %s at instruction %zu\n",
                        function->symbol, i);
                return false;
            }
            stores = 0;
            continue;
        }
        if (!same_location(item.token, op->token)) {
            fprintf(stderr, "backend: wrong %s location in %s at instruction %zu\n",
                    kind, function->symbol, i);
            return false;
        }
        if (expected == IR_LINUX_SYSCALL) {
            if (!verify_syscall(program, function, i, op)) return false;
            continue;
        }
        if (expected == IR_FUNCTION_REF) {
            if (!verify_function_address(program, function, i, op)) return false;
            continue;
        }

        if (expected == IR_CALL_INDIRECT) {
            if (item.first.offset != value_slot(function, op->operand).offset) {
                fprintf(stderr, "backend: wrong callee slot in %s at instruction %zu\n",
                        function->symbol, i);
                return false;
            }
        } else {
            size_t target = op->function_index;
            const char *symbol = program->functions[target].symbol;
            if (item.function_index != target || !symbol ||
                !string_equals(item.first.label, symbol)) {
                fprintf(stderr, "backend: wrong call target in %s at instruction %zu\n",
                        function->symbol, i);
                return false;
            }
        }
        const Signature *signature = call_signature(body->owner, op);
        size_t words = physical_argument_count(body, signature);
        if (!verify_call_arguments(program, function, i, op, words, addresses) ||
            !verify_call_result(program, function, i, op, signature->abi)) {
            return false;
        }
        addresses = 0;
    }

    if (addresses) {
        fprintf(stderr, "backend: unexpected stack address in %s\n", function->symbol);
        return false;
    }
    if (stores) {
        fprintf(stderr, "backend: unexpected result store in %s\n", function->symbol);
        return false;
    }
    for (; pc < body->count; pc++) {
        const char *kind = site_name(body->instructions[pc].opcode);
        if (kind) {
            fprintf(stderr, "backend: missing %s in %s\n", kind, function->symbol);
            return false;
        }
    }
    return true;
}

static bool valid_external_symbol(const Sources *sources, const Function *decl,
                                  const char *symbol) {
    if (!symbol) return false;
    if (is_external_ava(decl))
        return decl->external_symbol && string_equals(decl->external_symbol, symbol);

    const Source *source = &sources->items[decl->name.source_id];
    return is_external_c(decl) && spelling_equals(source, &decl->name, symbol);
}

// A binding can publish a local function under more than one name.
// No binding may publish the instruction range of an external declaration.
static bool verify_ava_exports(const MachineProgram *program, const IrProgram *ir) {
    if (program->declarations->count != ir->function_count) return false;
    for (size_t i = 0; i < ir->function_count; i++) {
        const Function *decl = &program->declarations->functions[i];
        const IrFunction *body = &ir->functions[i];
        bool member = decl->impl_id && body->is_ava_export;
        if (member != (decl->member_symbol != NULL)) return false;
        if (member && (!decl->is_public || body->abi != ABI_AVA ||
                       body_plan(body) != BODY_LOCAL || !body->count)) return false;
    }
    const Module *root = program->root;
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *entry = &root->names[i];
        if (entry->kind != NAME_FUNCTION) {
            if (entry->export_symbol) return false;
            continue;
        }
        if (entry->target >= ir->function_count) return false;
        const IrFunction *body = &ir->functions[entry->target];
        bool published = entry->is_public && body->is_ava_export;
        if (published != (entry->export_symbol != NULL)) return false;
        if (published && (body->abi != ABI_AVA || body_plan(body) != BODY_LOCAL ||
                          !body->count)) return false;
    }
    return true;
}

static bool verify_machine(const Compilation *compilation,
                           const MachineProgram *program, const IrProgram *ir) {
    for (size_t i = 0; i < program->count; i++) {
        MachineInstruction item = program->instructions[i];
        if (!valid_instruction(item)) {
            fprintf(stderr, "invalid machine instruction at index %zu\n", i);
            return false;
        }
        if (item.opcode == X64_POPCNT &&
            (!string_equals(compilation->target->arch, "x86_64") ||
             !feature_enabled(compilation, FEATURE_POPCNT))) {
            fprintf(stderr, "backend: POPCNT unavailable at instruction %zu\n", i);
            return false;
        }
    }

    size_t next = program->startup_end;
    bool library = compilation->kind == COMPILE_LIBRARY;
    if (next > program->count || program->function_count != ir->function_count ||
        (library && (next != 0 || ir->main_index != NO_MAIN)) ||
        (!library && (next < 3 || ir->main_index >= program->function_count))) {
        fputs("backend: invalid machine program layout\n", stderr);
        return false;
    }
    if (!verify_ava_exports(program, ir)) {
        fputs("backend: invalid Ava export\n", stderr);
        return false;
    }

    size_t expected_traces = 0;
    for (size_t i = 0; i < program->function_count; i++) {
        const MachineFunction *function = &program->functions[i];
        const IrFunction *body = &ir->functions[i];
        if (function->external != (body_plan(body) == BODY_EXTERNAL) ||
            function->is_c_export != body->is_c_export) {
            fputs("backend: wrong machine function kind\n", stderr);
            return false;
        }
        if (function->external) {
            const Function *decl = &compilation->program.functions[i];
            if (body->count || function->begin || function->end ||
                !valid_external_symbol(ir->sources, decl, function->symbol)) {
                fputs("backend: invalid external function\n", stderr);
                return false;
            }
            continue;
        }
        if (function->is_c_export) {
            const Source *source = &ir->sources->items[body->name.source_id];
            if (body->abi != ABI_C || !function->symbol ||
                !spelling_equals(source, &body->name, function->symbol)) {
                fputs("backend: invalid C export\n", stderr);
                return false;
            }
        }
        if (!body->count && !function->symbol) continue;
        if (!body->count || !function->symbol || function->begin != next ||
            function->end <= next || function->end > program->count) {
            fputs("invalid machine function range\n", stderr);
            return false;
        }
        MachineInstruction entry = program->instructions[next];
        if (entry.opcode != MACHINE_LABEL || entry.first.kind != OPERAND_LABEL ||
            !string_equals(entry.first.label, function->symbol)) {
            fputs("invalid machine function entry\n", stderr);
            return false;
        }
        if (!verify_body(program, i, body)) return false;
        // Derive the expected count independently from the IR.
        if (program->diagnostics) {
            for (size_t pc = 0; pc < body->count; pc++) {
                const IrInstruction *call = &body->instructions[pc];
                if (call->opcode == IR_CALL_INDIRECT ||
                    (call->opcode == IR_CALL &&
                     body_plan(&ir->functions[call->function_index]) == BODY_LOCAL))
                    expected_traces++;
            }
        }
        next = function->end;
    }

    if (expected_traces != program->trace_count) {
        fputs("backend: wrong call trace count\n", stderr);
        return false;
    }

    // Only the startup stub calls main outside the generated bodies.
    if (!library) {
        MachineInstruction entry = program->instructions[0];
        if (entry.opcode != MACHINE_LABEL || entry.first.kind != OPERAND_LABEL ||
            !string_equals(entry.first.label, "_start")) {
            fputs("backend: missing startup label\n", stderr);
            return false;
        }
        const char *main_symbol = program->functions[ir->main_index].symbol;
        MachineInstruction clear = program->instructions[1];
        if (clear.opcode != X64_XOR || clear.first.reg != X64_RBP || clear.second.reg != X64_RBP ||
            clear.first.width != WIDTH_32 || clear.second.width != WIDTH_32) {
            fputs("backend: missing frame sentinel\n", stderr);
            return false;
        }
        MachineInstruction start = program->instructions[2];
        if (!main_symbol || start.opcode != X64_CALL ||
            !string_equals(start.first.label, main_symbol)) {
            fputs("backend: startup must call main\n", stderr);
            return false;
        }
    }
    for (size_t i = 0; i < program->count; i++) {
        if (i >= program->startup_end && i < next) continue;
        MachineOpcode op = program->instructions[i].opcode;
        if (op == X64_STACK_ADDRESS || program->instructions[i].first.kind == OPERAND_INDIRECT ||
            program->instructions[i].second.kind == OPERAND_INDIRECT) {
            fputs("backend: unexpected address transfer outside a function\n", stderr);
            return false;
        }
        if (op == X64_CALL_INDIRECT || op == X64_FUNCTION_ADDRESS || op == X64_GOT_LOAD ||
            ((library || i != 2) && op == X64_CALL)) {
            fputs("backend: unexpected call outside a function\n", stderr);
            return false;
        }
    }
    return true;
}

// Binary output ==============================================================
//
// Instructions and ELF records share a growing byte buffer. Write integers
// in target byte order regardless of the machine running the compiler.

typedef struct {
    uint8_t *bytes;
    size_t count;
    size_t capacity;
} ByteBuffer;

static bool emit_byte(ByteBuffer *buffer, uint8_t byte) {
    if (buffer->count == buffer->capacity) {
        if (buffer->capacity > SIZE_MAX / 2) {
            fputs("machine code is too large\n", stderr);
            return false;
        }

        size_t capacity = buffer->capacity == 0 ? 8 : buffer->capacity * 2;
        uint8_t *bytes = realloc(buffer->bytes, capacity);
        if (bytes == NULL) {
            perror("realloc");
            return false;
        }
        buffer->bytes = bytes;
        buffer->capacity = capacity;
    }

    buffer->bytes[buffer->count] = byte;
    buffer->count++;
    return true;
}

static bool emit_u16_le(ByteBuffer *buffer, uint16_t value) {
    uint8_t low = (uint8_t)value;
    uint8_t high = (uint8_t)(value >> 8);
    return emit_byte(buffer, low) && emit_byte(buffer, high);
}

static bool emit_u32_le(ByteBuffer *buffer, uint32_t value) {
    for (size_t i = 0; i < 4; i++) {
        uint8_t byte = value & 0xff;
        if (!emit_byte(buffer, byte)) return false;
        value >>= 8;
    }
    return true;
}

static bool emit_u64_le(ByteBuffer *buffer, uint64_t value) {
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);
    return emit_u32_le(buffer, low) && emit_u32_le(buffer, high);
}

// Exclusive creation protects an existing file, including the input itself.
static bool write_binary(const char *path, const ByteBuffer *image) {
    FILE *file = fopen(path, "wbx");
    if (!file) {
        perror(path);
        return false;
    }

    size_t written = fwrite(image->bytes, 1, image->count, file);
    int closed = fclose(file);
    if (written != image->count || closed != 0) {
        fprintf(stderr, "could not finish writing '%s'\n", path);
        return false;
    }
    return true;
}

// Encoding x86-64 instructions ===============================================
//
// Instruction sizes determine code offsets. References to messages must
// wait until we know where the data will go relative to the code.

static uint8_t register_code(MachineRegister id) {
    switch (id) {
    case X64_RAX: return 0;
    case X64_RCX: return 1;
    case X64_RBX: return 3;
    case X64_RDX: return 2;
    case X64_RSP: return 4;
    case X64_RBP: return 5;
    case X64_RSI: return 6;
    case X64_RDI: return 7;
    case X64_R8:  return 8;
    case X64_R9:  return 9;
    case X64_R10: return 10;
    }
    abort();
}

static uint8_t modrm(uint8_t mode, uint8_t reg_field, uint8_t rm_field) {
    return (mode << 6) | (reg_field << 3) | rm_field;
}

enum { REX_W = 0x48, REX_R_BIT = 0x04, REX_B_BIT = 0x01, REGISTER_MODE = 3 };

// A 32-bit immediate works here only if sign extension restores all 64 bits.
static bool fits_signed_32(uint64_t bits) {
    return bits <= INT32_MAX || bits >= UINT64_MAX - INT32_MAX;
}

static bool encode_mov(ByteBuffer *buffer, MachineOperand destination,
                       MachineOperand source) {
    if (destination.kind != OPERAND_REGISTER ||
        (source.kind != OPERAND_REGISTER && source.kind != OPERAND_IMMEDIATE)) {
        fputs("encoder: unsupported mov form\n", stderr);
        return false;
    }

    uint8_t dst = register_code(destination.reg);
    bool wide = destination.width == WIDTH_64;
    if (wide) {
        uint8_t prefix = REX_W;
        if (extended_register(source)) prefix |= REX_R_BIT;
        if (!emit_byte(buffer, prefix)) return false;
    }

    if (source.kind == OPERAND_REGISTER) {
        uint8_t src = register_code(source.reg);
        uint8_t operands = modrm(REGISTER_MODE, src & 7, dst);
        return emit_byte(buffer, 0x89) && emit_byte(buffer, operands);
    }

    uint64_t value = source.immediate;
    uint8_t opcode = 0xb8 + dst;
    if (!wide) {
        return emit_byte(buffer, opcode)
            && emit_u32_le(buffer, (uint32_t)value);
    }

    if (fits_signed_32(value)) {
        uint8_t operands = modrm(REGISTER_MODE, 0, dst);
        return emit_byte(buffer, 0xc7)
            && emit_byte(buffer, operands)
            && emit_u32_le(buffer, (uint32_t)value);
    }

    return emit_byte(buffer, opcode) && emit_u64_le(buffer, value);
}

static bool fits_signed_8(int32_t value) {
    return value >= INT8_MIN && value <= INT8_MAX;
}

static bool emit_displacement(ByteBuffer *buffer, int32_t value) {
    if (fits_signed_8(value)) return emit_byte(buffer, (uint8_t)value);
    return emit_u32_le(buffer, (uint32_t)value);
}

// A register and a base-relative memory operand, for both mov and lea.
// The verifier has checked the offset before we convert it to a signed displacement.
static bool encode_memory(ByteBuffer *buffer, uint8_t opcode,
                          MachineRegister id, MachineOperand memory) {
    MachineRegister base;
    int32_t displacement = (int32_t)memory.offset;
    switch (memory.kind) {
    case OPERAND_STACK:
        base = X64_RBP;
        displacement = -displacement;
        break;
    case OPERAND_INCOMING:
        base = X64_RBP;
        break;
    case OPERAND_OUTGOING:
        base = X64_RSP;
        break;
    case OPERAND_INDIRECT:
        base = memory.reg;
        displacement = -displacement;
        break;
    default:
        return false;
    }

    // The register field and the memory base have independent extension bits.
    uint8_t code = register_code(id);
    uint8_t base_code = register_code(base);
    uint8_t prefix = REX_W;
    if (code >= 8) prefix |= REX_R_BIT;
    if (base_code >= 8) prefix |= REX_B_BIT;

    // Mode 00 with r/m 101 means RIP-relative, so [rbp] needs a zero byte.
    uint8_t mode = fits_signed_8(displacement) ? 1 : 2;
    if (displacement == 0 && (base_code & 7) != 5) mode = 0;
    uint8_t operands = modrm(mode, code & 7, base_code & 7);
    if (!emit_byte(buffer, prefix) || !emit_byte(buffer, opcode) ||
        !emit_byte(buffer, operands)) return false;

    // rsp addressing requires a SIB byte even when there is no index.
    const uint8_t no_index_rsp = 0x24;
    if ((base_code & 7) == 4 && !emit_byte(buffer, no_index_rsp)) return false;
    if (mode == 0) return true;
    return emit_displacement(buffer, displacement);
}

static bool encode_frame_reservation(ByteBuffer *buffer, uint64_t bytes) {
    bool short_form = fits_signed_8((int32_t)bytes);
    uint8_t opcode = short_form ? 0x83 : 0x81;
    const uint8_t sub_extension = 5;
    uint8_t operands = modrm(REGISTER_MODE, sub_extension, register_code(X64_RSP));

    return emit_byte(buffer, REX_W) && emit_byte(buffer, opcode)
        && emit_byte(buffer, operands) && emit_displacement(buffer, (int32_t)bytes);
}

static bool encode_popcnt(ByteBuffer *buffer, MachineInstruction instruction) {
    uint8_t dst = register_code(instruction.first.reg);
    uint8_t src = register_code(instruction.second.reg);

    // The mandatory F3 prefix precedes REX.W.
    if (!emit_byte(buffer, 0xf3)) return false;
    if (instruction.first.width == WIDTH_64 && !emit_byte(buffer, REX_W)) return false;

    return emit_byte(buffer, 0x0f)
        && emit_byte(buffer, 0xb8)
        && emit_byte(buffer, modrm(REGISTER_MODE, dst, src));
}

static bool encode_arithmetic(ByteBuffer *buffer, MachineInstruction instruction) {
    MachineOperand first = instruction.first;
    MachineOperand second = instruction.second;
    MachineOpcode op = instruction.opcode;

    if (op == X64_SUB && second.kind == OPERAND_IMMEDIATE) {
        if (first.reg != X64_RSP) {
            fputs("encoder: expected rsp for frame reservation\n", stderr);
            return false;
        }
        return encode_frame_reservation(buffer, second.immediate);
    }

    if (first.width == WIDTH_64 && !emit_byte(buffer, REX_W)) {
        return false;
    }

    uint8_t dst = register_code(first.reg);

    if (op == X64_NEG || op == X64_NOT) {
        uint8_t extension = op == X64_NEG ? 3 : 2;
        uint8_t operands = modrm(REGISTER_MODE, extension, dst);
        return emit_byte(buffer, 0xf7) && emit_byte(buffer, operands);
    }

    uint8_t src = register_code(second.reg);

    if (op == X64_IMUL) {
        uint8_t operands = modrm(REGISTER_MODE, dst, src);
        return emit_byte(buffer, 0x0f)
            && emit_byte(buffer, 0xaf)
            && emit_byte(buffer, operands);
    }

    uint8_t opcode;
    switch (op) {
    case X64_ADD: opcode = 0x01; break;
    case X64_SUB: opcode = 0x29; break;
    case X64_AND: opcode = 0x21; break;
    case X64_OR:  opcode = 0x09; break;
    case X64_XOR: opcode = 0x31; break;
    default: abort();
    }

    uint8_t operands = modrm(REGISTER_MODE, src, dst);
    return emit_byte(buffer, opcode) && emit_byte(buffer, operands);
}

static bool encode_extension(ByteBuffer *buffer, MachineInstruction item) {
    if (item.first.width == WIDTH_64 && !emit_byte(buffer, REX_W)) {
        return false;
    }

    bool from_byte = item.second.width == WIDTH_8;
    uint8_t opcode;
    if (item.opcode == X64_MOVSX) {
        opcode = from_byte ? 0xbe : 0xbf;
    } else {
        opcode = from_byte ? 0xb6 : 0xb7;
    }

    uint8_t dst = register_code(item.first.reg);
    uint8_t src = register_code(item.second.reg);
    return emit_byte(buffer, 0x0f)
        && emit_byte(buffer, opcode)
        && emit_byte(buffer, modrm(REGISTER_MODE, dst, src));
}

static bool encode_compare(ByteBuffer *buffer, MachineInstruction item) {
    // The compared register occupies the r/m field. Its high bit goes in REX.B.
    uint8_t left = register_code(item.first.reg);
    uint8_t prefix = REX_W;
    if (left >= 8) prefix |= REX_B_BIT;
    if (!emit_byte(buffer, prefix)) return false;
    left &= 7;

    if (item.second.kind == OPERAND_REGISTER) {
        uint8_t right = register_code(item.second.reg);
        return emit_byte(buffer, 0x39)
            && emit_byte(buffer, modrm(REGISTER_MODE, right, left));
    }

    uint32_t value = (uint32_t)item.second.immediate;
    bool short_form = value <= INT8_MAX;
    uint8_t opcode = short_form ? 0x83 : 0x81;
    const uint8_t cmp_extension = 7;
    uint8_t operands = modrm(REGISTER_MODE, cmp_extension, left);

    if (!emit_byte(buffer, opcode) || !emit_byte(buffer, operands)) {
        return false;
    }
    if (short_form) return emit_byte(buffer, (uint8_t)value);
    return emit_u32_le(buffer, value);
}

static bool encode_condition(ByteBuffer *buffer, MachineInstruction item) {
    uint8_t opcode;
    switch (item.opcode) {
    case X64_SETE:  opcode = 0x94; break;
    case X64_SETNE: opcode = 0x95; break;
    case X64_SETL:  opcode = 0x9c; break;
    case X64_SETLE: opcode = 0x9e; break;
    case X64_SETG:  opcode = 0x9f; break;
    case X64_SETGE: opcode = 0x9d; break;
    case X64_SETB:  opcode = 0x92; break;
    case X64_SETBE: opcode = 0x96; break;
    case X64_SETA:  opcode = 0x97; break;
    case X64_SETAE: opcode = 0x93; break;
    default: abort();
    }

    uint8_t dst = register_code(item.first.reg);
    return emit_byte(buffer, 0x0f)
        && emit_byte(buffer, opcode)
        && emit_byte(buffer, modrm(REGISTER_MODE, 0, dst));
}

static bool encode_shift(ByteBuffer *buffer, MachineInstruction item) {
    if (item.first.width == WIDTH_64 && !emit_byte(buffer, REX_W)) {
        return false;
    }

    uint8_t extension;
    switch (item.opcode) {
    case X64_SHL: extension = 4; break;
    case X64_SHR: extension = 5; break;
    case X64_SAR: extension = 7; break;
    default: abort();
    }

    uint8_t dst = register_code(item.first.reg);
    return emit_byte(buffer, 0xd3)
        && emit_byte(buffer, modrm(REGISTER_MODE, extension, dst));
}

static bool encode_division(ByteBuffer *buffer, MachineInstruction item) {
    if (item.first.width == WIDTH_64 && !emit_byte(buffer, REX_W)) {
        return false;
    }

    uint8_t extension = item.opcode == X64_IDIV ? 7 : 6;
    uint8_t divisor = register_code(item.first.reg);
    return emit_byte(buffer, 0xf7)
        && emit_byte(buffer, modrm(REGISTER_MODE, extension, divisor));
}

static bool has_code_target(MachineOpcode op) {
    return op == X64_CALL || op == X64_JMP || op == X64_JE
        || op == X64_JNE || op == X64_JAE;
}

static bool encode_transfer(ByteBuffer *buffer, MachineOpcode op) {
    if (op == X64_CALL || op == X64_JMP) {
        uint8_t opcode = op == X64_CALL ? 0xe8 : 0xe9;
        return emit_byte(buffer, opcode) && emit_u32_le(buffer, 0);
    }

    uint8_t opcode;
    switch (op) {
    case X64_JE:  opcode = 0x84; break;
    case X64_JNE: opcode = 0x85; break;
    case X64_JAE: opcode = 0x83; break;
    default: abort();
    }

    return emit_byte(buffer, 0x0f)
        && emit_byte(buffer, opcode)
        && emit_u32_le(buffer, 0);
}

static bool encode_instruction(ByteBuffer *buffer, MachineInstruction instruction) {
    MachineOperand first = instruction.first;
    MachineOperand second = instruction.second;

    if (has_code_target(instruction.opcode)) {
        return encode_transfer(buffer, instruction.opcode);
    }

    switch (instruction.opcode) {
    case MACHINE_LABEL:
        return true;
    case X64_CDQ:
        return emit_byte(buffer, 0x99);
    case X64_CQO:
        return emit_byte(buffer, REX_W) && emit_byte(buffer, 0x99);
    case X64_DIV:
    case X64_IDIV:
        return encode_division(buffer, instruction);
    case X64_CALL_INDIRECT: {
        // FF /2 with an rbp-relative memory operand. The slot holds 64 bits.
        int32_t displacement = -(int32_t)first.offset;
        uint8_t mode = fits_signed_8(displacement) ? 1 : 2;
        return emit_byte(buffer, 0xff)
            && emit_byte(buffer, modrm(mode, 2, register_code(X64_RBP)))
            && emit_displacement(buffer, displacement);
    }
    case X64_STACK_ADDRESS:
        return encode_memory(buffer, 0x8d, first.reg, second);
    case X64_GOT_LOAD:
    case X64_FUNCTION_ADDRESS:
    case X64_LEA: {
        // MOV reads the address in a GOT slot. LEA computes a local address.
        uint8_t opcode = instruction.opcode == X64_GOT_LOAD ? 0x8b : 0x8d;
        uint8_t dst = register_code(first.reg);
        const uint8_t rip_relative = 5;
        return emit_byte(buffer, REX_W)
            && emit_byte(buffer, opcode)
            && emit_byte(buffer, modrm(0, dst, rip_relative))
            && emit_u32_le(buffer, 0);
    }
    case X64_POPCNT:
        return encode_popcnt(buffer, instruction);
    case X64_MOVSX:
    case X64_MOVZX:
        return encode_extension(buffer, instruction);
    case X64_CMP:
        return encode_compare(buffer, instruction);
    case X64_SETE:
    case X64_SETNE:
    case X64_SETL:
    case X64_SETLE:
    case X64_SETG:
    case X64_SETGE:
    case X64_SETB:
    case X64_SETBE:
    case X64_SETA:
    case X64_SETAE:
        return encode_condition(buffer, instruction);
    case X64_SHL:
    case X64_SHR:
    case X64_SAR:
        return encode_shift(buffer, instruction);
    case X64_MOVSXD: {
        uint8_t dst = register_code(first.reg);
        uint8_t src = register_code(second.reg);
        return emit_byte(buffer, REX_W)
            && emit_byte(buffer, 0x63)
            && emit_byte(buffer, modrm(REGISTER_MODE, dst, src));
    }
    case X64_PUSH:
        return emit_byte(buffer, 0x50 + register_code(first.reg));
    case X64_POP:
        return emit_byte(buffer, 0x58 + register_code(first.reg));
    case X64_ADD:
    case X64_SUB:
    case X64_IMUL:
    case X64_NEG:
    case X64_NOT:
    case X64_AND:
    case X64_OR:
    case X64_XOR:
        return encode_arithmetic(buffer, instruction);
    case X64_MOV:
        if (second.kind == OPERAND_TRACE_LOAD) {
            // Both bases support a signed byte displacement without a SIB.
            if (first.width == WIDTH_64 && !emit_byte(buffer, REX_W)) return false;
            return emit_byte(buffer, 0x8b)
                && emit_byte(buffer, modrm(1, register_code(first.reg), register_code(second.reg)))
                && emit_byte(buffer, (uint8_t)second.offset);
        }
        if (valid_slot(first) || first.kind == OPERAND_INDIRECT) {
            return encode_memory(buffer, 0x89, second.reg, first);
        }
        if (valid_slot(second) || second.kind == OPERAND_INDIRECT) {
            return encode_memory(buffer, 0x8b, first.reg, second);
        }
        return encode_mov(buffer, first, second);
    case X64_RET:
        return emit_byte(buffer, 0xc3);
    case X64_SYSCALL:
        return emit_byte(buffer, 0x0f) && emit_byte(buffer, 0x05);
    default:
        break;
    }

    fputs("encoder: unsupported instruction form\n", stderr);
    return false;
}

static bool same_label(MachineOperand a, MachineOperand b) {
    if (a.kind != b.kind) return false;
    if (a.kind == OPERAND_LABEL) return string_equals(a.label, b.label);
    return a.function_index == b.function_index && a.id == b.id;
}

static bool find_label(const MachineProgram *program, const size_t *offsets,
                       MachineOperand label, size_t *target) {
    bool found = false;
    for (size_t i = 0; i < program->count; i++) {
        MachineInstruction item = program->instructions[i];
        if (item.opcode != MACHINE_LABEL || !same_label(item.first, label)) {
            continue;
        }
        if (found) {
            fputs("encoder: duplicate code label\n", stderr);
            return false;
        }
        *target = offsets[i];
        found = true;
    }
    if (!found) fputs("encoder: missing code label\n", stderr);
    return found;
}

enum { REL32_BYTES = 4 };

// The four-byte field ends at next. Compute distance in the appropriate
// direction so a backward jump cannot wrap an unsigned subtraction.
static bool patch_rel32(ByteBuffer *buffer, size_t next, size_t target) {
    bool forward = target >= next;
    size_t distance = forward ? target - next : next - target;
    size_t limit = forward ? INT32_MAX : (size_t)INT32_MAX + 1;
    if (distance > limit) {
        fputs("encoder: relative target out of range\n", stderr);
        return false;
    }

    int64_t delta = forward ? (int64_t)distance : -(int64_t)distance;
    uint32_t bits = (uint32_t)delta;
    size_t field = next - REL32_BYTES;
    for (size_t i = 0; i < REL32_BYTES; i++) {
        buffer->bytes[field + i] = (uint8_t)bits;
        bits >>= 8;
    }
    return true;
}

// The synthetic call to main has no IR function index.
static bool is_external_call(const MachineProgram *program, size_t i) {
    const MachineInstruction *item = &program->instructions[i];
    return i >= program->startup_end && item->opcode == X64_CALL &&
           program->functions[item->function_index].external;
}

// Both uses name an external function. Calling a saved value names no symbol.
static bool needs_external_symbol(const MachineProgram *program, size_t i) {
    return program->instructions[i].opcode == X64_GOT_LOAD || is_external_call(program, i);
}

// Record byte boundaries while encoding. In the second pass even a forward
// local label has a known offset. External references need the linker.
static bool encode_code(const MachineProgram *program, ByteBuffer *buffer,
                        size_t *offsets) {
    for (size_t i = 0; i < program->count; i++) {
        offsets[i] = buffer->count;
        if (!encode_instruction(buffer, program->instructions[i])) return false;
    }
    // The last instruction also needs an end offset.
    offsets[program->count] = buffer->count;

    for (size_t i = 0; i < program->count; i++) {
        MachineInstruction item = program->instructions[i];
        if (item.opcode == X64_FUNCTION_ADDRESS) {
            // Every entry has an offset now, including later definitions.
            size_t entry = program->functions[item.function_index].begin;
            if (!patch_rel32(buffer, offsets[i + 1], offsets[entry])) return false;
            continue;
        }
        if (item.opcode == X64_LEA && string_equals(item.second.label, code_base)) {
            if (!patch_rel32(buffer, offsets[i + 1], 0)) return false;
            continue;
        }
        if (!has_code_target(item.opcode)) continue;
        if (is_external_call(program, i)) continue;

        size_t target;
        if (!find_label(program, offsets, item.first, &target)) return false;
        if (!patch_rel32(buffer, offsets[i + 1], target)) return false;
    }
    return true;
}

// next is relative to the start of code. data_offset is relative to the
// start of the message bytes. Their final separation depends on layout.
typedef struct {
    size_t next;
    size_t data_offset;
    const Diagnostic *message;
} DataReference;

typedef struct {
    ByteBuffer code;
    ByteBuffer data;
    size_t *offsets;
    DataReference *references;
    size_t reference_count;
    size_t call_table_offset; // Relative to the start of data.
    size_t call_count;
} EncodedProgram;

static void free_encoded(EncodedProgram *result) {
    free(result->code.bytes);
    free(result->data.bytes);
    free(result->offsets);
    free(result->references);
}

static bool collect_messages(const MachineProgram *program, EncodedProgram *result) {
    size_t count = 0;
    for (size_t i = 0; i < program->count; i++) {
        if (program->instructions[i].opcode == X64_LEA) count++;
    }
    if (count == 0) return true;

    result->references = calloc(count, sizeof *result->references);
    if (!result->references) {
        perror("calloc");
        return false;
    }

    for (size_t i = 0; i < program->count; i++) {
        MachineInstruction item = program->instructions[i];
        if (item.opcode != X64_LEA || string_equals(item.second.label, code_base)) continue;
        // The walker follows all fault stubs, so every message is in place.
        if (string_equals(item.second.label, ".Ltable")) {
            result->references[result->reference_count++] = (DataReference){
                .next = result->offsets[i + 1], .data_offset = result->data.count
            };
            continue;
        }

        const Diagnostic *message = program->diagnostics;
        while (message && !string_equals(message->data, item.second.label)) {
            message = message->next;
        }
        if (!message) {
            fprintf(stderr, "encoder: missing message '%s'\n", item.second.label);
            return false;
        }

        DataReference ref = {
            .next = result->offsets[i + 1],
            .data_offset = result->data.count,
            .message = message
        };
        result->references[result->reference_count++] = ref;

        for (size_t j = 0; message->text[j] != '\0'; j++) {
            if (!emit_byte(&result->data, (uint8_t)message->text[j])) return false;
        }
    }
    return true;
}

static char *format_call_note(const MachineProgram *program, MachineInstruction call) {
    Token at = call.token;
    const char *path = program->sources->items[at.source_id].path;
    const char *format = "%s:%zu:%zu: note: indirect call here\n";
    Token name = {0};
    const char *spelling = "";
    if (call.opcode == X64_CALL) {
        name = program->functions[call.function_index].name;
        const Source *file = &program->sources->items[name.source_id];
        spelling = (const char *)file->bytes + name.start;
        if (name.length > INT_MAX) {
            fputs("encoder: function name too long\n", stderr);
            return NULL;
        }
        format = "%s:%zu:%zu: note: called '%.*s' here\n";
    }
    int n = snprintf(NULL, 0, format, path, at.line, at.column, (int)name.length, spelling);
    if (n < 0) {
        perror("snprintf");
        return NULL;
    }
    char *text = malloc((size_t)n + 1);
    if (!text) {
        perror("malloc");
        return NULL;
    }
    int written = snprintf(text, (size_t)n + 1, format, path, at.line, at.column,
                           (int)name.length, spelling);
    if (written != n) {
        free(text);
        return NULL;
    }
    return text;
}

static bool append_call_note(const MachineProgram *program,
                             MachineInstruction call, ByteBuffer *notes) {
    char *text = format_call_note(program, call);
    if (!text) return false;
    bool ok = true;
    for (size_t i = 0; ok && text[i]; i++) ok = emit_byte(notes, (uint8_t)text[i]);
    free(text);
    return ok;
}

// Keep the records contiguous so the runtime can step through them by size.
static bool collect_call_sites(const MachineProgram *program, EncodedProgram *result) {
    result->call_table_offset = result->data.count;
    result->call_count = program->trace_count;
    if (!result->call_count) return true;

    size_t table_size = result->call_count * CALL_RECORD_SIZE;
    ByteBuffer notes = {0};
    bool ok = true;
    for (size_t i = program->startup_end; ok && i < program->count; i++) {
        MachineInstruction call = program->instructions[i];
        if (!has_trace_site(program, i)) continue;

        size_t next = result->offsets[i + 1];
        if (next > UINT32_MAX || notes.count > INT32_MAX - table_size) {
            fputs("encoder: call site offset out of range\n", stderr);
            ok = false;
            break;
        }
        size_t start = notes.count;
        ok = append_call_note(program, call, &notes)
            && emit_u32_le(&result->data, (uint32_t)next)
            && emit_u32_le(&result->data, (uint32_t)(table_size + start))
            && emit_u32_le(&result->data, (uint32_t)(notes.count - start));
    }

    for (size_t i = 0; ok && i < notes.count; i++) {
        ok = emit_byte(&result->data, notes.bytes[i]);
    }
    free(notes.bytes);
    return ok;
}

static bool encode_program(const MachineProgram *program, EncodedProgram *result) {
    result->offsets = calloc(program->count + 1, sizeof *result->offsets);
    if (!result->offsets) {
        perror("calloc");
        return false;
    }

    return encode_code(program, &result->code, result->offsets)
        && collect_messages(program, result)
        && collect_call_sites(program, result);
}

static bool make_flat_image(const EncodedProgram *result, ByteBuffer *image) {
    for (size_t i = 0; i < result->code.count; i++) {
        if (!emit_byte(image, result->code.bytes[i])) return false;
    }
    size_t data_start = image->count;
    for (size_t i = 0; i < result->data.count; i++) {
        if (!emit_byte(image, result->data.bytes[i])) return false;
    }

    for (size_t i = 0; i < result->reference_count; i++) {
        DataReference ref = result->references[i];
        size_t target = data_start + ref.data_offset;
        if (!patch_rel32(image, ref.next, target)) return false;
    }
    return true;
}

// Machine listings ===========================================================
//
// Use the selected instructions for machine IR and assembly. The byte
// listing also needs the offsets recorded by the encoder.

typedef enum {
    MACHINE_IR,
    MACHINE_ASSEMBLY
} MachineView;

static void print_operand(MachineOperand operand) {
    switch (operand.kind) {
    case OPERAND_REGISTER:
        fputs(register_name(operand), stdout);
        break;
    case OPERAND_IMMEDIATE:
        printf("%" PRIu64, operand.immediate);
        break;
    case OPERAND_LABEL:
        fputs(operand.label, stdout);
        break;
    case OPERAND_BLOCK_LABEL:
        printf(".Lfn%zu_block%zu", operand.function_index, operand.id);
        break;
    case OPERAND_DIVISION_LABEL:
        printf(".Lfn%zu_divide%zu", operand.function_index, operand.id);
        break;
    case OPERAND_TRACE_LOAD:
        printf("%s PTR [%s + %zu]", operand.width == WIDTH_64 ? "QWORD" : "DWORD",
               operand.reg == X64_RBP ? "rbp" : "rdx", operand.offset);
        break;
    case OPERAND_INDIRECT: {
        const char *base = register_name(reg(operand.reg, WIDTH_64));
        if (operand.offset == 0) printf("QWORD PTR [%s]", base);
        else printf("QWORD PTR [%s - %zu]", base, operand.offset);
        break;
    }
    case OPERAND_STACK:
        printf("QWORD PTR [rbp - %zu]", operand.offset);
        break;
    case OPERAND_INCOMING:
        printf("QWORD PTR [rbp + %zu]", operand.offset);
        break;
    case OPERAND_OUTGOING:
        if (operand.offset == 0) fputs("QWORD PTR [rsp]", stdout);
        else printf("QWORD PTR [rsp + %zu]", operand.offset);
        break;
    case OPERAND_NONE:
        break;
    }
}

static const char *machine_name(MachineOpcode opcode) {
    switch (opcode) {
    case X64_SETE: return "sete";
    case X64_SETNE: return "setne";
    case X64_SETL: return "setl";
    case X64_SETLE: return "setle";
    case X64_SETG: return "setg";
    case X64_SETGE: return "setge";
    case X64_SETB: return "setb";
    case X64_SETBE: return "setbe";
    case X64_SETA: return "seta";
    case X64_SETAE: return "setae";
    case X64_NEG: return "neg";
    case X64_NOT: return "not";
    case X64_POPCNT: return "popcnt";
    case X64_AND: return "and";
    case X64_OR: return "or";
    case X64_XOR: return "xor";
    case X64_SHL: return "shl";
    case X64_SHR: return "shr";
    case X64_SAR: return "sar";
    case X64_CMP: return "cmp";
    case X64_JAE: return "jae";
    case X64_JE: return "je";
    case X64_JNE: return "jne";
    case X64_JMP: return "jmp";
    case X64_STACK_ADDRESS:
    case X64_FUNCTION_ADDRESS:
    case X64_LEA: return "lea";
    case X64_CDQ: return "cdq";
    case X64_CQO: return "cqo";
    case X64_DIV: return "div";
    case X64_IDIV: return "idiv";
    case X64_PUSH: return "push";
    case X64_POP: return "pop";
    case X64_GOT_LOAD:
    case X64_MOV: return "mov";
    case X64_MOVSX: return "movsx";
    case X64_MOVZX: return "movzx";
    case X64_MOVSXD: return "movsxd";
    case X64_ADD: return "add";
    case X64_SUB: return "sub";
    case X64_IMUL: return "imul";
    case X64_CALL_INDIRECT:
    case X64_CALL: return "call";
    case X64_RET: return "ret";
    case X64_SYSCALL: return "syscall";
    case MACHINE_LABEL: break;
    }
    abort();
}

static void print_quoted_bytes(const char *text) {
    putchar('"');
    for (size_t i = 0; text[i] != '\0'; i++) {
        unsigned char byte = text[i];
        if (byte == '\n') {
            fputs("\\n", stdout);
        } else if (byte == '"' || byte == '\\') {
            putchar('\\');
            putchar(byte);
        } else if (byte >= 32 && byte <= 126) {
            putchar(byte);
        } else {
            printf("\\%03o", (unsigned)byte);
        }
    }
    putchar('"');
}

static void print_instruction(MachineInstruction instruction, MachineView view) {
    MachineOpcode opcode = instruction.opcode;
    const char *name = machine_name(opcode);
    bool two_operands = instruction.second.kind != OPERAND_NONE;
    fputs("    ", stdout);
    if (opcode == X64_GOT_LOAD) {
        if (view == MACHINE_ASSEMBLY) {
            printf("mov %s, QWORD PTR [rip + %s@GOTPCREL]",
                   register_name(instruction.first), instruction.second.label);
        } else {
            printf("%s = load GOT[%s]", register_name(instruction.first), instruction.second.label);
        }
    } else if (opcode == X64_STACK_ADDRESS) {
        const char *dst = register_name(instruction.first);
        if (view == MACHINE_ASSEMBLY)
            printf("lea %s, [rbp - %zu]", dst, instruction.second.offset);
        else
            printf("%s = address [rbp - %zu]", dst, instruction.second.offset);
    } else if (opcode == X64_LEA || opcode == X64_FUNCTION_ADDRESS) {
        if (view == MACHINE_ASSEMBLY) {
            printf("lea %s, [rip + %s]", register_name(instruction.first), instruction.second.label);
        } else {
            printf("%s = address %s", register_name(instruction.first), instruction.second.label);
        }
    } else if (view == MACHINE_IR && (opcode == X64_NEG || opcode == X64_NOT)) {
        print_operand(instruction.first);
        printf(" = %s ", name);
        print_operand(instruction.first);
    } else if (view == MACHINE_IR && two_operands && opcode != X64_CMP) {
        print_operand(instruction.first);
        fputs(" = ", stdout);
        if (opcode != X64_MOV) {
            printf("%s ", name);
            if (opcode != X64_MOVSX && opcode != X64_MOVZX &&
                opcode != X64_MOVSXD && opcode != X64_POPCNT) {
                print_operand(instruction.first);
                fputs(", ", stdout);
            }
        }
        print_operand(instruction.second);
    } else {
        fputs(name, stdout);
        if (instruction.first.kind != OPERAND_NONE) {
            putchar(' ');
            print_operand(instruction.first);
        }
        if (two_operands) {
            fputs(", ", stdout);
            print_operand(instruction.second);
        }
    }
    putchar('\n');
}

// Let the assembler compute offsets using its own instruction lengths.
static bool print_trace_table(const MachineProgram *program) {
    if (!program->trace_count) return true;
    puts(".Ltable:");
    for (size_t i = program->startup_end; i < program->count; i++) {
        if (!has_trace_site(program, i)) continue;
        printf("    .long .Lresume%zu - %s, .Lnote%zu - .Ltable, .Lend%zu - .Lnote%zu\n",
               i, code_base, i, i, i);
    }
    for (size_t i = program->startup_end; i < program->count; i++) {
        MachineInstruction item = program->instructions[i];
        if (!has_trace_site(program, i)) continue;
        char *text = format_call_note(program, item);
        if (!text) return false;
        printf(".Lnote%zu:\n    .ascii ", i);
        print_quoted_bytes(text);
        printf("\n.Lend%zu:\n", i);
        free(text);
    }
    return true;
}

// Public labels share the local entry. A body ends at the next entry,
// the first fault handler, or the end of the instruction list.
static void print_export_label(const MachineFunction *fn, const char *name, size_t index) {
    if (fn->begin == index)
        printf(".global %s\n.type %s, @function\n%s:\n", name, name, name);
    if (fn->end == index)
        printf(".size %s, .-%s\n", name, name);
}

static void print_ava_labels(const MachineProgram *program, size_t index) {
    const Module *root = program->root;
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *entry = &root->names[i];
        if (entry->export_symbol)
            print_export_label(&program->functions[entry->target], entry->export_symbol, index);
    }
    for (size_t i = 0; i < program->function_count; i++) {
        const char *name = program->declarations->functions[i].member_symbol;
        if (name) print_export_label(&program->functions[i], name, index);
    }
}

static bool print_machine(const MachineProgram *program, MachineView view) {
    if (view == MACHINE_ASSEMBLY) {
        puts(".intel_syntax noprefix");
        puts(".text");
        if (program->startup_end) puts(".global _start");
        for (size_t i = 0; i < program->function_count; i++) {
            const MachineFunction *fn = &program->functions[i];
            if (fn->is_c_export) printf(".global %s\n", fn->symbol);
        }
    }
    printf("%s:\n", code_base);

    for (size_t i = 0; i < program->count; i++) {
        MachineInstruction instruction = program->instructions[i];
        MachineOpcode opcode = instruction.opcode;
        if (opcode == MACHINE_LABEL) {
            if (i != 0) putchar('\n');
            if (view == MACHINE_ASSEMBLY) print_ava_labels(program, i);
            print_operand(instruction.first);
            puts(":");
            if (view == MACHINE_ASSEMBLY && instruction.first.kind == OPERAND_LABEL) {
                for (size_t j = 0; j < program->function_count; j++) {
                    const MachineFunction *fn = &program->functions[j];
                    if (fn->is_c_export && fn->begin == i) printf(".Lbody%zu:\n", j);
                }
            }
            continue;
        }

        // In Intel syntax "call rax" would call a register, not the symbol rax.
        if (view == MACHINE_ASSEMBLY && is_external_call(program, i)) {
            printf("    call %s@PLT\n", instruction.first.label);
        } else if (view == MACHINE_ASSEMBLY && opcode == X64_FUNCTION_ADDRESS &&
                   program->functions[instruction.function_index].is_c_export) {
            printf("    lea rax, [rip + .Lbody%zu]\n", instruction.function_index);
        } else if (view == MACHINE_ASSEMBLY && opcode == X64_CALL &&
                   i >= program->startup_end && program->functions[instruction.function_index].is_c_export) {
            printf("    call .Lbody%zu\n", instruction.function_index);
        } else {
            print_instruction(instruction, view);
        }
        if (program->trace_count && has_trace_site(program, i))
            printf(".Lresume%zu:\n", i);
    }
    if (view == MACHINE_ASSEMBLY) print_ava_labels(program, program->count);
    if (program->diagnostics) {
        puts(view == MACHINE_ASSEMBLY ? "\n.section .rodata" : "\ndata");
        for (const Diagnostic *m = program->diagnostics; m; m = m->next) {
            printf("%s:\n    .ascii ", m->data);
            print_quoted_bytes(m->text);
            putchar('\n');
        }
    }
    if (!print_trace_table(program)) return false;
    // Match the ELF writer. Our generated code never needs an executable stack.
    if (view == MACHINE_ASSEMBLY) puts(".section .note.GNU-stack,\"\",@progbits");
    return true;
}

static uint32_t read_u32_le(const unsigned char *p);

static void print_listing(const MachineProgram *program,
                          const EncodedProgram *result,
                          const ByteBuffer *image) {
    enum { BYTE_COLUMNS = 10 };
    printf("code (%zu bytes)\n%s:\n", result->code.count, code_base);

    for (size_t i = 0; i < program->count; i++) {
        MachineInstruction item = program->instructions[i];
        size_t start = result->offsets[i];
        size_t end = result->offsets[i + 1];

        if (item.opcode == MACHINE_LABEL) {
            print_operand(item.first);
            puts(":");
            continue;
        }

        printf("%04zx  ", start);
        for (size_t j = start; j < end; j++) {
            printf("%02x ", (unsigned)image->bytes[j]);
        }
        for (size_t j = end - start; j < BYTE_COLUMNS; j++) {
            fputs("   ", stdout);
        }
        if (is_external_call(program, i)) {
            printf("    call %s@PLT  # unresolved, rel32 at 0x%zx\n",
                   item.first.label, end - REL32_BYTES);
        } else if (item.opcode == X64_GOT_LOAD) {
            printf("    mov rax, QWORD PTR [rip + %s@GOTPCREL]  # unresolved, rel32 at 0x%zx\n",
                   item.second.label, end - REL32_BYTES);
        } else {
            print_instruction(item, MACHINE_ASSEMBLY);
        }
    }

    if (result->data.count == 0) return;
    printf("\ndata (%zu bytes)\n", result->data.count);
    for (size_t i = 0; i < result->reference_count; i++) {
        DataReference ref = result->references[i];
        if (!ref.message) continue; // The call table has its own listing.
        size_t start = result->code.count + ref.data_offset;
        printf("%04zx  %s: ", start, ref.message->data);
        print_quoted_bytes(ref.message->text);
        putchar('\n');
    }

    if (result->call_count == 0) return;
    const uint8_t *table = result->data.bytes + result->call_table_offset;
    printf("call sites (%zu) at data+0x%zx\n", result->call_count, result->call_table_offset);
    for (size_t i = 0; i < result->call_count; i++) {
        const uint8_t *record = table + i * CALL_RECORD_SIZE;
        uint32_t next = read_u32_le(record);
        uint32_t offset = read_u32_le(record + 4);
        uint32_t length = read_u32_le(record + 8);
        printf("  return=text+0x%" PRIx32 "  note=table+%" PRIu32 "  length=%" PRIu32 "  ",
               next, offset, length);
        fwrite(table + offset, 1, length, stdout);
    }
}

// ELF object writer ==========================================================
//
// Build the tables first, then lay out the sections and install the header.
// The linker reuses the record writers for the final executable.

enum {
    ELF_IDENT_SIZE = 16,
    ELF_HEADER_SIZE = 64,
    ELF_SECTION_HEADER_SIZE = 64,
    ELF_SYMBOL_SIZE = 24,
    ELF_RELA_SIZE = 24
};

typedef struct {
    uint8_t ident[ELF_IDENT_SIZE];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint64_t entry;
    uint64_t program_offset;
    uint64_t section_offset;
    uint32_t flags;
    uint16_t header_size;
    uint16_t program_entry_size;
    uint16_t program_count;
    uint16_t section_entry_size;
    uint16_t section_count;
    uint16_t section_names;
} ElfHeader;

static bool write_elf_header(ByteBuffer *out, const ElfHeader *header) {
    for (size_t i = 0; i < ELF_IDENT_SIZE; i++) {
        if (!emit_byte(out, header->ident[i])) return false;
    }

    return emit_u16_le(out, header->type)
        && emit_u16_le(out, header->machine)
        && emit_u32_le(out, header->version)
        && emit_u64_le(out, header->entry)
        && emit_u64_le(out, header->program_offset)
        && emit_u64_le(out, header->section_offset)
        && emit_u32_le(out, header->flags)
        && emit_u16_le(out, header->header_size)
        && emit_u16_le(out, header->program_entry_size)
        && emit_u16_le(out, header->program_count)
        && emit_u16_le(out, header->section_entry_size)
        && emit_u16_le(out, header->section_count)
        && emit_u16_le(out, header->section_names);
}

typedef struct {
    uint32_t name;
    uint32_t type;
    uint64_t flags;
    uint64_t address;
    uint64_t offset;
    uint64_t size;
    uint32_t link;
    uint32_t info;
    uint64_t alignment;
    uint64_t entry_size;
} ElfSectionHeader;

static bool write_section_header(ByteBuffer *out, const ElfSectionHeader *section) {
    return emit_u32_le(out, section->name)
        && emit_u32_le(out, section->type)
        && emit_u64_le(out, section->flags)
        && emit_u64_le(out, section->address)
        && emit_u64_le(out, section->offset)
        && emit_u64_le(out, section->size)
        && emit_u32_le(out, section->link)
        && emit_u32_le(out, section->info)
        && emit_u64_le(out, section->alignment)
        && emit_u64_le(out, section->entry_size);
}

typedef struct {
    uint32_t name;
    uint8_t info;
    uint8_t other;
    uint16_t section;
    uint64_t value;
    uint64_t size;
} ElfSymbol;

static bool write_symbol(ByteBuffer *out, const ElfSymbol *symbol) {
    return emit_u32_le(out, symbol->name)
        && emit_byte(out, symbol->info)
        && emit_byte(out, symbol->other)
        && emit_u16_le(out, symbol->section)
        && emit_u64_le(out, symbol->value)
        && emit_u64_le(out, symbol->size);
}

typedef struct {
    uint64_t offset;
    uint64_t info;
    int64_t addend;
} ElfRela;

static bool write_relocation(ByteBuffer *out, const ElfRela *relocation) {
    return emit_u64_le(out, relocation->offset)
        && emit_u64_le(out, relocation->info)
        && emit_u64_le(out, (uint64_t)relocation->addend);
}

typedef enum {
    SECTION_NULL,
    SECTION_TEXT,
    SECTION_RODATA,
    SECTION_RELA_TEXT,
    SECTION_SYMTAB,
    SECTION_STRTAB,
    SECTION_SHSTRTAB,
    SECTION_GNU_STACK,
    SECTION_COUNT
} ElfSectionIndex;

typedef struct {
    ElfSectionHeader sections[SECTION_COUNT];
    ByteBuffer section_names;
    ByteBuffer symbol_names;
    ByteBuffer symbols;
    ByteBuffer relocations;
    uint32_t rodata_symbol;
    uint32_t *function_symbols; // External function to ELF index. Zero means unassigned.
} ElfTables;

static void free_elf_tables(ElfTables *tables) {
    free(tables->section_names.bytes);
    free(tables->symbol_names.bytes);
    free(tables->symbols.bytes);
    free(tables->relocations.bytes);
    free(tables->function_symbols);
}

static bool append_name(ByteBuffer *strings, const char *name, uint32_t *offset) {
    *offset = (uint32_t)strings->count;
    for (size_t i = 0; name[i] != '\0'; i++) {
        if (!emit_byte(strings, name[i])) return false;
    }
    return emit_byte(strings, 0);
}

static bool build_section_names(ElfTables *tables) {
    const char *names[SECTION_COUNT] = {
        [SECTION_NULL] = "",
        [SECTION_TEXT] = ".text",
        [SECTION_RODATA] = ".rodata",
        [SECTION_RELA_TEXT] = ".rela.text",
        [SECTION_SYMTAB] = ".symtab",
        [SECTION_STRTAB] = ".strtab",
        [SECTION_SHSTRTAB] = ".shstrtab",
        [SECTION_GNU_STACK] = ".note.GNU-stack",
    };

    for (size_t i = 0; i < SECTION_COUNT; i++) {
        ElfSectionHeader *section = &tables->sections[i];
        if (!append_name(&tables->section_names, names[i], &section->name)) {
            return false;
        }
    }
    return true;
}

enum {
    SHN_UNDEF = 0,
    SHN_LORESERVE = 0xff00,
    SHN_ABS = 0xfff1,
    SHN_COMMON = 0xfff2,
    STB_LOCAL = 0,
    STB_GLOBAL = 1,
    STB_WEAK = 2,
    STT_NOTYPE = 0,
    STT_OBJECT = 1,
    STT_FUNC = 2,
    STT_SECTION = 3,
    STT_FILE = 4,
    STT_COMMON = 5,
    STT_TLS = 6
};

static uint8_t symbol_info(uint8_t binding, uint8_t type) {
    return (binding << 4) | type;
}

static uint32_t symbol_count(const ElfTables *tables) {
    return (uint32_t)(tables->symbols.count / ELF_SYMBOL_SIZE);
}

// Search all globals already written, including every alias of a definition.
static uint32_t global_symbol_index(const ElfTables *tables, const char *name) {
    uint32_t first = tables->sections[SECTION_SYMTAB].info;
    for (uint32_t i = first; i < symbol_count(tables); i++) {
        // The first field of Elf64_Sym is st_name, an offset into .strtab.
        const uint8_t *record = tables->symbols.bytes + (size_t)i * ELF_SYMBOL_SIZE;
        uint32_t offset = read_u32_le(record);
        const char *other = (const char *)tables->symbol_names.bytes + offset;
        if (string_equals(name, other)) return i;
    }
    return 0;
}

// Assign one symbol per external link name, in order of first emitted use.
static bool build_external_symbols(const MachineProgram *program, ElfTables *tables) {
    uint32_t *indices = tables->function_symbols;
    for (size_t i = program->startup_end; i < program->count; i++) {
        if (!needs_external_symbol(program, i)) continue;
        size_t id = program->instructions[i].function_index;
        if (indices[id]) continue;

        const char *name = program->functions[id].symbol;
        indices[id] = global_symbol_index(tables, name);
        if (indices[id]) continue;

        ElfSymbol symbol = {
            .info = symbol_info(STB_GLOBAL, STT_FUNC),
            .section = SHN_UNDEF,
        };
        uint32_t index = symbol_count(tables);
        if (!append_name(&tables->symbol_names, name, &symbol.name)) return false;
        if (!write_symbol(&tables->symbols, &symbol)) return false;
        indices[id] = index;
    }
    return true;
}

static bool write_function_symbol(ElfTables *tables, const EncodedProgram *encoded,
                                  const MachineFunction *function, const char *name,
                                  uint8_t binding) {
    size_t begin = encoded->offsets[function->begin];
    size_t end = encoded->offsets[function->end];
    ElfSymbol symbol = {
        .info = symbol_info(binding, STT_FUNC),
        .section = SECTION_TEXT,
        .value = begin,
        .size = end - begin,
    };
    return append_name(&tables->symbol_names, name, &symbol.name) &&
           write_symbol(&tables->symbols, &symbol);
}

static bool write_functions(const MachineProgram *program, const EncodedProgram *encoded,
                            ElfTables *tables, bool exports) {
    for (size_t i = 0; i < program->function_count; i++) {
        const MachineFunction *fn = &program->functions[i];
        if (!fn->symbol || fn->external || fn->is_c_export != exports) continue;
        uint8_t binding = exports ? STB_GLOBAL : STB_LOCAL;
        if (!write_function_symbol(tables, encoded, fn, fn->symbol, binding)) return false;
    }
    return true;
}

// Two public bindings can share the same instruction range.
static bool write_ava_exports(const MachineProgram *program, const EncodedProgram *encoded,
                              ElfTables *tables) {
    const Module *root = program->root;
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *entry = &root->names[i];
        if (!entry->export_symbol) continue;
        const MachineFunction *fn = &program->functions[entry->target];
        if (!write_function_symbol(tables, encoded, fn, entry->export_symbol,
                                   STB_GLOBAL)) return false;
    }
    for (size_t i = 0; i < program->function_count; i++) {
        const char *name = program->declarations->functions[i].member_symbol;
        if (name && !write_function_symbol(tables, encoded, &program->functions[i],
                                           name, STB_GLOBAL)) return false;
    }
    return true;
}

// Write local symbols before globals. Assign indices before building relocations.
static bool build_symbols(const MachineProgram *program,
                          const EncodedProgram *encoded,
                          ElfTables *tables) {
    tables->function_symbols = calloc(program->function_count, sizeof *tables->function_symbols);
    if (!tables->function_symbols) {
        perror("calloc");
        return false;
    }

    ByteBuffer *names = &tables->symbol_names;
    ByteBuffer *symbols = &tables->symbols;
    ElfSymbol empty = {0};
    // Reserve string offset zero for the empty name and symbol index zero for the null entry.
    if (!emit_byte(names, 0) || !write_symbol(symbols, &empty)) return false;

    if (encoded->reference_count > 0) {
        tables->rodata_symbol = symbol_count(tables);
        ElfSymbol data = {
            .info = symbol_info(STB_LOCAL, STT_SECTION),
            .section = SECTION_RODATA,
        };
        if (!write_symbol(symbols, &data)) return false;
    }

    if (!write_functions(program, encoded, tables, false)) return false;

    // The symbol table's sh_info is the index of the first non-local symbol.
    tables->sections[SECTION_SYMTAB].info = symbol_count(tables);

    if (program->startup_end) {
        ElfSymbol start_symbol = {
            .info = symbol_info(STB_GLOBAL, STT_FUNC),
            .section = SECTION_TEXT,
            .value = 0,
            .size = encoded->offsets[program->startup_end],
        };
        if (!append_name(names, "_start", &start_symbol.name)) return false;
        if (!write_symbol(symbols, &start_symbol)) return false;
    }
    if (!write_functions(program, encoded, tables, true)) return false;
    if (!write_ava_exports(program, encoded, tables)) return false;
    return build_external_symbols(program, tables);
}

enum {
    R_X86_64_NONE = 0,
    R_X86_64_64 = 1,
    R_X86_64_PC32 = 2,
    R_X86_64_PLT32 = 4,
    R_X86_64_GOTPCREL = 9,
    R_X86_64_32 = 10,
    R_X86_64_32S = 11,
    R_X86_64_GOTPCRELX = 41,
    R_X86_64_REX_GOTPCRELX = 42
};

static uint64_t relocation_info(uint32_t symbol_index, uint32_t type) {
    return ((uint64_t)symbol_index << 32) | type;
}

static bool build_relocations(const MachineProgram *program,
                              const EncodedProgram *encoded,
                              ElfTables *tables) {
    uint64_t info = relocation_info(tables->rodata_symbol, R_X86_64_PC32);

    for (size_t i = 0; i < encoded->reference_count; i++) {
        DataReference ref = encoded->references[i];
        // ELF measures from the field, x86 from the following instruction.
        // Subtract the field width from the addend to account for that difference.
        size_t field_offset = ref.next - REL32_BYTES;
        int64_t addend = (int64_t)ref.data_offset - REL32_BYTES;

        ElfRela relocation = {
            .offset = field_offset,
            .info = info,
            .addend = addend,
        };
        if (!write_relocation(&tables->relocations, &relocation)) return false;
    }

    // Calls and address loads share symbols. Each displacement has its own relocation.
    for (size_t i = program->startup_end; i < program->count; i++) {
        if (!needs_external_symbol(program, i)) continue;

        size_t id = program->instructions[i].function_index;
        uint32_t index = tables->function_symbols[id];
        if (index == 0) {
            fputs("ELF: missing external function symbol\n", stderr);
            return false;
        }

        uint32_t type = program->instructions[i].opcode == X64_GOT_LOAD
                      ? R_X86_64_GOTPCREL : R_X86_64_PLT32;
        ElfRela relocation = {
            .offset = encoded->offsets[i + 1] - REL32_BYTES,
            .info = relocation_info(index, type),
            .addend = -REL32_BYTES,
        };
        if (!write_relocation(&tables->relocations, &relocation)) return false;
    }
    return true;
}

enum {
    ELFCLASS64 = 2,
    ELFDATA2LSB = 1,
    EV_CURRENT = 1,
    ET_REL = 1,
    EM_X86_64 = 62,

    SHT_PROGBITS = 1,
    SHT_SYMTAB = 2,
    SHT_STRTAB = 3,
    SHT_RELA = 4,
    SHT_NOBITS = 8,
    SHT_REL = 9,
    SHT_X86_64_UNWIND = 0x70000001,

    SHF_WRITE = 0x1,
    SHF_ALLOC = 0x2,
    SHF_MERGE = 0x10,
    SHF_EXECINSTR = 0x4,
    SHF_INFO_LINK = 0x40,

    CODE_ALIGNMENT = 16,
    ELF_TABLE_ALIGNMENT = 8
};

static void describe_sections(ElfTables *tables) {
    ElfSectionHeader *text = &tables->sections[SECTION_TEXT];
    text->type = SHT_PROGBITS;
    text->flags = SHF_ALLOC | SHF_EXECINSTR;
    text->alignment = CODE_ALIGNMENT;

    ElfSectionHeader *data = &tables->sections[SECTION_RODATA];
    data->type = SHT_PROGBITS;
    data->flags = SHF_ALLOC;
    data->alignment = 1;

    ElfSectionHeader *rel = &tables->sections[SECTION_RELA_TEXT];
    rel->type = SHT_RELA;
    rel->flags = SHF_INFO_LINK;
    rel->link = SECTION_SYMTAB;
    rel->info = SECTION_TEXT;
    rel->alignment = ELF_TABLE_ALIGNMENT;
    rel->entry_size = ELF_RELA_SIZE;

    ElfSectionHeader *symbols = &tables->sections[SECTION_SYMTAB];
    symbols->type = SHT_SYMTAB;
    symbols->link = SECTION_STRTAB;
    symbols->alignment = ELF_TABLE_ALIGNMENT;
    symbols->entry_size = ELF_SYMBOL_SIZE;

    ElfSectionHeader *names = &tables->sections[SECTION_STRTAB];
    names->type = SHT_STRTAB;
    names->alignment = 1;

    ElfSectionHeader *section_names = &tables->sections[SECTION_SHSTRTAB];
    section_names->type = SHT_STRTAB;
    section_names->alignment = 1;

    ElfSectionHeader *stack = &tables->sections[SECTION_GNU_STACK];
    stack->type = SHT_PROGBITS;
    stack->alignment = 1;
}

static bool align_buffer(ByteBuffer *out, size_t alignment) {
    while (out->count % alignment != 0) {
        if (!emit_byte(out, 0)) return false;
    }
    return true;
}

static bool append_section(ByteBuffer *out, ElfSectionHeader *section,
                           const ByteBuffer *contents) {
    if (!align_buffer(out, section->alignment)) return false;

    // Padding precedes the section and contributes nothing to its size.
    section->offset = out->count;
    section->size = contents->count;
    for (size_t i = 0; i < contents->count; i++) {
        if (!emit_byte(out, contents->bytes[i])) return false;
    }
    return true;
}

static bool install_elf_header(ByteBuffer *out, const ElfHeader *header) {
    ByteBuffer bytes = {0};
    bool ok = write_elf_header(&bytes, header);
    if (ok && bytes.count == ELF_HEADER_SIZE) {
        memcpy(out->bytes, bytes.bytes, ELF_HEADER_SIZE);
    } else {
        ok = false;
    }
    free(bytes.bytes);
    return ok;
}

static bool finish_elf_header(ByteBuffer *out, size_t section_offset) {
    ElfHeader header = {
        .ident = {0x7f, 'E', 'L', 'F', ELFCLASS64, ELFDATA2LSB, EV_CURRENT},
        .type = ET_REL,
        .machine = EM_X86_64,
        .version = EV_CURRENT,
        .section_offset = section_offset,
        .header_size = ELF_HEADER_SIZE,
        .section_entry_size = ELF_SECTION_HEADER_SIZE,
        .section_count = SECTION_COUNT,
        .section_names = SECTION_SHSTRTAB,
    };

    return install_elf_header(out, &header);
}

static bool layout_object(const EncodedProgram *encoded, ElfTables *tables,
                          ByteBuffer *out) {
    for (size_t i = 0; i < ELF_HEADER_SIZE; i++) {
        if (!emit_byte(out, 0)) return false;
    }

    ByteBuffer empty = {0};
    const ByteBuffer *contents[SECTION_COUNT] = {
        [SECTION_TEXT] = &encoded->code,
        [SECTION_RODATA] = &encoded->data,
        [SECTION_RELA_TEXT] = &tables->relocations,
        [SECTION_SYMTAB] = &tables->symbols,
        [SECTION_STRTAB] = &tables->symbol_names,
        [SECTION_SHSTRTAB] = &tables->section_names,
        [SECTION_GNU_STACK] = &empty,
    };

    for (size_t i = 1; i < SECTION_COUNT; i++) {
        if (!append_section(out, &tables->sections[i], contents[i])) return false;
    }

    if (!align_buffer(out, ELF_TABLE_ALIGNMENT)) return false;
    size_t section_offset = out->count;
    for (size_t i = 0; i < SECTION_COUNT; i++) {
        if (!write_section_header(out, &tables->sections[i])) return false;
    }

    return finish_elf_header(out, section_offset);
}

static bool make_elf_object(const MachineProgram *program,
                            const EncodedProgram *encoded, ByteBuffer *out) {
    ElfTables tables = {0};
    describe_sections(&tables);

    bool ok = build_section_names(&tables)
           && build_symbols(program, encoded, &tables)
           && build_relocations(program, encoded, &tables)
           && layout_object(encoded, &tables, out);

    free_elf_tables(&tables);
    return ok;
}

// ELF object reader ==========================================================
//
// Accept the subset our linker understands. Check ranges before using file
// offsets to read section names, symbols and relocations.

static uint16_t read_u16_le(const unsigned char *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const unsigned char *p) {
    uint32_t low = read_u16_le(p);
    uint32_t high = read_u16_le(p + 2);
    return low | (high << 16);
}

static uint64_t read_u64_le(const unsigned char *p) {
    uint64_t low = read_u32_le(p);
    uint64_t high = read_u32_le(p + 4);
    return low | (high << 32);
}

// Test the start before subtracting so an invalid offset cannot wrap the bound.
static bool file_contains(const Source *file, uint64_t offset, uint64_t size) {
    if (offset > file->length) return false;
    return size <= file->length - offset;
}

static bool object_error(const Source *file, const char *message) {
    fprintf(stderr, "%s: %s\n", file->path, message);
    return false;
}

static bool read_object_header(const Source *file, ElfHeader *header) {
    const unsigned char magic[] = {0x7f, 'E', 'L', 'F'};
    const unsigned char *p = file->bytes;

    if (file->length < sizeof magic || memcmp(p, magic, sizeof magic) != 0) {
        return object_error(file, "expected an ELF file");
    }
    if (file->length < ELF_HEADER_SIZE) {
        return object_error(file, "truncated ELF header");
    }

    memcpy(header->ident, p, ELF_IDENT_SIZE);
    if (p[4] != ELFCLASS64 || p[5] != ELFDATA2LSB || p[6] != EV_CURRENT) {
        return object_error(file, "expected a little-endian ELF64 file of version 1");
    }

    header->type               = read_u16_le(p + 16);
    header->machine            = read_u16_le(p + 18);
    header->version            = read_u32_le(p + 20);
    header->entry              = read_u64_le(p + 24);
    header->program_offset     = read_u64_le(p + 32);
    header->section_offset     = read_u64_le(p + 40);
    header->flags              = read_u32_le(p + 48);
    header->header_size        = read_u16_le(p + 52);
    header->program_entry_size = read_u16_le(p + 54);
    header->program_count      = read_u16_le(p + 56);
    header->section_entry_size = read_u16_le(p + 58);
    header->section_count      = read_u16_le(p + 60);
    header->section_names      = read_u16_le(p + 62);

    if (header->type != ET_REL || header->machine != EM_X86_64) {
        return object_error(file, "expected a relocatable x86-64 object");
    }
    if (header->version != EV_CURRENT || header->header_size != ELF_HEADER_SIZE) {
        return object_error(file, "unsupported ELF header");
    }
    if (header->section_entry_size != ELF_SECTION_HEADER_SIZE ||
        header->section_count == 0 || header->section_offset < ELF_HEADER_SIZE) {
        return object_error(file, "missing or unsupported section table");
    }
    if (header->section_names == 0 || header->section_names >= header->section_count) {
        return object_error(file, "invalid or unsupported section name table index");
    }

    uint64_t table_size = (uint64_t)header->section_count * ELF_SECTION_HEADER_SIZE;
    if (!file_contains(file, header->section_offset, table_size)) {
        return object_error(file, "section table extends beyond the file");
    }
    return true;
}

static bool read_section(const Source *file, const ElfHeader *header,
                         uint32_t index, ElfSectionHeader *section) {
    if (index == 0 || index >= header->section_count) {
        return object_error(file, "invalid section index");
    }

    uint64_t offset = header->section_offset + index * ELF_SECTION_HEADER_SIZE;
    const unsigned char *p = file->bytes + offset;

    section->name       = read_u32_le(p);
    section->type       = read_u32_le(p + 4);
    section->flags      = read_u64_le(p + 8);
    section->address    = read_u64_le(p + 16);
    section->offset     = read_u64_le(p + 24);
    section->size       = read_u64_le(p + 32);
    section->link       = read_u32_le(p + 40);
    section->info       = read_u32_le(p + 44);
    section->alignment  = read_u64_le(p + 48);
    section->entry_size = read_u64_le(p + 56);

    if (section->type != SHT_NOBITS &&
        !file_contains(file, section->offset, section->size)) {
        return object_error(file, "section extends beyond the file");
    }
    return true;
}

static const char *table_string(const Source *file, const ElfSectionHeader *table,
                                uint32_t offset) {
    if (table->type != SHT_STRTAB || offset >= table->size) return NULL;

    const char *name = (const char *)&file->bytes[table->offset + offset];
    size_t remaining = table->size - offset;
    if (!memchr(name, '\0', remaining)) return NULL;
    return name;
}

static ElfSymbol read_symbol(const Source *file, const ElfSectionHeader *table,
                             uint64_t index) {
    uint64_t offset = table->offset + index * ELF_SYMBOL_SIZE;
    const unsigned char *p = file->bytes + offset;
    return (ElfSymbol){
        .name = read_u32_le(p),
        .info = p[4],
        .other = p[5],
        .section = read_u16_le(p + 6),
        .value = read_u64_le(p + 8),
        .size = read_u64_le(p + 16)
    };
}

// Linking a Linux executable =================================================
//
// Choose segment addresses, copy sections, patch references and keep a
// symbol table for tools that inspect the finished file.

enum {
    ELF_PROGRAM_HEADER_SIZE = 56,
    BASE_PROGRAM_HEADER_COUNT = 3,
    X64_PAGE_SIZE = 4096,
    IMAGE_BASE = 0x400000
};

static bool align_offset(uint64_t offset, uint64_t alignment, uint64_t *result) {
    if (alignment == 0) alignment = 1;
    if (X64_PAGE_SIZE % alignment != 0) return false;

    uint64_t remainder = offset % alignment;
    uint64_t padding = 0;
    if (remainder != 0) padding = alignment - remainder;

    if (padding > UINT64_MAX - offset) return false;
    *result = offset + padding;
    return true;
}

enum {
    ET_EXEC = 2,
    PT_LOAD = 1,
    PT_GNU_STACK = 0x6474e551,
    PF_X = 1,
    PF_W = 2,
    PF_R = 4
};

typedef struct {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t virtual_address;
    uint64_t physical_address;
    uint64_t file_size;
    uint64_t memory_size;
    uint64_t alignment;
} ElfProgramHeader;

static bool write_program_header(ByteBuffer *out, const ElfProgramHeader *p) {
    return emit_u32_le(out, p->type)
        && emit_u32_le(out, p->flags)
        && emit_u64_le(out, p->offset)
        && emit_u64_le(out, p->virtual_address)
        && emit_u64_le(out, p->physical_address)
        && emit_u64_le(out, p->file_size)
        && emit_u64_le(out, p->memory_size)
        && emit_u64_le(out, p->alignment);
}

static ElfRela read_relocation(const Source *file, const ElfSectionHeader *table,
                               uint64_t index) {
    uint64_t offset = table->offset + index * ELF_RELA_SIZE;
    const unsigned char *p = &file->bytes[offset];

    uint64_t bits = read_u64_le(p + 16);
    int64_t addend;
    if (bits <= INT64_MAX) {
        addend = (int64_t)bits;
    } else {
        addend = -1 - (int64_t)(~bits);
    }

    return (ElfRela){
        .offset = read_u64_le(p),
        .info = read_u64_le(p + 8),
        .addend = addend
    };
}

// Linker inputs =============================================================
//
// Input offsets always describe the original file. Layout assigns a separate
// offset within one output group. Group zero means no placement yet.
typedef enum {
    PLACE_NONE,
    PLACE_TEXT,
    PLACE_RODATA,
    PLACE_DATA,
    PLACE_BSS,
    PLACE_GOT
} OutputGroup;

typedef struct {
    OutputGroup group;
    uint64_t offset;
} Placement;

typedef struct {
    ElfSectionHeader header;
    Placement placement;
} LinkSection;

typedef struct {
    const Source *file;
    LinkSection *sections;
    size_t section_count;
    uint32_t symbols_index;
    uint32_t section_names_index;
} LinkObject;

static bool valid_section_index(const LinkObject *object, uint32_t index) {
    return index != 0 && index < object->section_count;
}

// Section links can point forward, so check them after decoding every header.
static bool check_section_tables(const LinkObject *object) {
    const Source *file = object->file;
    const LinkSection *sections = object->sections;
    uint32_t symbols = object->symbols_index;
    if (!symbols) return object_error(file, "missing symbol table");

    const ElfSectionHeader *table = &sections[symbols].header;
    if (table->flags || table->entry_size != ELF_SYMBOL_SIZE ||
        table->size < ELF_SYMBOL_SIZE || table->size % ELF_SYMBOL_SIZE ||
        table->info > table->size / ELF_SYMBOL_SIZE) {
        return object_error(file, "invalid symbol table");
    }
    if (!valid_section_index(object, table->link) ||
        sections[table->link].header.type != SHT_STRTAB) {
        return object_error(file, "expected symbol names");
    }

    for (size_t i = 1; i < object->section_count; i++) {
        const ElfSectionHeader *rel = &sections[i].header;
        if (rel->type != SHT_RELA) continue;
        if ((rel->flags != 0 && rel->flags != SHF_INFO_LINK) ||
            rel->entry_size != ELF_RELA_SIZE || rel->size % ELF_RELA_SIZE ||
            rel->link != symbols || !valid_section_index(object, rel->info)) {
            return object_error(file, "invalid relocation table");
        }
    }
    return true;
}

static bool decode_object(const Source *file, LinkObject *object) {
    ElfHeader header;
    if (!read_object_header(file, &header)) return false;

    object->file = file;
    object->section_count = header.section_count;
    object->section_names_index = header.section_names;
    object->sections = calloc(header.section_count, sizeof *object->sections);
    if (!object->sections) {
        perror("calloc");
        return false;
    }

    // Leave slot zero unused so ELF indices work directly.
    for (uint32_t i = 1; i < header.section_count; i++) {
        ElfSectionHeader *section = &object->sections[i].header;
        if (!read_section(file, &header, i, section)) return false;
        uint64_t alignment = section->alignment;
        if (alignment && (alignment & (alignment - 1))) {
            return object_error(file, "invalid section alignment");
        }
    }

    const ElfSectionHeader *names = &object->sections[header.section_names].header;
    if (names->type != SHT_STRTAB) return object_error(file, "expected section names");
    for (uint32_t i = 1; i < header.section_count; i++) {
        const ElfSectionHeader *section = &object->sections[i].header;
        const char *name = table_string(file, names, section->name);
        if (!name) return object_error(file, "invalid section name");
        if (string_equals(name, ".note.GNU-stack") && (section->flags & SHF_EXECINSTR)) {
            return object_error(file, "executable stack requested");
        }
        if (section->type == SHT_REL) return object_error(file, "unsupported REL table");
        if (section->type == SHT_SYMTAB) {
            if (object->symbols_index) return object_error(file, "multiple symbol tables");
            object->symbols_index = i;
        }
    }
    return check_section_tables(object);
}

// A symbol number is meaningful only in the object that assigned it.
typedef struct {
    size_t object_index;
    uint32_t symbol_index;
} SymbolRef;

typedef struct {
    const char *name;
    SymbolRef definition;
} GlobalSymbol;

typedef struct {
    GlobalSymbol *items;
    size_t count;
    size_t capacity;
} GlobalSymbols;

static const GlobalSymbol *find_global(const GlobalSymbols *globals,
                                       const char *name) {
    for (size_t i = 0; i < globals->count; i++) {
        const GlobalSymbol *symbol = &globals->items[i];
        if (string_equals(symbol->name, name)) return symbol;
    }
    return NULL;
}

static bool define_global(GlobalSymbols *globals, const LinkObject *objects,
                          const char *name, SymbolRef definition) {
    const GlobalSymbol *previous = find_global(globals, name);
    if (previous) {
        const Source *file = objects[definition.object_index].file;
        const Source *first = objects[previous->definition.object_index].file;
        fprintf(stderr, "%s: duplicate definition of '%s'\n", file->path, name);
        fprintf(stderr, "%s: note: previous definition is here\n", first->path);
        return false;
    }

    if (globals->count == globals->capacity) {
        if (globals->capacity > SIZE_MAX / sizeof(GlobalSymbol) / 2) {
            fputs("too many global symbols\n", stderr);
            return false;
        }
        size_t capacity = globals->capacity ? globals->capacity * 2 : 8;
        GlobalSymbol *items = realloc(globals->items, capacity * sizeof *items);
        if (!items) {
            perror("realloc");
            return false;
        }
        globals->items = items;
        globals->capacity = capacity;
    }

    globals->items[globals->count++] = (GlobalSymbol){name, definition};
    return true;
}

static const ElfSectionHeader *symbol_table(const LinkObject *object) {
    return &object->sections[object->symbols_index].header;
}

static const char *symbol_name(const LinkObject *object, ElfSymbol symbol) {
    uint32_t strings = symbol_table(object)->link;
    return table_string(object->file, &object->sections[strings].header, symbol.name);
}

// Validate every input entry. Only strong global definitions enter the index.
static bool collect_definitions(const LinkObject *objects, size_t object_index,
                                GlobalSymbols *globals) {
    const LinkObject *object = &objects[object_index];
    const Source *file = object->file;
    const ElfSectionHeader *table = symbol_table(object);
    uint64_t count = table->size / ELF_SYMBOL_SIZE;
    if (count > UINT32_MAX) return object_error(file, "too many symbols");
    if (!table->info) return object_error(file, "invalid first global index");

    for (uint32_t i = 1; i < count; i++) {
        ElfSymbol symbol = read_symbol(file, table, i);
        const char *name = symbol_name(object, symbol);
        if (!name) return object_error(file, "invalid symbol name");

        unsigned binding = symbol.info >> 4;
        unsigned type = symbol.info & 15;
        const char *unsupported = NULL;
        if (binding == STB_WEAK) unsupported = "weak";
        else if (type == STT_TLS) unsupported = "thread-local";
        else if (symbol.section == SHN_COMMON || type == STT_COMMON) unsupported = "COMMON";
        if (unsupported) {
            fprintf(stderr, "%s: unsupported %s symbol '%s'\n",
                    file->path, unsupported, name);
            return false;
        }
        if (binding != STB_LOCAL && binding != STB_GLOBAL) {
            return object_error(file, "unsupported symbol binding");
        }
        if ((binding == STB_LOCAL) != (i < table->info)) {
            return object_error(file, "invalid local/global symbol order");
        }
        if (binding == STB_LOCAL && type == STT_FILE && symbol.section == SHN_ABS) {
            continue;
        }
        if (type != STT_NOTYPE && type != STT_FUNC && type != STT_OBJECT &&
            !(type == STT_SECTION && binding == STB_LOCAL)) {
            return object_error(file, "unsupported symbol type");
        }
        if (binding == STB_GLOBAL && !*name) {
            return object_error(file, "unnamed global symbol");
        }
        if (symbol.section == SHN_UNDEF) {
            if (binding == STB_LOCAL) return object_error(file, "undefined local symbol");
            continue;
        }
        if (symbol.section >= SHN_LORESERVE || !valid_section_index(object, symbol.section)) {
            return object_error(file, "unsupported symbol section");
        }
        const ElfSectionHeader *section = &object->sections[symbol.section].header;
        if (symbol.value > section->size || symbol.size > section->size - symbol.value) {
            return object_error(file, "symbol outside its section");
        }
        if (binding == STB_LOCAL) continue;
        if (!(section->flags & SHF_ALLOC)) {
            return object_error(file, "global definition outside allocated sections");
        }
        SymbolRef definition = {object_index, i};
        if (!define_global(globals, objects, name, definition)) return false;
    }
    return true;
}

static bool find_start(const LinkObject *objects, const GlobalSymbols *globals,
                       SymbolRef *entry) {
    const GlobalSymbol *start = find_global(globals, "_start");
    if (!start) {
        fputs("missing _start\n", stderr);
        return false;
    }
    const LinkObject *object = &objects[start->definition.object_index];
    ElfSymbol symbol = read_symbol(object->file, symbol_table(object),
                                   start->definition.symbol_index);
    const ElfSectionHeader *section = &object->sections[symbol.section].header;
    unsigned type = symbol.info & 15;
    if ((type != STT_FUNC && type != STT_NOTYPE) || section->type != SHT_PROGBITS ||
        section->flags != (SHF_ALLOC | SHF_EXECINSTR) || symbol.value >= section->size) {
        return object_error(object->file, "invalid _start");
    }
    *entry = start->definition;
    return true;
}

static const char *relocation_name(uint32_t type) {
    switch (type) {
        case R_X86_64_64:            return "R_X86_64_64";
        case R_X86_64_PC32:          return "R_X86_64_PC32";
        case R_X86_64_PLT32:         return "R_X86_64_PLT32";
        case R_X86_64_GOTPCREL:      return "R_X86_64_GOTPCREL";
        case R_X86_64_32:            return "R_X86_64_32";
        case R_X86_64_32S:           return "R_X86_64_32S";
        case R_X86_64_GOTPCRELX:     return "R_X86_64_GOTPCRELX";
        case R_X86_64_REX_GOTPCRELX: return "R_X86_64_REX_GOTPCRELX";
        default: return NULL;
    }
}

static bool relocation_error(const LinkObject *object, const LinkSection *target,
                             ElfRela ref, const char *message) {
    const Source *file = object->file;
    const ElfSectionHeader *names = &object->sections[object->section_names_index].header;
    const char *section = table_string(file, names, target->header.name);
    fprintf(stderr, "%s: %s+0x%" PRIx64 ": %s", file->path, section, ref.offset, message);

    uint32_t type = (uint32_t)ref.info;
    const char *kind = relocation_name(type);
    if (kind) fprintf(stderr, " (%s", kind);
    else fprintf(stderr, " (relocation type %" PRIu32, type);
    // A diagnostic can itself be caused by an invalid symbol index.
    const ElfSectionHeader *table = symbol_table(object);
    uint32_t index = (uint32_t)(ref.info >> 32);
    if (index && index < table->size / ELF_SYMBOL_SIZE) {
        ElfSymbol symbol = read_symbol(file, table, index);
        const char *name = symbol_name(object, symbol);
        if ((symbol.info & 15) == STT_SECTION && valid_section_index(object, symbol.section)) {
            name = table_string(file, names, object->sections[symbol.section].header.name);
        }
        if (name && *name) fprintf(stderr, ", symbol '%s'", name);
    }

    fputs(")\n", stderr);
    return false;
}

// Borrow a range of bytes from the object's string table. The range can
// end at a dot, so we need the length as well as the starting address.
typedef struct {
    const char *start;
    size_t length;
} LinkField;

static LinkField next_link_field(const char **cursor) {
    const char *p = *cursor;
    if (*p != '.' || !is_word_start(p[1])) return (LinkField){0};
    p++;
    const char *start = p;
    while (is_word_continue(*p)) p++;
    *cursor = p;
    return (LinkField){start, (size_t)(p - start)};
}

static bool field_equals(LinkField field, const char *word) {
    return field.start && field.length == strlen(word) &&
           memcmp(field.start, word, field.length) == 0;
}

static bool field_count(LinkField field, char tag, size_t *count) {
    if (field.length < 2 || field.start[0] != tag) return false;
    if (field.length > 2 && field.start[1] == '0') return false;

    size_t value = 0;
    for (size_t i = 1; i < field.length; i++) {
        if (!is_ascii_digit(field.start[i])) return false;
        size_t digit = field.start[i] - '0';
        if (value > (SIZE_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    *count = value;
    return true;
}

static bool link_count(const char **cursor, char tag, size_t *count) {
    return field_count(next_link_field(cursor), tag, count);
}

// The symbol writer and diagnostic reader share this recursion limit.
enum { MAX_LINK_NESTING = 64 };

// Save where each group begins. The role list comes before the result in
// the symbol, but we print it after the result in Ava source order.
typedef struct {
    LinkField qualified_name; // Empty for a function used as a type.
    bool associated;
    const char *encoding; // Beginning of the signature, after the qualified name.
    bool is_c;
    bool is_unsafe;
    const char *ordinary;
    size_t ordinary_count;
    const char *context;
    size_t context_count;
    const char *result;
} LinkSignature;

// Read one symbol from left to right. Only the error path asks us to
// locate the first differing byte within a chain of stored fields.
typedef struct {
    size_t definitions;
    const char *difference;
    LinkField owner;
    LinkField fields[MAX_LINK_NESTING];
} LinkScan;

static void print_link_field(LinkField field);
static bool read_link_signature(const char **p, LinkSignature *sig, size_t depth, LinkScan *scan);
static void print_link_signature(const LinkSignature *sig);

// Consume exactly one type. Only print after validating the entire symbol.
static bool read_link_type(const char **p, size_t depth, bool print, LinkScan *scan) {
    LinkField tag = next_link_field(p);
    if (tag.length && tag.start[0] == 't') {
        size_t count;
        if (depth >= MAX_LINK_NESTING || !field_count(tag, 't', &count) || count == 0)
            return false;
        if (print) fputc('(', stderr);
        for (size_t i = 0; i < count; i++) {
            if (print && i) fputs(", ", stderr);
            if (!read_link_type(p, depth + 1, print, scan)) return false;
        }
        if (print && count == 1) fputc(',', stderr);
        if (print) fputc(')', stderr);
        return true;
    }
    if (tag.length && tag.start[0] == 's') {
        size_t number, modules, count;
        if (depth >= MAX_LINK_NESTING || !field_count(tag, 's', &number)) return false;
        if (scan) {
            if (number != scan->definitions) return false;
            scan->definitions++; // The current record is visible to its callback fields.
        }
        if (!link_count(p, 'm', &modules) || !modules) return false;
        if (print) fprintf(stderr, "#%zu ", number);
        for (size_t i = 0; i < modules; i++) {
            LinkField module = next_link_field(p);
            if (!module.start) return false;
            if (print) {
                print_link_field(module);
                fputc('.', stderr);
            }
        }
        LinkField name = next_link_field(p);
        if (!name.start || !link_count(p, 'f', &count)) return false;
        if (print) {
            print_link_field(name);
            fputs(" {", stderr);
        }
        for (size_t i = 0; i < count; i++) {
            const char *start = *p;
            LinkField access = next_link_field(p);
            bool visible = field_equals(access, "pub");
            if (!visible && !field_equals(access, "priv")) return false;
            LinkField field = next_link_field(p);
            if (!field.start) return false;
            if (print) {
                fputs(i ? ", " : " ", stderr);
                if (visible) fputs("pub ", stderr);
                print_link_field(field);
                fputs(": ", stderr);
            }
            if (!read_link_type(p, depth + 1, print, scan)) return false;
            if (scan && scan->difference && start <= scan->difference && scan->difference < *p) {
                scan->owner = name;
                scan->fields[depth] = field;
            }
        }
        if (print) fputs(count ? " }" : "}", stderr);
        return true;
    }
    if (tag.length && tag.start[0] == 'b' && !field_equals(tag, "bool")) {
        size_t number;
        if (depth >= MAX_LINK_NESTING || !field_count(tag, 'b', &number) ||
            (scan && number >= scan->definitions)) return false;
        if (print) fprintf(stderr, "#%zu", number);
        return true;
    }
    if (field_equals(tag, "fn")) {
        if (depth >= MAX_LINK_NESTING) return false;
        LinkField abi = next_link_field(p);
        LinkSignature nested = {.is_c = field_equals(abi, "c")};
        if (!nested.is_c && !field_equals(abi, "ava")) return false;
        if (!read_link_signature(p, &nested, depth + 1, scan)) return false;
        if (print) print_link_signature(&nested);
        return true;
    }
    for (size_t i = TYPE_UNIT; i < FIRST_DYNAMIC; i++) {
        if (field_equals(tag, type_names[i])) {
            if (print) fputs(type_names[i], stderr);
            return true;
        }
    }
    return false;
}

static bool read_link_signature(const char **p, LinkSignature *sig, size_t depth, LinkScan *scan) {
    LinkField safety = next_link_field(p);
    sig->is_unsafe = field_equals(safety, "unsafe");
    if (!sig->is_unsafe && !field_equals(safety, "safe")) return false;

    if (!link_count(p, 'p', &sig->ordinary_count)) return false;
    sig->ordinary = *p;
    for (size_t i = 0; i < sig->ordinary_count; i++) {
        if (!read_link_type(p, depth, false, scan)) return false;
    }

    if (!link_count(p, 'c', &sig->context_count)) return false;
    sig->context = *p;
    for (size_t i = 0; i < sig->context_count; i++) {
        if (!next_link_field(p).start || !read_link_type(p, depth, false, scan)) return false;
    }

    if (!field_equals(next_link_field(p), "r")) return false;
    sig->result = *p;
    return read_link_type(p, depth, false, scan);
}

static bool decode_ava_symbol(const char *name, LinkSignature *sig) {
    size_t prefix = sizeof AVA_ABI_NAME - 1;
    if (strncmp(name, AVA_ABI_NAME, prefix) != 0) return false;
    const char *p = name + prefix;
    size_t modules;
    LinkField prefix_field = next_link_field(&p);
    bool associated = field_count(prefix_field, 'a', &modules);
    if (!associated && !field_count(prefix_field, 'm', &modules)) return false;
    if (!modules) return false;
    const char *start = p + 1;
    for (size_t i = 0; i < modules; i++)
        if (!next_link_field(&p).start) return false;
    if (associated && !next_link_field(&p).start) return false;
    if (!next_link_field(&p).start) return false;
    *sig = (LinkSignature){.qualified_name = {start, (size_t)(p - start)},
                           .associated = associated, .encoding = p};
    LinkScan scan = {0};
    return read_link_signature(&p, sig, 0, &scan) && *p == '\0';
}

static void print_link_field(LinkField field) {
    fwrite(field.start, 1, field.length, stderr);
}

static void print_link_signature(const LinkSignature *sig) {
    if (sig->is_unsafe) fputs("unsafe ", stderr);
    if (sig->is_c) fputs("abi \"c\" ", stderr);
    fputs("fn", stderr);
    if (sig->qualified_name.start) {
        fputc(' ', stderr);
        print_link_field(sig->qualified_name);
    }
    fputc('(', stderr);
    const char *p = sig->ordinary;
    for (size_t i = 0; i < sig->ordinary_count; i++) {
        if (i) fputs(", ", stderr);
        (void)read_link_type(&p, 0, true, NULL);
    }
    fputs(") -> ", stderr);
    p = sig->result;
    bool group = strncmp(p, ".fn.", 4) == 0;
    if (group) fputc('(', stderr);
    (void)read_link_type(&p, 0, true, NULL);
    if (group) fputc(')', stderr);
    if (!sig->context_count) return;

    fputs(" with (", stderr);
    p = sig->context;
    for (size_t i = 0; i < sig->context_count; i++) {
        if (i) fputs(", ", stderr);
        print_link_field(next_link_field(&p));
        fputs(": ", stderr);
        (void)read_link_type(&p, 0, true, NULL);
    }
    fputc(')', stderr);
}

static bool find_field_path(const char *signature, size_t offset, LinkScan *path) {
    LinkSignature ignored = {0};
    *path = (LinkScan){.difference = signature + offset};
    return read_link_signature(&signature, &ignored, 0, path) && path->owner.start;
}

static bool same_field_path(const LinkScan *a, const LinkScan *b) {
    if (a->owner.length != b->owner.length ||
        memcmp(a->owner.start, b->owner.start, a->owner.length)) return false;
    for (size_t i = 0; i < MAX_LINK_NESTING; i++) {
        LinkField x = a->fields[i], y = b->fields[i];
        if (x.length != y.length || (x.length && memcmp(x.start, y.start, x.length))) return false;
    }
    return true;
}

static void print_field_path(const LinkScan *path) {
    print_link_field(path->owner);
    for (size_t i = 0; i < MAX_LINK_NESTING; i++) {
        if (!path->fields[i].start) continue;
        fputc('.', stderr);
        print_link_field(path->fields[i]);
    }
}

// Called only after exact lookup fails. No candidate can satisfy the reference.
static void explain_undefined(const LinkObject *objects, const GlobalSymbols *globals,
                              const char *name) {
    LinkSignature expected;
    if (!decode_ava_symbol(name, &expected)) return;
    fputs("  expected: ", stderr);
    print_link_signature(&expected);
    fputc('\n', stderr);

    bool found = false;
    LinkField key = expected.qualified_name;
    for (size_t i = 0; i < globals->count; i++) {
        const GlobalSymbol *symbol = &globals->items[i];
        LinkSignature available;
        if (!decode_ava_symbol(symbol->name, &available)) continue;
        LinkField other = available.qualified_name;
        if (expected.associated != available.associated || other.length != key.length) continue;
        if (memcmp(other.start, key.start, key.length) != 0) continue;

        fputs("  provided: ", stderr);
        print_link_signature(&available);
        fprintf(stderr, " [%s]\n", objects[symbol->definition.object_index].file->path);
        size_t offset = 0;
        while (expected.encoding[offset] &&
               expected.encoding[offset] == available.encoding[offset]) offset++;
        LinkScan left, right;
        if (find_field_path(expected.encoding, offset, &left)) {
            fputs("  first differing field: ", stderr);
            print_field_path(&left);
            if (find_field_path(available.encoding, offset, &right) &&
                !same_field_path(&left, &right)) {
                fputs(" vs ", stderr);
                print_field_path(&right);
            }
            fputc('\n', stderr);
        }
        found = true;
    }
    if (!found) {
        fputs("  note: no " AVA_ABI_NAME " definition of ", stderr);
        print_link_field(key);
        fputs(" in the input objects\n", stderr);
    }
}

// A defined reference stays in its own object. Only an undefined reference
// needs a name lookup. Check the index before reading a symbol from the file.
static bool resolve_symbol(const LinkObject *objects, const GlobalSymbols *globals,
                           size_t origin, const LinkSection *target,
                           ElfRela ref, SymbolRef *definition) {
    const LinkObject *object = &objects[origin];
    const ElfSectionHeader *table = symbol_table(object);
    uint32_t index = (uint32_t)(ref.info >> 32);
    if (!index || index >= table->size / ELF_SYMBOL_SIZE) {
        return relocation_error(object, target, ref, "invalid relocation symbol index");
    }

    ElfSymbol symbol = read_symbol(object->file, table, index);
    if (symbol.section == SHN_UNDEF) {
        const char *name = symbol_name(object, symbol);
        const GlobalSymbol *global = find_global(globals, name);
        if (!global) {
            relocation_error(object, target, ref, "undefined symbol");
            explain_undefined(objects, globals, name);
            return false;
        }
        *definition = global->definition;
        object = &objects[definition->object_index];
        symbol = read_symbol(object->file, symbol_table(object), definition->symbol_index);
    } else {
        *definition = (SymbolRef){origin, index};
    }

    if (!valid_section_index(object, symbol.section) ||
        object->sections[symbol.section].placement.group == PLACE_NONE) {
        return relocation_error(&objects[origin], target, ref, "reference to discarded section");
    }
    return true;
}

// Offsets in each group start at zero. Later we will align the group itself
// to the strictest alignment requested by any of its input sections.
typedef struct {
    uint64_t size;
    uint64_t alignment;
} GroupLayout;

static bool place_section(const Source *file, LinkSection *section,
                          OutputGroup group, GroupLayout *layout) {
    const ElfSectionHeader *header = &section->header;
    uint64_t offset;
    if (!align_offset(layout->size, header->alignment, &offset)) {
        return object_error(file, "unsupported section alignment or layout overflow");
    }
    if (header->size > UINT64_MAX - offset) {
        return object_error(file, "output group too large");
    }

    section->placement = (Placement){group, offset};
    layout->size = offset + header->size;
    if (header->alignment > layout->alignment) {
        layout->alignment = header->alignment;
    }
    return true;
}

typedef struct {
    GroupLayout text;
    GroupLayout rodata;
    GroupLayout data;
    GroupLayout bss;
} SectionGroups;

static bool section_family(const char *name, const char *family) {
    size_t n = strlen(family);
    return strncmp(name, family, n) == 0 && (name[n] == '\0' || name[n] == '.');
}

// A mergeable constant occupies a whole number of fixed-size records.
// Preserve all records in their original order, including duplicates.
static bool supported_rodata(const ElfSectionHeader *header) {
    if (header->type != SHT_PROGBITS) return false;
    if (header->flags == SHF_ALLOC) return true;
    if (header->flags != (SHF_ALLOC | SHF_MERGE)) return false;
    return header->entry_size != 0 && header->size % header->entry_size == 0;
}

static bool place_input(const Source *file, const char *name,
                        LinkSection *section, SectionGroups *groups) {
    const ElfSectionHeader *header = &section->header;
    if (!(header->flags & SHF_ALLOC)) return true;

    // The standalone image does not provide foreign stack unwinding.
    if (string_equals(name, ".eh_frame")) {
        if (header->flags == SHF_ALLOC &&
            (header->type == SHT_X86_64_UNWIND || header->type == SHT_PROGBITS)) {
            return true;
        }
    } else if (section_family(name, ".rodata")) {
        if (supported_rodata(header)) {
            return place_section(file, section, PLACE_RODATA, &groups->rodata);
        }
    } else if (section_family(name, ".data")) {
        if (header->type == SHT_PROGBITS &&
            header->flags == (SHF_ALLOC | SHF_WRITE)) {
            return place_section(file, section, PLACE_DATA, &groups->data);
        }
    } else if (section_family(name, ".bss")) {
        if (header->type == SHT_NOBITS &&
            header->flags == (SHF_ALLOC | SHF_WRITE)) {
            return place_section(file, section, PLACE_BSS, &groups->bss);
        }
    } else if (header->flags & SHF_EXECINSTR) {
        if (header->type != SHT_PROGBITS ||
            header->flags != (SHF_ALLOC | SHF_EXECINSTR)) {
            return object_error(file, "unsupported executable section");
        }
        return place_section(file, section, PLACE_TEXT, &groups->text);
    }

    fprintf(stderr, "%s: unsupported allocated section '%s'\n", file->path, name);
    return false;
}

static bool place_sections(LinkObject *objects, size_t count, SectionGroups *groups) {
    for (size_t i = 0; i < count; i++) {
        LinkObject *object = &objects[i];
        const ElfSectionHeader *names = &object->sections[object->section_names_index].header;
        for (size_t j = 1; j < object->section_count; j++) {
            LinkSection *section = &object->sections[j];
            const char *name = table_string(object->file, names, section->header.name);
            if (!place_input(object->file, name, section, groups)) return false;
        }
    }
    return true;
}

typedef struct {
    uint64_t file_size;
    uint64_t bss_offset;
    uint64_t memory_size;
} WritableLayout;

// One writable load has a file-backed prefix and a zero-filled tail.
// Measure both from the start of the segment, after placing every input.
static bool plan_writable(const SectionGroups *groups, WritableLayout *layout) {
    layout->file_size = groups->data.size;
    layout->bss_offset = layout->file_size;
    if (groups->bss.size != 0 &&
        !align_offset(layout->file_size, groups->bss.alignment, &layout->bss_offset)) {
        return false;
    }
    if (groups->bss.size > UINT64_MAX - layout->bss_offset) return false;
    layout->memory_size = layout->bss_offset + groups->bss.size;
    return true;
}

enum { GOT_SLOT_BYTES = 8 };

// Before layout each slot holds the identity of its definition.
typedef struct {
    SymbolRef *items;
    size_t count;
    size_t capacity;
} Got;

static bool needs_got(uint32_t type) {
    return type == R_X86_64_GOTPCREL || type == R_X86_64_GOTPCRELX ||
           type == R_X86_64_REX_GOTPCRELX;
}

// A missing definition has index count, the next free position.
static size_t got_index(const Got *got, SymbolRef def) {
    for (size_t i = 0; i < got->count; i++) {
        if (got->items[i].object_index == def.object_index &&
            got->items[i].symbol_index == def.symbol_index) return i;
    }
    return got->count;
}

static bool add_slot(Got *got, SymbolRef def) {
    if (got_index(got, def) < got->count) return true;
    if (got->count == got->capacity) {
        if (got->capacity > SIZE_MAX / sizeof *got->items / 2) return false;
        size_t capacity = got->capacity ? got->capacity * 2 : 8;
        SymbolRef *items = realloc(got->items, capacity * sizeof *items);
        if (!items) return false;
        got->items = items;
        got->capacity = capacity;
    }
    got->items[got->count++] = def;
    return true;
}

static bool collect_slots(Got *got, const LinkObject *objects,
                          const GlobalSymbols *globals, size_t origin) {
    const LinkObject *object = &objects[origin];
    for (size_t i = 1; i < object->section_count; i++) {
        const ElfSectionHeader *rel = &object->sections[i].header;
        if (rel->type != SHT_RELA) continue;
        const LinkSection *target = &object->sections[rel->info];
        if (target->placement.group == PLACE_NONE) continue;
        uint64_t count = rel->size / ELF_RELA_SIZE;
        for (uint64_t j = 0; j < count; j++) {
            ElfRela ref = read_relocation(object->file, rel, j);
            if (!needs_got((uint32_t)ref.info)) continue;
            SymbolRef def;
            if (!resolve_symbol(objects, globals, origin, target, ref, &def)) return false;
            if (!add_slot(got, def)) {
                return relocation_error(object, target, ref, "cannot grow GOT");
            }
        }
    }
    return true;
}

typedef struct {
    uint16_t program_count;
    ElfProgramHeader read_only;
    ElfProgramHeader code;
    ElfProgramHeader writable;
    ElfProgramHeader stack;
    uint64_t rodata_offset;
    const Got *got;
    uint64_t got_offset;
    uint64_t bss_address;
    uint64_t entry_address;
    uint64_t file_end;
} LinkLayout;

// Each load starts on a page boundary. Check the whole range before
// calculating addresses or converting file offsets to size_t.
static bool plan_load(ElfProgramHeader *load, uint32_t flags, uint64_t offset,
                      uint64_t file_size, uint64_t memory_size) {
    if (offset % X64_PAGE_SIZE != 0 || file_size > memory_size) return false;
    if (offset > SIZE_MAX || file_size > SIZE_MAX - offset) return false;
    if (offset > UINT64_MAX - IMAGE_BASE) return false;
    uint64_t address = IMAGE_BASE + offset;
    if (memory_size > UINT64_MAX - address) return false;

    *load = (ElfProgramHeader){
        .type = PT_LOAD, .flags = flags, .offset = offset,
        .virtual_address = address,
        .file_size = file_size, .memory_size = memory_size,
        .alignment = X64_PAGE_SIZE
    };
    return true;
}

// Placement is relative to an output group. Add that group's address
// to recover the address of the first byte of this input section.
static bool section_address(const LinkLayout *layout, Placement place,
                            uint64_t *address) {
    uint64_t base;
    switch (place.group) {
        case PLACE_TEXT:   base = layout->code.virtual_address; break;
        case PLACE_RODATA: base = IMAGE_BASE + layout->rodata_offset; break;
        case PLACE_DATA:   base = layout->writable.virtual_address; break;
        case PLACE_BSS:    base = layout->bss_address; break;
        default: return false;
    }
    *address = base + place.offset;
    return true;
}

// The caller supplies a resolved definition. Its value is relative
// to the defining input section, even when another object refers to it.
static bool symbol_address(const LinkObject *objects, const LinkLayout *layout,
                           SymbolRef definition, uint64_t *address) {
    const LinkObject *owner = &objects[definition.object_index];
    ElfSymbol symbol = read_symbol(owner->file, symbol_table(owner),
                                   definition.symbol_index);
    Placement place = owner->sections[symbol.section].placement;
    uint64_t start;
    if (!section_address(layout, place, &start)) {
        return object_error(owner->file, "symbol in discarded section");
    }
    *address = start + symbol.value;
    return true;
}

static bool plan_link(const LinkObject *objects, SymbolRef entry, const Got *got,
                      const SectionGroups *groups, LinkLayout *layout) {
    const LinkObject *owner = &objects[entry.object_index];
    const Source *file = owner->file;
    WritableLayout rw;
    if (!plan_writable(groups, &rw)) {
        return object_error(file, "writable segment too large");
    }

    *layout = (LinkLayout){0};
    layout->program_count = BASE_PROGRAM_HEADER_COUNT + (rw.memory_size != 0);
    layout->stack = (ElfProgramHeader){.type = PT_GNU_STACK, .flags = PF_R | PF_W};
    uint64_t headers = ELF_HEADER_SIZE + layout->program_count * ELF_PROGRAM_HEADER_SIZE;
    if (!align_offset(headers, groups->rodata.alignment, &layout->rodata_offset) ||
        groups->rodata.size > UINT64_MAX - layout->rodata_offset) {
        return object_error(file, "cannot place read-only data");
    }
    uint64_t read_end = layout->rodata_offset + groups->rodata.size;
    layout->got = got;
    if (got->count) {
        if (!align_offset(read_end, GOT_SLOT_BYTES, &layout->got_offset) ||
            got->count > (UINT64_MAX - layout->got_offset) / GOT_SLOT_BYTES) {
            return object_error(file, "GOT too large");
        }
        read_end = layout->got_offset + (uint64_t)got->count * GOT_SLOT_BYTES;
    }
    if (!plan_load(&layout->read_only, PF_R, 0, read_end, read_end)) {
        return object_error(file, "read-only segment too large");
    }

    uint64_t text_offset;
    if (!align_offset(read_end, X64_PAGE_SIZE, &text_offset) ||
        !plan_load(&layout->code, PF_R | PF_X, text_offset,
                   groups->text.size, groups->text.size)) {
        return object_error(file, "cannot place code segment");
    }
    layout->file_end = text_offset + groups->text.size;

    if (rw.memory_size != 0) {
        uint64_t offset;
        if (!align_offset(layout->file_end, X64_PAGE_SIZE, &offset) ||
            !plan_load(&layout->writable, PF_R | PF_W, offset,
                       rw.file_size, rw.memory_size)) {
            return object_error(file, "cannot place writable segment");
        }
        layout->bss_address = layout->writable.virtual_address + rw.bss_offset;
        // Later symbol and section tables can follow the file-backed bytes.
        layout->file_end = offset + rw.file_size;
    }
    // find_start already checked that the entry is inside executable code.
    return symbol_address(objects, layout, entry, &layout->entry_address);
}

// Compute S + A - P without converting large addresses to signed integers.
static bool relative32(uint64_t symbol, int64_t addend, uint64_t place,
                       uint32_t *bits) {
    bool negative = symbol < place;
    uint64_t distance = negative ? place - symbol : symbol - place;

    // Convert before negating so even INT64_MIN has a representable magnitude.
    bool subtract = addend < 0;
    uint64_t amount = subtract ? -(uint64_t)addend : (uint64_t)addend;
    if (negative == subtract) {
        if (amount > UINT64_MAX - distance) return false;
        distance += amount;
    } else if (distance >= amount) {
        distance -= amount;
    } else {
        distance = amount - distance;
        negative = subtract;
    }

    uint64_t limit = negative ? (uint64_t)INT32_MAX + 1 : INT32_MAX;
    if (distance > limit) return false;
    *bits = (uint32_t)(negative ? -distance : distance);
    return true;
}

// A reference may name a BSS symbol, but the field must have bytes in the file.
static bool relocation_field(const LinkObject *object, const LinkLayout *layout,
                             const LinkSection *target, ElfRela ref,
                             uint64_t width, uint64_t *place) {
    if (target->header.type == SHT_NOBITS) {
        return relocation_error(object, target, ref, "relocation field in NOBITS section");
    }
    uint64_t size = target->header.size;
    if (ref.offset > size || width > size - ref.offset) {
        return relocation_error(object, target, ref, "relocation field outside input section");
    }
    uint64_t start;
    if (!section_address(layout, target->placement, &start)) {
        return relocation_error(object, target, ref, "relocation field has no address");
    }
    *place = start + ref.offset;
    return true;
}

// Compute S + A before checking whether the instruction can hold it.
static bool absolute_address(uint64_t symbol, int64_t addend, uint64_t *address) {
    if (addend < 0) {
        uint64_t amount = -(uint64_t)addend;
        if (amount > symbol) return false;
        *address = symbol - amount;
    } else {
        uint64_t amount = (uint64_t)addend;
        if (amount > UINT64_MAX - symbol) return false;
        *address = symbol + amount;
    }
    return true;
}

// In our layout every file-backed load has the same address bias.
// A pointer into the image is valid only until the next buffer growth.
static uint8_t *image_field(ByteBuffer *out, uint64_t address, uint64_t width) {
    if (address < IMAGE_BASE) return NULL;
    uint64_t offset = address - IMAGE_BASE;
    if (offset > out->count || width > out->count - offset) return NULL;
    return out->bytes + offset;
}

static bool begin_image(ByteBuffer *out, const LinkLayout *layout) {
    // Reserve the ELF header. Its section table offset is still unknown.
    for (size_t i = 0; i < ELF_HEADER_SIZE; i++) {
        if (!emit_byte(out, 0)) return false;
    }
    if (!write_program_header(out, &layout->read_only) ||
        !write_program_header(out, &layout->code)) return false;
    if (layout->writable.memory_size &&
        !write_program_header(out, &layout->writable)) return false;
    if (!write_program_header(out, &layout->stack)) return false;

    // Leave zeroes in alignment gaps. The loader supplies the BSS bytes.
    while (out->count < layout->file_end) {
        if (!emit_byte(out, 0)) return false;
    }
    return out->count == layout->file_end;
}

static bool copy_object(ByteBuffer *out, const LinkObject *object,
                        const LinkLayout *layout) {
    for (size_t i = 1; i < object->section_count; i++) {
        const LinkSection *section = &object->sections[i];
        OutputGroup group = section->placement.group;
        const ElfSectionHeader *input = &section->header;
        if (group == PLACE_NONE || group == PLACE_BSS || !input->size) continue;

        uint64_t address;
        if (!section_address(layout, section->placement, &address)) return false;
        uint8_t *dest = image_field(out, address, input->size);
        if (!dest) return object_error(object->file, "section outside image");
        memcpy(dest, object->file->bytes + input->offset, input->size);
    }
    return true;
}

// plan_link has checked the whole table fits in the read-only load.
static uint64_t slot_address(const LinkLayout *layout, size_t index) {
    return IMAGE_BASE + layout->got_offset + (uint64_t)index * GOT_SLOT_BYTES;
}

static bool fill_slots(ByteBuffer *out, const LinkObject *objects,
                       const LinkLayout *layout) {
    for (size_t i = 0; i < layout->got->count; i++) {
        SymbolRef def = layout->got->items[i];
        uint8_t *dest = image_field(out, slot_address(layout, i), GOT_SLOT_BYTES);
        if (!dest) return object_error(objects[def.object_index].file, "GOT outside image");
        uint64_t address;
        if (!symbol_address(objects, layout, def, &address)) return false;
        for (size_t j = 0; j < GOT_SLOT_BYTES; j++) {
            dest[j] = (uint8_t)address;
            address >>= 8;
        }
    }
    return true;
}

static bool patch_relocation(const LinkObject *objects, const GlobalSymbols *globals,
                             const LinkLayout *layout, size_t origin,
                             const LinkSection *target, ElfRela ref, ByteBuffer *out) {
    const LinkObject *object = &objects[origin];
    uint32_t type = (uint32_t)ref.info;
    size_t width;
    switch (type) {
        case R_X86_64_NONE:
            return true;
        case R_X86_64_PC32:
        case R_X86_64_PLT32:
        case R_X86_64_GOTPCREL:
        case R_X86_64_GOTPCRELX:
        case R_X86_64_REX_GOTPCRELX:
        case R_X86_64_32:
        case R_X86_64_32S:
            width = 4;
            break;
        case R_X86_64_64:
            width = 8;
            break;
        default:
            return relocation_error(object, target, ref, "unsupported relocation");
    }

    uint64_t place, symbol;
    SymbolRef definition;
    if (!relocation_field(object, layout, target, ref, width, &place) ||
        !resolve_symbol(objects, globals, origin, target, ref, &definition)) {
        return false;
    }

    // A GOT reference measures the distance to the slot holding the address.
    bool indirect = needs_got(type);
    if (indirect) {
        size_t i = got_index(layout->got, definition);
        if (i == layout->got->count) {
            return relocation_error(object, target, ref, "missing GOT slot");
        }
        symbol = slot_address(layout, i);
    } else if (!symbol_address(objects, layout, definition, &symbol)) {
        return false;
    }

    uint64_t bits;
    if (type == R_X86_64_PC32 || type == R_X86_64_PLT32 || indirect) {
        uint32_t displacement;
        if (!relative32(symbol, ref.addend, place, &displacement)) {
            return relocation_error(object, target, ref, "relative displacement out of range");
        }
        bits = displacement;
    } else {
        if (!absolute_address(symbol, ref.addend, &bits)) {
            return relocation_error(object, target, ref, "absolute address out of range");
        }
        // The processor must recover the original address from the field.
        if (type == R_X86_64_32 && bits > UINT32_MAX) {
            return relocation_error(object, target, ref, "address out of range");
        }
        if (type == R_X86_64_32S && !fits_signed_32(bits)) {
            return relocation_error(object, target, ref, "address out of range");
        }
    }

    uint8_t *field = image_field(out, place, width);
    if (!field) return relocation_error(object, target, ref, "field outside image");
    for (size_t i = 0; i < width; i++) {
        field[i] = (uint8_t)bits;
        bits >>= 8;
    }
    return true;
}

static bool patch_object(const LinkObject *objects, const GlobalSymbols *globals,
                         const LinkLayout *layout, size_t origin, ByteBuffer *out) {
    const LinkObject *object = &objects[origin];
    for (size_t i = 1; i < object->section_count; i++) {
        const ElfSectionHeader *rel = &object->sections[i].header;
        if (rel->type != SHT_RELA) continue;
        const LinkSection *target = &object->sections[rel->info];
        if (target->placement.group == PLACE_NONE) continue;

        uint64_t count = rel->size / ELF_RELA_SIZE;
        for (uint64_t j = 0; j < count; j++) {
            ElfRela ref = read_relocation(object->file, rel, j);
            if (!patch_relocation(objects, globals, layout, origin, target, ref, out)) {
                return false;
            }
        }
    }
    return true;
}

// A null header, at most five allocated sections and three tables.
// The output index of a group depends on which earlier groups are empty.
enum { MAX_LINK_SECTIONS = 1 + 5 + 3 };

typedef struct {
    ElfSectionHeader headers[MAX_LINK_SECTIONS];
    uint16_t count;
    uint16_t index[PLACE_GOT + 1];
    ByteBuffer names;
    ByteBuffer strings;
    ByteBuffer symbols;
} ImageTables;

static bool add_group(ImageTables *tables, OutputGroup group, const char *name,
                      GroupLayout group_layout, uint64_t address, uint64_t offset,
                      uint64_t flags) {
    if (!group_layout.size) return true;
    uint16_t index = tables->count++;
    tables->index[group] = index;
    ElfSectionHeader *section = &tables->headers[index];
    *section = (ElfSectionHeader){
        .type = group == PLACE_BSS ? SHT_NOBITS : SHT_PROGBITS,
        .flags = SHF_ALLOC | flags, .address = address, .offset = offset,
        .size = group_layout.size, .alignment = group_layout.alignment
    };
    return append_name(&tables->names, name, &section->name);
}

static bool describe_groups(ImageTables *tables, const SectionGroups *groups,
                            const LinkLayout *layout) {
    tables->count = 1;
    return emit_byte(&tables->names, 0)
        && add_group(tables, PLACE_TEXT, ".text", groups->text,
                     layout->code.virtual_address, layout->code.offset, SHF_EXECINSTR)
        && add_group(tables, PLACE_RODATA, ".rodata", groups->rodata,
                     IMAGE_BASE + layout->rodata_offset, layout->rodata_offset, 0)
        && add_group(tables, PLACE_GOT, ".got",
                     (GroupLayout){(uint64_t)layout->got->count * GOT_SLOT_BYTES, GOT_SLOT_BYTES},
                     IMAGE_BASE + layout->got_offset, layout->got_offset, 0)
        && add_group(tables, PLACE_DATA, ".data", groups->data,
                     layout->writable.virtual_address, layout->writable.offset, SHF_WRITE)
        && add_group(tables, PLACE_BSS, ".bss", groups->bss,
                     layout->bss_address, layout->file_end, SHF_WRITE);
}

// The input table's sh_info already divides its locals from its globals.
static bool append_definitions(ImageTables *tables, const LinkObject *object,
                               unsigned binding) {
    const ElfSectionHeader *table = symbol_table(object);
    uint32_t count = (uint32_t)(table->size / ELF_SYMBOL_SIZE);
    uint32_t first = binding == STB_LOCAL ? 1 : table->info;
    uint32_t end = binding == STB_LOCAL ? table->info : count;
    for (uint32_t i = first; i < end; i++) {
        ElfSymbol symbol = read_symbol(object->file, table, i);
        unsigned type = symbol.info & 15;
        if (symbol.section == SHN_UNDEF || type == STT_FILE || type == STT_SECTION) {
            continue;
        }

        Placement place = object->sections[symbol.section].placement;
        uint16_t index = tables->index[place.group];
        if (!index) continue;
        symbol.section = index;
        symbol.value += tables->headers[index].address + place.offset;

        const char *name = symbol_name(object, symbol);
        if (tables->strings.count > UINT32_MAX ||
            tables->symbols.count / ELF_SYMBOL_SIZE >= UINT32_MAX) {
            return object_error(object->file, "executable symbol table too large");
        }
        if (*name && !append_name(&tables->strings, name, &symbol.name)) return false;
        if (!*name) symbol.name = 0;
        if (!write_symbol(&tables->symbols, &symbol)) return false;
    }
    return true;
}

static bool append_tables(ByteBuffer *out, ImageTables *tables,
                          const LinkObject *objects, size_t count) {
    uint16_t sym = tables->count++;
    uint16_t str = tables->count++;
    uint16_t shstr = tables->count++;
    ElfSectionHeader *sections = tables->headers;
    sections[sym] = (ElfSectionHeader){
        .type = SHT_SYMTAB, .link = str, .alignment = ELF_TABLE_ALIGNMENT,
        .entry_size = ELF_SYMBOL_SIZE
    };
    sections[str] = (ElfSectionHeader){.type = SHT_STRTAB, .alignment = 1};
    sections[shstr] = sections[str];
    if (!append_name(&tables->names, ".symtab", &sections[sym].name) ||
        !append_name(&tables->names, ".strtab", &sections[str].name) ||
        !append_name(&tables->names, ".shstrtab", &sections[shstr].name)) return false;

    ElfSymbol empty = {0};
    if (!write_symbol(&tables->symbols, &empty) || !emit_byte(&tables->strings, 0)) {
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        if (!append_definitions(tables, &objects[i], STB_LOCAL)) return false;
    }
    sections[sym].info = (uint32_t)(tables->symbols.count / ELF_SYMBOL_SIZE);
    for (size_t i = 0; i < count; i++) {
        if (!append_definitions(tables, &objects[i], STB_GLOBAL)) return false;
    }
    return append_section(out, &sections[sym], &tables->symbols)
        && append_section(out, &sections[str], &tables->strings)
        && append_section(out, &sections[shstr], &tables->names);
}

static bool finish_image(ByteBuffer *out, const LinkObject *objects, size_t count,
                         const SectionGroups *groups, const LinkLayout *layout) {
    ImageTables tables = {0};
    bool ok = describe_groups(&tables, groups, layout)
           && append_tables(out, &tables, objects, count);
    free(tables.names.bytes);
    free(tables.strings.bytes);
    free(tables.symbols.bytes);
    if (!ok || !align_buffer(out, ELF_TABLE_ALIGNMENT)) return false;

    ElfHeader header = {
        .ident = {0x7f, 'E', 'L', 'F', ELFCLASS64, ELFDATA2LSB, EV_CURRENT},
        .type = ET_EXEC, .machine = EM_X86_64, .version = EV_CURRENT,
        .entry = layout->entry_address,
        .program_offset = ELF_HEADER_SIZE, .section_offset = out->count,
        .header_size = ELF_HEADER_SIZE,
        .program_entry_size = ELF_PROGRAM_HEADER_SIZE,
        .program_count = layout->program_count,
        .section_entry_size = ELF_SECTION_HEADER_SIZE,
        .section_count = tables.count,
        .section_names = tables.count - 1 // .shstrtab was appended last.
    };
    for (uint16_t i = 0; i < tables.count; i++) {
        if (!write_section_header(out, &tables.headers[i])) return false;
    }
    return install_elf_header(out, &header);
}

// Both producers keep their bytes alive. Only decoded metadata belongs here.
static bool link_objects(const Source *generated, const Sources *files,
                         const char *output_path) {
    size_t first_disk = generated ? 1 : 0;
    size_t count = first_disk + files->count;
    LinkObject *objects = calloc(count, sizeof *objects);
    if (!objects) {
        perror("calloc");
        return false;
    }

    bool ok = true;
    if (generated) ok = decode_object(generated, &objects[0]);
    for (size_t i = 0; ok && i < files->count; i++) {
        ok = decode_object(&files->items[i], &objects[first_disk + i]);
    }

    GlobalSymbols globals = {0};
    for (size_t i = 0; ok && i < count; i++) {
        ok = collect_definitions(objects, i, &globals);
    }
    SymbolRef entry;
    if (ok) ok = find_start(objects, &globals, &entry);
    SectionGroups groups = {
        .text = {.alignment = 1},
        .rodata = {.alignment = 1},
        .data = {.alignment = 1},
        .bss = {.alignment = 1}
    };
    if (ok) ok = place_sections(objects, count, &groups);

    Got got = {0};
    for (size_t i = 0; ok && i < count; i++) {
        ok = collect_slots(&got, objects, &globals, i);
    }

    LinkLayout layout;
    if (ok) ok = plan_link(objects, entry, &got, &groups, &layout);

    ByteBuffer image = {0};
    if (ok) ok = begin_image(&image, &layout);
    if (ok) ok = fill_slots(&image, objects, &layout);
    for (size_t i = 0; ok && i < count; i++) {
        ok = copy_object(&image, &objects[i], &layout);
    }
    for (size_t i = 0; ok && i < count; i++) {
        ok = patch_object(objects, &globals, &layout, i, &image);
    }
    if (ok) ok = finish_image(&image, objects, count, &groups, &layout);
    if (ok) ok = write_binary(output_path, &image);

    free(image.bytes);
    free(got.items);
    free(globals.items);
    for (size_t i = 0; i < count; i++) free(objects[i].sections);
    free(objects);
    return ok;
}

static bool link_files(const Source *generated, char **paths, size_t count,
                       const char *output_path) {
    Sources files = {0};
    bool ok = true;
    for (size_t i = 0; ok && i < count; i++) {
        size_t id;
        ok = load_source(&files, paths[i], &id);
    }
    if (ok) ok = link_objects(generated, &files, output_path);
    free_sources(&files);
    return ok;
}

// Ava link names =============================================================
//
// A public definition and an external declaration must produce the same
// bytes even when they come from different files and use different aliases.

static bool symbol_text(ByteBuffer *out, const char *text) {
    for (size_t i = 0; text[i]; i++) {
        if (!emit_byte(out, text[i])) return false;
    }
    return true;
}

static bool symbol_token(ByteBuffer *out, const Sources *sources, Token token) {
    const Source *source = &sources->items[token.source_id];
    for (size_t i = 0; i < token.length; i++) {
        if (!emit_byte(out, source->bytes[token.start + i])) return false;
    }
    return true;
}

static bool symbol_count_field(ByteBuffer *out, char kind, size_t count) {
    // The dot, the field letter, up to 20 decimal digits and a terminator.
    char field[sizeof ".m" + 20];
    int length = snprintf(field, sizeof field, ".%c%zu", kind, count);
    if (length < 0 || (size_t)length >= sizeof field) return false;
    return symbol_text(out, field);
}

// Ordinals belong to a single link name. Zero in numbers means unseen.
typedef struct {
    const Compilation *compilation;
    ByteBuffer *out;
    size_t *numbers;
    size_t count;
} SymbolWriter;

static bool symbol_module(ByteBuffer *out, char tag, const unsigned char *module, size_t length) {
    size_t components = 1;
    for (size_t i = 0; i < length; i++)
        if (module[i] == '.') components++;
    if (!symbol_count_field(out, tag, components) || !emit_byte(out, '.')) return false;
    for (size_t i = 0; i < length; i++)
        if (!emit_byte(out, module[i])) return false;
    return true;
}

static Token canonical_name(const Structure *decl) {
    if (decl->external_module.length) return decl->external_name;
    return decl->published ? decl->interface_name : decl->name;
}

static bool symbol_owner(ByteBuffer *out, const Compilation *c, const Structure *decl) {
    Token owner = decl->external_module;
    if (owner.length) {
        const Source *src = &c->sources.items[owner.source_id];
        if (!symbol_module(out, 'm', src->bytes + owner.start + 1, owner.length - 2)) return false;
    } else {
        if (!c->library_module) {
            call_error(&c->sources, decl->name, "no published module for structure", decl->name);
            return false;
        }
        if (!symbol_module(out, 'm', (const unsigned char *)c->library_module,
                           strlen(c->library_module))) return false;
    }
    return emit_byte(out, '.') && symbol_token(out, &c->sources, canonical_name(decl));
}

static bool symbol_signature(SymbolWriter *writer,
                             const Signature *sig, size_t depth);

static bool symbol_type(SymbolWriter *writer, TypeId type, size_t depth) {
    const Compilation *c = writer->compilation;
    ByteBuffer *out = writer->out;
    if (type == TYPE_UNKNOWN) return false;
    if (type < FIRST_DYNAMIC)
        return emit_byte(out, '.') && symbol_text(out, type_names[type]);

    if (depth >= MAX_LINK_NESTING) {
        fputs("ava: type nested too deeply in link name\n", stderr);
        return false;
    }

    const Structure *decl = structure_for(c, type);
    if (decl) {
        size_t index = type_entry(&c->types, type)->index;
        if (!writer->numbers) {
            writer->numbers = calloc(c->program.structure_count, sizeof *writer->numbers);
            if (!writer->numbers) {
                perror("calloc");
                return false;
            }
        }
        // Reserve before descent. A callback field can refer back to its owner.
        if (writer->numbers[index])
            return symbol_count_field(out, 'b', writer->numbers[index] - 1);
        size_t number = writer->count++;
        writer->numbers[index] = number + 1;
        if (!symbol_count_field(out, 's', number) ||
            !symbol_owner(out, c, decl) ||
            !symbol_count_field(out, 'f', decl->field_count)) return false;
        for (size_t i = 0; i < decl->field_count; i++) {
            const Field *field = &decl->fields[i];
            if (!symbol_text(out, field->is_public ? ".pub." : ".priv.") ||
                !symbol_token(out, &c->sources, field->name) ||
                !symbol_type(writer, field->type_kind, depth + 1)) return false;
        }
        return true;
    }
    // Count the immediate elements, including those that occupy no words.
    const AggregateType *tuple = tuple_for(&c->types, type);
    if (tuple) {
        if (!symbol_count_field(out, 't', tuple->count)) return false;
        for (size_t i = 0; i < tuple->count; i++) {
            if (!symbol_type(writer, tuple->elements[i], depth + 1)) return false;
        }
        return true;
    }

    const Signature *sig = signature_for(&c->types, type);
    return sig && symbol_text(out, sig->abi == ABI_C ? ".fn.c" : ".fn.ava") &&
           symbol_signature(writer, sig, depth + 1);
}

// Named functions and nested function types share this part of the spelling.
static bool symbol_signature(SymbolWriter *writer,
                             const Signature *sig, size_t depth) {
    const Compilation *c = writer->compilation;
    ByteBuffer *out = writer->out;
    size_t split = sig->ordinary_count;
    if (!symbol_text(out, sig->is_unsafe ? ".unsafe" : ".safe") ||
        !symbol_count_field(out, 'p', split)) return false;
    for (size_t i = 0; i < split; i++) {
        if (!symbol_type(writer, sig->parameters[i], depth)) return false;
    }

    if (!symbol_count_field(out, 'c', sig->count - split)) return false;
    for (size_t i = split; i < sig->count; i++) {
        if (!emit_byte(out, '.') || !symbol_token(out, &c->sources, sig->roles[i - split]) ||
            !symbol_type(writer, sig->parameters[i], depth)) return false;
    }
    return symbol_text(out, ".r") && symbol_type(writer, sig->result, depth);
}

static bool encode_ava_symbol(ByteBuffer *out, const Compilation *c,
                              const unsigned char *module, size_t length,
                              Token name, const Function *fn) {
    // An associated item has a separate name even when its signature
    // matches a free function in a module named after the structure.
    if (!symbol_text(out, AVA_ABI_NAME) ||
        !symbol_module(out, fn->impl_id ? 'a' : 'm', module, length)) return false;
    if (fn->impl_id) {
        const ModuleName *owner = c->program.impls[fn->impl_id - 1].owner;
        const Structure *decl = structure_for(c, owner_type(c, owner));
        if (!decl || !emit_byte(out, '.') ||
            !symbol_token(out, &c->sources, canonical_name(decl))) return false;
    }
    const Signature *sig = signature_for(&c->types, fn->signature_id);
    SymbolWriter writer = {.compilation = c, .out = out};
    bool ok = sig && emit_byte(out, '.') && symbol_token(out, &c->sources, name) &&
              symbol_signature(&writer, sig, 0) && emit_byte(out, 0);
    free(writer.numbers);
    return ok;
}

// Transfer the completed string to the declaration or public binding.
static char *ava_link_name(const Compilation *c, const unsigned char *module,
                           size_t length, Token name, const Function *fn) {
    ByteBuffer out = {0};
    if (!encode_ava_symbol(&out, c, module, length, name, fn)) {
        free(out.bytes);
        return NULL;
    }
    return (char *)out.bytes;
}

// Finish binding imports before allocating names. Module entries are copied
// during binding, and only the completed root entries own exported symbols.
static bool prepare_ava_symbols(Compilation *compilation) {
    const Sources *sources = &compilation->sources;
    Program *program = &compilation->program;
    for (size_t i = 0; i < program->count; i++) {
        Function *fn = &program->functions[i];
        if (!is_external_ava(fn)) continue;
        Token module = fn->external_module;
        const Source *source = &sources->items[module.source_id];
        // Exclude the two quotes around the validated module name.
        const unsigned char *text = source->bytes + module.start + 1;
        fn->external_symbol = ava_link_name(compilation, text, module.length - 2,
                                             fn->external_name, fn);
        if (!fn->external_symbol) return false;
    }

    if (!compilation->library_module) return true;
    const char *module = compilation->library_module;
    for (size_t i = 0; i < program->count; i++) {
        Function *fn = &program->functions[i];
        if (!fn->impl_id || !fn->is_ava_export) continue;
        fn->member_symbol = ava_link_name(compilation, (const unsigned char *)module,
                                           strlen(module), fn->name, fn);
        if (!fn->member_symbol) return false;
    }
    Module *root = &compilation->modules.items[0];
    for (size_t i = 0; i < root->name_count; i++) {
        ModuleName *entry = &root->names[i];
        if (!entry->is_public || entry->kind != NAME_FUNCTION) continue;
        const Function *fn = &program->functions[entry->target];
        if (!fn->is_ava_export) continue;
        entry->export_symbol = ava_link_name(compilation, (const unsigned char *)module,
                                              strlen(module), entry->name, fn);
        if (!entry->export_symbol) return false;
    }
    return true;
}

static void print_link_names(const Compilation *compilation) {
    const Module *root = &compilation->modules.items[0];
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *entry = &root->names[i];
        if (entry->export_symbol) printf("export %s\n", entry->export_symbol);
    }
    const Program *program = &compilation->program;
    for (size_t i = 0; i < program->count; i++) {
        const Function *fn = &program->functions[i];
        if (fn->member_symbol) printf("export %s\n", fn->member_symbol);
        if (fn->external_symbol) printf("extern %s\n", fn->external_symbol);
    }
}

// Ava interfaces =============================================================

static void write_interface_name(FILE *out, const Sources *sources, Token name) {
    const Source *source = &sources->items[name.source_id];
    fwrite(source->bytes + name.start, 1, name.length, out);
}

// A calculated function index identifies a declaration in this compilation.
// A client needs a name visible in the interface we are about to publish.
static const Token *public_callback(const Compilation *c, Token at,
                                    const Expression *expr, Value value) {
    const Sources *sources = &c->sources;
    const Module *root = &c->modules.items[0];
    if (value.bits >= c->program.count ||
        c->program.functions[value.bits].signature_id != value.type) {
        fputs("ava: invalid callback default\n", stderr);
        return NULL;
    }

    const Token *choice = NULL;
    bool ambiguous = false;
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *name = &root->names[i];
        if (!name->is_public || name->kind != NAME_FUNCTION ||
            name->target != value.bits) continue;

        // A direct reference can distinguish two aliases for the same body.
        if (expr->is_function_ref && same_spelling(sources, expr->token, name->name))
            return &name->name;
        if (choice) ambiguous = true;
        choice = &name->name;
    }
    if (choice && !ambiguous) return choice;

    if (ambiguous) {
        name_error(sources, expr->token,
                   "error: multiple public names for the default of", at);
        fputs("help: use the intended public name directly in the default\n", stderr);
    } else {
        name_error(sources, expr->token,
                   "error: no public name for the default of", at);
        fputs("help: export the callback or supply it inside a public wrapper\n", stderr);
    }
    return NULL;
}

// A type with even one private field can only be copied by its clients.
static bool open_structure(const Structure *decl) {
    for (size_t i = 0; i < decl->field_count; i++)
        if (!decl->fields[i].is_public) return false;
    return true;
}

// Trace a component back to an explicit expression when one exists. A
// computed value may have no such expression. Its saved data is authoritative.
static const Expression *element_source(const Function *scope, const Expression *expr,
                                        size_t index) {
    if (expr->kind == EXPR_TUPLE && index < expr->tuple.count)
        return &scope->expressions.nodes[expr->tuple.elements[index]];
    if (expr->kind == EXPR_STRUCT) {
        for (size_t i = 0; i < expr->argument_count; i++) {
            const Argument *arg = &expr->arguments[i];
            if (arg->parameter_index == index)
                return &scope->expressions.nodes[arg->value_index];
        }
    }
    return expr;
}

// With no stream, validate exactly the same leaves before creating either file.
static bool write_default_value(FILE *out, const Compilation *c, const Function *scope,
                                Token at, const Expression *expr, Value value,
                                const Value *components) {
    const Structure *record = structure_for(c, value.type);
    const AggregateType *shape = aggregate_for(&c->types, value.type);
    if (record && expr->is_module_constant && expr->type == value.type) {
        const ModuleConstant *constant = &c->program.constants[expr->constant_index];
        size_t impl = constant->scope.impl_id;
        if (constant->is_public && impl && (record->is_public || record->external_module.length) &&
            owner_type(c, c->program.impls[impl - 1].owner) == value.type) {
            if (out) {
                write_checked_type(out, c, value.type);
                fputc('.', out);
                write_interface_name(out, &c->sources, constant->declaration.name);
            }
            return true;
        }
    }
    if (record && !open_structure(record) &&
        !same_spelling(&c->sources, record->external_module, scope->external_module)) {
        call_error(&c->sources, expr->token, "cannot publish a private value of", record->name);
        fputs("help: use an associated public constant or provide a wrapper in the owning library\n", stderr);
        return false;
    }
    if (shape) {
        if (out) {
            if (record) {
                write_checked_type(out, c, value.type);
                fputs(shape->count ? " { " : " {", out);
            } else fputc('(', out);
        }
        for (size_t i = 0; i < shape->count; i++) {
            if (out && i) fputs(", ", out);
            if (out && record) {
                write_interface_name(out, &c->sources, record->fields[i].name);
                fputs(" = ", out);
            }
            Value item = saved_element(&c->types, components, value, shape, i);
            const Expression *part = element_source(scope, expr, i);
            if (!write_default_value(out, c, scope, at, part, item, components)) return false;
        }
        if (out) {
            if (record) fputs(shape->count ? " }" : "}", out);
            else fputs(shape->count == 1 ? ",)" : ")", out);
        }
        return true;
    }
    if (signature_for(&c->types, value.type)) {
        const Token *name = public_callback(c, at, expr, value);
        if (!name) return false;
        if (out) write_interface_name(out, &c->sources, *name);
    } else if (out) {
        write_value(out, value);
        if (is_integer(value.type)) fputs(type_names[value.type], out);
    }
    return true;
}

static bool interface_value(FILE *out, const Compilation *c, const Function *scope,
                            Token at, TypeId type, size_t index, const IrCalculation *entry) {
    const SavedValue *saved = &entry->saved;
    if (entry->state != CALC_EVALUATED || saved->value.type != type) {
        fputs("ava: unresolved interface value\n", stderr);
        return false;
    }
    return write_default_value(out, c, scope, at, &scope->expressions.nodes[index],
                               saved->value, saved->components);
}

static bool interface_default(FILE *out, const Compilation *c, const Function *decl,
                              const Parameter *p, const IrCalculation *entry) {
    return interface_value(out, c, decl, p->name, p->type_kind, p->default_index, entry);
}

static bool interface_constant(FILE *out, const Compilation *c, const IrProgram *ir,
                               size_t index) {
    const ModuleConstant *item = &c->program.constants[index];
    const Function *scope = &item->scope;
    if (out) {
        fputs("        pub const ", out);
        write_interface_name(out, &c->sources, item->declaration.name);
        fputs(": ", out);
        write_checked_type(out, c, scope->result_kind);
        fputs(" = ", out);
    }
    if (!interface_value(out, c, scope, item->declaration.name, scope->result_kind,
                         item->declaration.value_index, &ir->module_constants[index])) return false;
    if (out) fputc('\n', out);
    return true;
}

// Never distribute the defaults for a closed constructor. A whole saved
// value of that type can still appear in another declaration.
static bool interface_field(FILE *out, const Compilation *c, const IrProgram *ir,
                            const Structure *decl, size_t j, bool open) {
    const Field *field = &decl->fields[j];
    if (out) {
        fputs(field->is_public ? "        pub " : "        ", out);
        write_interface_name(out, &c->sources, field->name);
        fputs(": ", out);
        write_checked_type(out, c, field->type_kind);
    }
    if (open && field->has_default) {
        if (out) fputs(" = ", out);
        size_t i = (size_t)(decl - c->program.structures);
        if (!interface_value(out, c, &decl->defaults, field->name, field->type_kind,
                             field->default_index, &ir->field_defaults[i][j])) return false;
    }
    if (out) fputs(",\n", out);
    return true;
}

// A tuple can be hidden inside the signature of a callback.
// The exported function itself does not count as a callback.
static bool include_interface_type(Compilation *c, TypeId type);

static bool include_interface_function(Compilation *c, size_t index) {
    Function *decl = &c->program.functions[index];
    if (decl->impl_id && !is_external_ava(decl)) decl->is_ava_export = true;
    if (!include_interface_type(c, decl->result_kind)) return false;
    for (size_t j = 0; j < decl->parameter_count; j++)
        if (!include_interface_type(c, decl->parameters[j].type_kind)) return false;
    return true;
}

// A callback can lead back to its owning structure. Mark a type on discovery
// and inspect its fields and members once, in the worklist below.
static bool include_interface_type(Compilation *c, TypeId type) {
    const TypeEntry *entry = type_entry(&c->types, type);
    if (!entry) return true;
    if (entry->kind == KIND_STRUCTURE) {
        Structure *decl = &c->program.structures[entry->index];
        if (decl->type_parameter_count)
            return call_error(&c->sources, decl->name, "cannot publish generic structure", decl->name);
        c->interface_format = INTERFACE_STRUCTURES;
        if (decl->interface_name.length) return true;
        decl->interface_name = decl->name;
        return true;
    }
    const AggregateType *tuple = tuple_for(&c->types, type);
    if (tuple) {
        if (c->interface_format < INTERFACE_TUPLES) c->interface_format = INTERFACE_TUPLES;
        for (size_t i = 0; i < tuple->count; i++)
            if (!include_interface_type(c, tuple->elements[i])) return false;
        return true;
    }
    const Signature *sig = signature_for(&c->types, type);
    if (!sig) return false;
    if (c->interface_format < INTERFACE_CALLBACKS) c->interface_format = INTERFACE_CALLBACKS;
    for (size_t i = 0; i < sig->count; i++)
        if (!include_interface_type(c, sig->parameters[i])) return false;
    return include_interface_type(c, sig->result);
}

// A structure reached only through a result can still supply public methods.
// Plan their exports before choosing runtime roots and encoding symbols.
static bool plan_interface(Compilation *c) {
    const Module *root = &c->modules.items[0];
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *name = &root->names[i];
        if (!name->is_public) continue;
        if (name->kind == NAME_STRUCTURE) {
            if (!include_interface_type(c, owner_type(c, name))) return false;
        } else if (!include_interface_function(c, name->target)) return false;
    }
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < c->program.structure_count; i++) {
            Structure *decl = &c->program.structures[i];
            if (!decl->interface_name.length || decl->described) continue;
            decl->described = true;
            changed = true;
            for (size_t j = 0; j < decl->field_count; j++) {
                const Field *field = &decl->fields[j];
                if (!include_interface_type(c, field->type_kind)) return false;
            }
            if (!decl->is_public && !decl->external_module.length) continue;
            for (size_t j = 0; j < decl->members.count; j++) {
                const ModuleName *member = &decl->members.items[j];
                if (!member->is_public) continue;
                if (member->kind == NAME_CONSTANT) {
                    const ModuleConstant *item = &c->program.constants[member->target];
                    if (!include_interface_type(c, item->scope.result_kind)) return false;
                } else if (is_template(&c->program.functions[member->target])) {
                    return call_error(&c->sources, member->name, "cannot publish generic method",
                                      member->name);
                } else if (!include_interface_function(c, member->target)) return false;
            }
        }
    } while (changed);
    // Names from distinct source modules share a scope in the generated file.
    // Refuse a collision instead of printing an ambiguous signature.
    for (size_t i = 0; i < c->program.structure_count; i++) {
        const Structure *a = &c->program.structures[i];
        if (!a->described || a->published) continue;
        const ModuleName *other = find_module_name(&c->sources, root, a->interface_name);
        if (other && other->is_public) {
            call_error(&c->sources, a->name, "interface type conflicts with public name",
                       a->interface_name);
            name_location(&c->sources, other->site, "note: public name introduced here\n");
            return false;
        }
        for (size_t j = 0; j < i; j++) {
            const Structure *b = &c->program.structures[j];
            if (!b->described || !same_spelling(&c->sources, a->interface_name, b->interface_name))
                continue;
            call_error(&c->sources, a->name, "two types require the same interface name",
                       a->interface_name);
            name_location(&c->sources, b->name, "note: other type declared here\n");
            return false;
        }
    }
    return true;
}

// Validation still waits for the actual saved values, before creating files.
static bool check_published_function(const Compilation *c, const IrProgram *ir, size_t index) {
    const Function *fn = &c->program.functions[index];
    for (size_t j = 0; j < fn->parameter_count; j++) {
        const Parameter *p = &fn->parameters[j];
        if (p->has_default &&
            !interface_default(NULL, c, fn, p, &ir->functions[index].defaults[j])) return false;
    }
    return true;
}

static bool prepare_interface(const Compilation *c, const IrProgram *ir) {
    const Module *root = &c->modules.items[0];
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *name = &root->names[i];
        if (name->is_public && name->kind == NAME_FUNCTION &&
            !check_published_function(c, ir, name->target)) return false;
    }
    for (size_t i = 0; i < c->program.structure_count; i++) {
        const Structure *decl = &c->program.structures[i];
        if (!decl->described) continue;
        bool open = decl->is_public && open_structure(decl);
        for (size_t j = 0; j < decl->field_count; j++)
            if (!interface_field(NULL, c, ir, decl, j, open)) return false;
        if (!decl->is_public && !decl->external_module.length) continue;
        for (size_t j = 0; j < decl->members.count; j++) {
            const ModuleName *member = &decl->members.items[j];
            if (!member->is_public) continue;
            if (member->kind == NAME_CONSTANT) {
                if (!interface_constant(NULL, c, ir, member->target)) return false;
            } else if (!check_published_function(c, ir, member->target)) return false;
        }
    }
    return true;
}

// Both parameter lists use the same indices as the evaluation IR.
static bool write_interface_parameters(FILE *out, const Compilation *c,
                                       const Function *decl, const IrFunction *fn,
                                       size_t first, size_t end) {
    fputc('(', out);
    for (size_t i = first; i < end; i++) {
        const Parameter *p = &fn->parameters[i];
        if (i != first) fputs(", ", out);
        write_interface_name(out, &c->sources, p->name);
        fputs(": ", out);
        write_checked_type(out, c, p->type_kind);
        if (!p->has_default) continue;

        fputs(" = ", out);
        if (!interface_default(out, c, decl, p, &fn->defaults[i])) return false;
    }
    fputc(')', out);
    return true;
}

static bool write_interface_signature(FILE *out, const Compilation *c,
                                      const Function *decl, const IrFunction *fn) {
    size_t split = decl->ordinary_parameter_count;
    if (!write_interface_parameters(out, c, decl, fn, 0, split)) return false;
    fputs(" -> ", out);
    write_result_type(out, c, decl->result_kind, split < decl->parameter_count);
    if (split < decl->parameter_count) {
        fputs(" with ", out);
        if (!write_interface_parameters(out, c, decl, fn, split, decl->parameter_count))
            return false;
    }
    fputc('\n', out);
    return true;
}

// Borrow a module name from --module or from a quoted declaration.
typedef struct {
    const unsigned char *bytes;
    size_t length;
} InterfaceModule;

static InterfaceModule interface_provider(const Compilation *c, const Function *fn) {
    if (is_external_ava(fn)) {
        Token name = fn->external_module;
        const Source *source = &c->sources.items[name.source_id];
        return (InterfaceModule){source->bytes + name.start + 1, name.length - 2};
    }
    return (InterfaceModule){(const unsigned char *)c->library_module,
                             strlen(c->library_module)};
}

static bool same_provider(InterfaceModule a, InterfaceModule b) {
    return a.length == b.length && memcmp(a.bytes, b.bytes, a.length) == 0;
}

static bool write_interface_member(FILE *out, const Compilation *c,
                                   const IrProgram *evaluation, const ModuleName *entry) {
    const Function *decl = &c->program.functions[entry->target];
    const IrFunction *fn = &evaluation->functions[entry->target];
    const Sources *sources = &c->sources;

    if (decl->impl_id) fputs("    ", out);
    fputs(decl->is_unsafe ? "    pub unsafe fn " : "    pub fn ", out);
    if (is_external_ava(decl) &&
        !same_spelling(sources, decl->external_name, entry->name)) {
        write_interface_name(out, sources, decl->external_name);
        fputs(" as ", out);
    }
    write_interface_name(out, sources, entry->name);
    return write_interface_signature(out, c, decl, fn);
}

static bool write_interface_structure(FILE *out, const Compilation *c,
                                      const IrProgram *ir, const Structure *decl) {
    const Sources *src = &c->sources;
    Token local = decl->interface_name;
    Token canonical = decl->external_module.length ? decl->external_name : local;
    fputs(decl->published ? "    pub struct " : "    struct ", out);
    write_interface_name(out, src, canonical);
    bool alias = !same_spelling(src, canonical, local);
    if (alias) {
        fputs(" as ", out);
        write_interface_name(out, src, local);
    }
    const Module *root = &c->modules.items[0];
    for (size_t i = 0; i < root->name_count; i++) {
        const ModuleName *n = &root->names[i];
        if (!n->is_public || n->kind != NAME_STRUCTURE || owner_type(c, n) != decl->id ||
            same_spelling(src, n->name, local)) continue;
        if (!alias) {
            fputs(" as ", out);
            write_interface_name(out, src, local);
            alias = true;
        }
        fputs(", ", out);
        write_interface_name(out, src, n->name);
    }
    fputs(" {\n", out);
    bool open = decl->is_public && open_structure(decl);
    for (size_t i = 0; i < decl->field_count; i++)
        if (!interface_field(out, c, ir, decl, i, open)) return false;
    fputs("    }\n", out);
    if (!decl->is_public && !decl->external_module.length) return true;
    bool opened = false;
    for (size_t i = 0; i < decl->members.count; i++) {
        const ModuleName *m = &decl->members.items[i];
        if (!m->is_public) continue;
        if (!opened) {
            fputs("    impl ", out);
            write_interface_name(out, src, local);
            fputs(" {\n", out);
            opened = true;
        }
        if (m->kind == NAME_CONSTANT) {
            if (!interface_constant(out, c, ir, m->target)) return false;
        } else if (!write_interface_member(out, c, ir, m)) return false;
    }
    if (opened) fputs("    }\n", out);
    return true;
}

// Visit the collected structures first, followed by the public functions.
// Zero length skips internal declarations, including aliases already emitted.
static InterfaceModule provider_at(const Compilation *c, size_t index) {
    if (index < c->program.structure_count) {
        const Structure *decl = &c->program.structures[index];
        if (!decl->described) return (InterfaceModule){0};
        Token token = decl->external_module;
        if (token.length)
            return (InterfaceModule){c->sources.items[token.source_id].bytes + token.start + 1,
                                     token.length - 2};
        return (InterfaceModule){(const unsigned char *)c->library_module, strlen(c->library_module)};
    }
    const ModuleName *n = &c->modules.items[0].names[index - c->program.structure_count];
    if (!n->is_public || n->kind != NAME_FUNCTION) return (InterfaceModule){0};
    return interface_provider(c, &c->program.functions[n->target]);
}

static bool write_interface(FILE *out, const Compilation *c,
                            const IrProgram *evaluation) {
    const Module *root = &c->modules.items[0];
    size_t structures = c->program.structure_count;
    size_t count = structures + root->name_count;
    bool first = true;

    fprintf(out, "%s%s\n", interface_prefixes[c->interface_format], c->target->name);
    for (size_t i = 0; i < count; i++) {
        InterfaceModule provider = provider_at(c, i);
        if (!provider.length) continue;
        bool seen = false;
        for (size_t j = 0; j < i; j++) {
            if (same_provider(provider, provider_at(c, j))) {
                seen = true;
                break;
            }
        }
        if (seen) continue;

        if (!first) fputc('\n', out);
        first = false;
        fputs("unsafe extern \"ava\" module \"", out);
        fwrite(provider.bytes, 1, provider.length, out);
        fputs("\" {\n", out);
        for (size_t j = i; j < count; j++) {
            if (!same_provider(provider, provider_at(c, j))) continue;
            if (j < structures) {
                if (!write_interface_structure(out, c, evaluation, &c->program.structures[j]))
                    return false;
            } else if (!write_interface_member(out, c, evaluation, &root->names[j - structures]))
                return false;
        }
        fputs("}\n", out);
    }
    if (fflush(out) == EOF || ferror(out)) {
        fputs("ava: could not finish writing interface\n", stderr);
        return false;
    }
    return true;
}

// A named Ava library produces two sibling files. Never replace either one.
static char *interface_path(const char *object) {
    size_t n = strlen(object);
    if (n >= 2 && string_equals(object + n - 2, ".o")) n -= 2;
    if (n > SIZE_MAX - sizeof ".ava") {
        fputs("interface path too long\n", stderr);
        return NULL;
    }
    char *path = malloc(n + sizeof ".ava");
    if (!path) {
        perror("malloc");
        return NULL;
    }
    memcpy(path, object, n);
    memcpy(path + n, ".ava", sizeof ".ava");
    return path;
}

static bool output_available(const char *path) {
    struct stat info;
    if (lstat(path, &info) == 0) {
        fprintf(stderr, "ava: refusing to overwrite '%s'\n", path);
        return false;
    }
    if (errno == ENOENT) return true;
    perror(path);
    return false;
}

// Keep temporary files on the same filesystem and out of folder imports.
static FILE *open_staged(const char *path, char **temporary) {
    const char *slash = strrchr(path, '/');
    size_t dir = slash ? (size_t)(slash + 1 - path) : 0;
    static const char pattern[] = ".ava-XXXXXX";
    if (dir > SIZE_MAX - sizeof pattern) {
        fputs("temporary path too long\n", stderr);
        return NULL;
    }
    char *name = malloc(dir + sizeof pattern);
    if (!name) {
        perror("malloc");
        return NULL;
    }
    memcpy(name, path, dir);
    memcpy(name + dir, pattern, sizeof pattern);
    int fd = mkstemp(name);
    if (fd < 0) {
        perror(path);
        free(name);
        return NULL;
    }
    *temporary = name;
    FILE *out = fdopen(fd, "wb");
    if (!out) {
        perror(path);
        close(fd);
    }
    return out;
}

static bool discard_staged(char *name) {
    if (!name) return true;
    bool ok = unlink(name) == 0;
    if (!ok) perror(name);
    free(name);
    return ok;
}

// Only undo a publication if the name still refers to our staged object.
static void undo_object(const char *temporary, const char *object) {
    struct stat original, current;
    if (lstat(object, &current) != 0) {
        if (errno != ENOENT) perror(object);
        return;
    }
    if (lstat(temporary, &original) != 0 ||
        current.st_dev != original.st_dev || current.st_ino != original.st_ino) {
        fprintf(stderr, "ava: cannot safely remove '%s'\n", object);
        return;
    }
    if (unlink(object) != 0) perror(object);
}

static bool write_library(const Compilation *c, const IrProgram *evaluation,
                          const char *object, const ByteBuffer *image) {
    char *interface = interface_path(object);
    if (!interface) return false;
    char *code = NULL;
    char *text = NULL;
    bool ok = false;
    if (!output_available(object) || !output_available(interface)) goto done;

    FILE *out = open_staged(object, &code);
    if (!out) goto done;
    size_t written = fwrite(image->bytes, 1, image->count, out);
    if (fclose(out) != 0 || written != image->count) {
        fprintf(stderr, "ava: could not finish writing '%s'\n", object);
        goto done;
    }

    out = open_staged(interface, &text);
    if (!out) goto done;
    bool complete = write_interface(out, c, evaluation);
    if (fclose(out) != 0 || !complete) {
        fprintf(stderr, "ava: could not finish writing '%s'\n", interface);
        goto done;
    }

    // Another build may have created a file since the initial checks.
    if (link(code, object) != 0) {
        perror(object);
        goto done;
    }
    if (link(text, interface) != 0) {
        perror(interface);
        undo_object(code, object);
        goto done;
    }
    ok = true;

done:
    if (!discard_staged(text)) ok = false;
    if (!discard_staged(code)) ok = false;
    free(interface);
    return ok;
}

// Compiler driver ============================================================
//
// The command selects how far to follow the pipeline. Linking a saved
// object bypasses the source language entirely.

typedef enum {
    SHOW_MODULES,
    SHOW_SYNTAX,
    SHOW_AST,
    SHOW_SIGNATURES,
    SHOW_NAMES,
    SHOW_CALLS,
    SHOW_LINK_NAMES,
    SHOW_INTERFACE,
    SHOW_TYPED,
    SHOW_LAYOUT,
    CHECK_PROGRAM,
    SHOW_EVAL_IR,
    SHOW_IR,
    SHOW_TARGET_IR,
    SHOW_MIR,
    SHOW_ASM,
    SHOW_BYTES,
    EMIT_BIN,
    EMIT_OBJ,
    BUILD_PROGRAM,
    RUN_PROGRAM
} ParsedAction;

static bool needs_bytes(ParsedAction action) {
    return action == SHOW_BYTES || action == EMIT_BIN ||
           action == EMIT_OBJ || action == BUILD_PROGRAM;
}

static bool needs_machine(ParsedAction action) {
    return action == SHOW_MIR || action == SHOW_ASM || needs_bytes(action);
}

static bool output_bytes(const Compilation *c, const IrProgram *evaluation,
                         const MachineProgram *program, ParsedAction action,
                         const char *output_path) {
    if (action == EMIT_BIN) {
        for (size_t i = program->startup_end; i < program->count; i++) {
            if (!needs_external_symbol(program, i)) continue;
            Token at = program->instructions[i].token;
            const Source *source = &program->sources->items[at.source_id];
            const char *message = program->instructions[i].opcode == X64_GOT_LOAD
                ? "cannot emit a flat binary with an unresolved external function address"
                : "cannot emit a flat binary with an unresolved external call";
            return declaration_error(source, at, message);
        }
    }
    EncodedProgram result = {0};
    ByteBuffer image = {0};
    bool ok = encode_program(program, &result);

    if (ok) {
        if (action == EMIT_OBJ || action == BUILD_PROGRAM) {
            ok = make_elf_object(program, &result, &image);
        } else {
            // In a flat image the messages follow the code, so we can patch
            // their references now. An ELF object leaves this to the linker.
            ok = make_flat_image(&result, &image);
        }
    }

    if (ok && action == SHOW_BYTES) {
        print_listing(program, &result, &image);
        if (fflush(stdout) == EOF || ferror(stdout)) {
            fputs("could not finish writing listing\n", stderr);
            ok = false;
        }
    } else if (ok && action == BUILD_PROGRAM) {
        // Borrow the object bytes for the link. Free the image after linking.
        Source object = {
            .path = program->sources->items[program->root->source_id].path,
            .bytes = image.bytes,
            .length = image.count
        };
        ok = link_files(&object, c->objects.paths, c->objects.count, output_path);
    } else if (ok && action == EMIT_OBJ && c->library_module) {
        ok = write_library(c, evaluation, output_path, &image);
    } else if (ok) {
        ok = write_binary(output_path, &image);
    }

    free(image.bytes);
    free_encoded(&result);
    return ok;
}

static bool prepare_signatures(const Program *program, IrProgram *ir) {
    ir->functions = calloc(program->count ? program->count : 1, sizeof *ir->functions);
    if (!ir->functions) {
        perror("calloc");
        return false;
    }
    ir->function_count = program->count;
    ir->main_index = program->main_index;

    // Preserve the function indices established by the checker.
    for (size_t i = 0; i < ir->function_count; i++) {
        const Function *function = &program->functions[i];
        IrFunction *target = &ir->functions[i];
        target->owner = ir;
        if (is_template(function)) continue; // Preserve the index, omit the template.
        target->signature_id = function->signature_id;
        target->name = function->name;
        target->associated_owner = owner_name(program, function);
        if (is_external_ava(function)) target->external_ava = function;
        target->implementation = function->implementation;
        target->abi = function->abi;
        target->is_c_export = function->is_c_export;
        target->is_ava_export = function->is_ava_export;
        target->intrinsic_kind = function->intrinsic_kind;
        target->parameters = call_header(function)->parameters;
        target->parameter_count = function->parameter_count;
        target->result_kind = function->result_kind;

        if (body_plan(target) == BODY_INVALID) {
            fprintf(stderr, "IR error: invalid implementation for function %zu\n", i);
            return false;
        }
    }

    return true;
}

static bool prepare_defaults(const Source *source, const Function *function, IrFunction *body) {
    size_t count = body->parameter_count;
    for (size_t i = 0; i < count; i++) {
        const Parameter *parameter = &body->parameters[i];
        if (!parameter->has_default) continue;

        // Either parameter list can contain a default. Allocate on the first one.
        if (!body->defaults) {
            body->defaults = calloc(count, sizeof *body->defaults);
            if (!body->defaults) {
                perror("calloc");
                return false;
            }
        }

        IrFunction *calculation = &body->defaults[i].calculation;
        calculation->owner = body->owner;
        calculation->name = body->name;
        calculation->associated_owner = body->associated_owner;
        calculation->default_name = &parameter->name;
        calculation->default_index = parameter->default_index;
        calculation->result_kind = parameter->type_kind;
        if (!lower_function(source, function, LOWER_DEFAULT, NULL, NULL, calculation) ||
            !verify_ir(calculation, IR_UNRESOLVED)) return false;
    }
    return true;
}

// Reserve every entry before lowering any body. A later declaration may
// already be the target of a reference in an earlier one.
static bool prepare_module_constants(const Program *program, IrProgram *ir) {
    size_t count = program->constant_count;
    if (count == 0) return true;

    ir->module_constants = calloc(count, sizeof *ir->module_constants);
    if (!ir->module_constants) {
        perror("calloc");
        return false;
    }
    ir->module_constant_count = count;
    for (size_t i = 0; i < count; i++) {
        const ModuleConstant *constant = &program->constants[i];
        if (is_template(&constant->scope)) continue;
        IrFunction *body = &ir->module_constants[i].calculation;
        body->owner = ir;
        body->name = constant->declaration.name;
        body->associated_owner = owner_name(program, &constant->scope);
        body->module_constant = &constant->declaration;
        body->result_kind = constant->scope.result_kind;
    }
    return true;
}

// Register every default before verifying any expression. A field may
// request a later default, including one in a different structure.
static bool prepare_field_defaults(const Program *program, IrProgram *ir) {
    size_t count = default_rows(ir->types);
    if (!count) return true;
    ir->field_defaults = calloc(count, sizeof *ir->field_defaults);
    if (!ir->field_defaults) {
        perror("calloc");
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        const TypeEntry *owner = default_owner(ir->types, i);
        const Structure *decl = &program->structures[owner ? owner->index : i];
        if (!owner && decl->type_parameter_count) continue;
        for (size_t j = 0; j < decl->field_count; j++) {
            const Field *field = &decl->fields[j];
            if (!field->has_default) continue;
            if (!ir->field_defaults[i]) {
                ir->field_defaults[i] = calloc(decl->field_count, sizeof(IrCalculation));
                if (!ir->field_defaults[i]) {
                    perror("calloc");
                    return false;
                }
            }
            IrFunction *body = &ir->field_defaults[i][j].calculation;
            body->owner = ir;
            body->name = decl->name;
            body->default_name = &field->name;
            body->default_index = field->default_index;
            body->field_default = true;
            body->result_kind = default_shape(ir->types, i)->elements[j];
        }
    }
    for (size_t i = 0; i < count; i++) {
        IrCalculation *row = ir->field_defaults[i];
        if (!row) continue;
        const TypeEntry *owner = default_owner(ir->types, i);
        const Structure *decl = &program->structures[owner ? owner->index : i];
        if (!owner && decl->type_parameter_count) continue;
        const Source *source = &ir->sources->items[decl->name.source_id];
        for (size_t j = 0; j < decl->field_count; j++) {
            IrFunction *body = &row[j].calculation;
            if (!body->field_default) continue;
            const Function *scope = owner ? owner->defaults : &decl->defaults;
            if (!lower_function(source, scope, LOWER_DEFAULT, NULL, NULL, body) ||
                !verify_ir(body, IR_UNRESOLVED)) return false;
        }
    }
    return true;
}

// Prepare all signatures before lowering any body. A raw system call
// belongs to its caller and has no function body of its own.
static bool prepare_evaluation(const Sources *sources, const Program *program, IrProgram *ir) {
    if (!prepare_signatures(program, ir)) return false;
    if (!prepare_module_constants(program, ir)) return false;
    if (!prepare_field_defaults(program, ir)) return false;
    for (size_t i = 0; i < ir->function_count; i++) {
        IrFunction *body = &ir->functions[i];
        const Function *function = &program->functions[i];
        if (is_template(function)) continue;
        const Source *source = &sources->items[function->name.source_id];
        if (body_plan(body) == BODY_LOCAL) {
            if (!lower_function(source, function, LOWER_EVALUATION, NULL, NULL, body) ||
                !verify_ir(body, IR_UNRESOLVED)) return false;
        }
        const Function *header = call_header(function);
        if (!prepare_defaults(&sources->items[header->name.source_id], header, body)) return false;
    }
    for (size_t i = 0; i < ir->module_constant_count; i++) {
        const Function *scope = &program->constants[i].scope;
        if (is_template(scope)) continue;
        IrFunction *body = &ir->module_constants[i].calculation;
        const Source *source = &sources->items[body->name.source_id];
        if (!lower_function(source, scope, LOWER_MODULE_CONSTANT, NULL, NULL, body) ||
            !verify_ir(body, IR_UNRESOLVED)) return false;
    }
    return true;
}

static bool prepare_runtime_body(const Sources *sources, const Function *function,
                                 const IrProgram *evaluation, IrFunction *body) {
    const Source *source = &sources->items[function->name.source_id];
    size_t count = function->bindings.initialiser_count;
    if (count > 0) {
        body->constants = calloc(count, sizeof *body->constants);
        if (!body->constants) {
            perror("calloc");
            return false;
        }
        body->constant_count = count;
    }
    return evaluate_constants(sources, function, evaluation, body->constants)
        && lower_function(source, function, LOWER_RUNTIME, evaluation, body->constants, body)
        && verify_ir(body, IR_RESOLVED);
}

typedef struct {
    size_t index;
    Token site;
    bool from_reference;
} RuntimeRequest;

static bool can_use_x64_popcnt(const Compilation *compilation,
                               const Function *callee) {
    if (callee->intrinsic_kind != INTRINSIC_POP_COUNT) return false;
    if (!string_equals(compilation->target->arch, "x86_64")) return false;
    if (!feature_enabled(compilation, FEATURE_POPCNT)) return false;

    unsigned width = value_width(callee->result_kind);
    return width == 8 || width == 16 || width == 32 || width == 64;
}

static bool specialise_calls(const Compilation *compilation, IrFunction *body) {
    // The resolved body has already passed call and operand verification.
    for (size_t pc = 0; pc < body->count; pc++) {
        IrInstruction *op = &body->instructions[pc];
        if (op->opcode != IR_CALL) continue;

        const Function *callee = &compilation->program.functions[op->function_index];
        if (!can_use_x64_popcnt(compilation, callee)) continue;

        IrInstruction replacement = {
            .opcode = IR_POP_COUNT,
            .type = op->type,
            .result = op->result,
            .operand = op->arguments[0].index,
            .token = op->token
        };
        free(op->arguments);
        *op = replacement;
    }
    return verify_ir(body, IR_TARGET);
}

static bool is_runtime_root(const IrProgram *ir, size_t index) {
    const IrFunction *fn = &ir->functions[index];
    return index == ir->main_index || fn->is_c_export || fn->is_ava_export;
}

// Only these two instructions name a specific function in runtime IR.
static bool names_function(IrOpcode op) {
    return op == IR_CALL || op == IR_FUNCTION_REF;
}

// A reference may precede its target. Check bodies after the queue drains.
static bool verify_runtime_bodies(const IrProgram *ir) {
    if (ir->main_index != NO_MAIN && ir->main_index >= ir->function_count) {
        fputs("IR error: invalid main index\n", stderr);
        return false;
    }

    for (size_t i = 0; i < ir->function_count; i++) {
        const IrFunction *caller = &ir->functions[i];
        if (is_runtime_root(ir, i) && caller->count == 0) {
            fputs("IR error: missing runtime body for '", stderr);
            write_diagnostic_name(ir->sources, caller->name);
            fputs("'\n", stderr);
            return false;
        }
        if (caller->count == 0) continue;
        if (body_plan(caller) != BODY_LOCAL) {
            fprintf(stderr, "IR error: unexpected runtime body for function %zu\n", i);
            return false;
        }

        for (size_t pc = 0; pc < caller->count; pc++) {
            const IrInstruction *op = &caller->instructions[pc];
            if (!names_function(op->opcode)) continue;

            // The instruction verifier has checked the index and signature.
            const IrFunction *callee = &ir->functions[op->function_index];
            if (body_plan(callee) == BODY_EXTERNAL) continue;
            if (callee->count == 0) {
                const char *kind = op->opcode == IR_CALL ? "call" : "reference";
                fprintf(stderr, "IR error: %s in function %zu at instruction %zu "
                        "requires a runtime body for '", kind, i, pc);
                write_diagnostic_name(ir->sources, callee->name);
                fputs("'\n", stderr);
                return false;
            }
        }
    }
    return true;
}

static bool prepare_runtime(const Compilation *compilation,
                            const IrProgram *evaluation, IrProgram *ir,
                            bool specialise) {
    const Sources *sources = &compilation->sources;
    const Program *program = &compilation->program;
    if (!prepare_signatures(program, ir)) return false;
    if (!ir->function_count) return ir->main_index == NO_MAIN;
    RuntimeRequest *queue = calloc(ir->function_count, sizeof *queue);
    bool *queued = calloc(ir->function_count, sizeof *queued);
    if (!queue || !queued) {
        perror("calloc");
        free(queue);
        free(queued);
        return false;
    }

    // Seed every root before following any calls. Each index enters once.
    size_t count = 0;
    for (size_t i = 0; i < ir->function_count; i++) {
        if (!is_runtime_root(ir, i)) continue;
        queued[i] = true;
        queue[count++] = (RuntimeRequest){.index = i};
    }
    bool ok = true;
    for (size_t next = 0; next < count; next++) {
        size_t index = queue[next].index;
        const Function *function = &program->functions[index];
        IrFunction *body = &ir->functions[index];
        if (!prepare_runtime_body(sources, function, evaluation, body)) {
            if (!is_runtime_root(ir, index)) {
                Token at = queue[next].site;
                const Source *source = &sources->items[at.source_id];
                Token name = function->name;
                const char *kind = queue[next].from_reference ? "reference" : "call";
                fprintf(stderr, "%s:%zu:%zu: note: runtime %s to '",
                        source->path, at.line, at.column, kind);
                write_diagnostic_name(sources, name);
                fputs("' requires this body\n", stderr);
            }
            ok = false;
            break;
        }

        if (specialise && !specialise_calls(compilation, body)) {
            ok = false;
            break;
        }

        // Calls already executed in a const are absent from the runtime instructions.
        for (size_t pc = 0; pc < body->count; pc++) {
            const IrInstruction *op = &body->instructions[pc];
            if (!names_function(op->opcode) || queued[op->function_index]) continue;
            if (body_plan(&ir->functions[op->function_index]) != BODY_LOCAL) continue;
            queued[op->function_index] = true;
            queue[count++] = (RuntimeRequest){
                .index = op->function_index,
                .site = op->token,
                .from_reference = op->opcode == IR_FUNCTION_REF
            };
        }
    }
    free(queue);
    free(queued);
    return ok && verify_runtime_bodies(ir);
}

static bool process_ir(const Compilation *compilation, const IrProgram *ir,
                       const IrProgram *evaluation,
                       ParsedAction action, const char *output_path) {
    const Sources *sources = &compilation->sources;
    if (action == SHOW_IR || action == SHOW_EVAL_IR || action == SHOW_TARGET_IR) {
        bool first = true;
        for (size_t i = 0; i < ir->function_count; i++) {
            const IrFunction *body = &ir->functions[i];
            bool declaration = action == SHOW_EVAL_IR && body->implementation == IMPL_EXTERNAL;
            if (!declaration && body->count == 0) continue;
            if (!first) putchar('\n');
            print_ir(compilation, i, body);
            if (!body->defaults) continue;
            for (size_t j = 0; j < body->parameter_count; j++) {
                if (!body->parameters[j].has_default) continue;
                putchar('\n');
                print_ir(compilation, i, &body->defaults[j].calculation);
            }
            first = false;
        }
        for (size_t i = 0; i < ir->module_constant_count; i++) {
            if (!ir->module_constants[i].calculation.module_constant) continue;
            if (!first) putchar('\n');
            print_ir(compilation, i, &ir->module_constants[i].calculation);
            first = false;
        }
        if (ir->field_defaults) {
            for (size_t i = 0; i < default_rows(ir->types); i++) {
                const IrCalculation *row = ir->field_defaults[i];
                if (!row) continue;
                for (size_t j = 0; j < default_shape(ir->types, i)->count; j++) {
                    if (!row[j].calculation.field_default) continue;
                    if (!first) putchar('\n');
                    print_ir(compilation, i, &row[j].calculation);
                    first = false;
                }
            }
        }
        return true;
    }

    if (action == RUN_PROGRAM) {
        const IrFunction *entry = &ir->functions[ir->main_index];
        SavedValue result = {0};
        if (!execute_program(sources, entry, &result)) return false;
        print_value(result.value);
        free(result.components);
        putchar('\n');
        return true;
    }

    if (needs_machine(action)) {
        const Module *root = &compilation->modules.items[0];
        MachineProgram machine = {.sources = sources, .types = ir->types, .root = root,
                                  .declarations = &compilation->program};
        bool ok = select_machine(ir, &machine) && verify_machine(compilation, &machine, ir);
        if (ok && needs_bytes(action)) {
            ok = output_bytes(compilation, evaluation, &machine, action, output_path);
        } else if (ok) {
            MachineView view = action == SHOW_MIR ? MACHINE_IR : MACHINE_ASSEMBLY;
            ok = print_machine(&machine, view);
        }
        free_machine(&machine);
        return ok;
    }
    return false;
}

// Compare the saved scalar leaves. Distinct function indices can denote
// the same external symbol when two independently generated files meet.
static bool same_saved_value(const Compilation *c, const SavedValue *a, const SavedValue *b) {
    if (a->value.type != b->value.type) return false;
    const AggregateType *shape = aggregate_for(&c->types, a->value.type);
    size_t count = shape ? shape->component_count : 1;
    for (size_t i = 0; i < count; i++) {
        Value x = shape ? a->components[i] : a->value;
        Value y = shape ? b->components[i] : b->value;
        if (x.type != y.type) return false;
        if (x.bits == y.bits) continue;
        if (!signature_for(&c->types, x.type)) return false;
        const Function *f = &c->program.functions[x.bits], *g = &c->program.functions[y.bits];
        if (!is_external_ava(f) || !is_external_ava(g) ||
            !same_spelling(&c->sources, f->external_module, g->external_module) ||
            !same_spelling(&c->sources, f->external_name, g->external_name)) return false;
        if (!!f->impl_id != !!g->impl_id) return false;
        if (f->impl_id && owner_type(c, c->program.impls[f->impl_id - 1].owner) !=
                          owner_type(c, c->program.impls[g->impl_id - 1].owner)) return false;
    }
    return true;
}

static bool check_interface_copies(const Compilation *c, const IrProgram *ir) {
    for (size_t i = 0; i < c->program.structure_count; i++) {
        const Structure *b = &c->program.structures[i];
        size_t first = type_entry(&c->types, b->id)->index;
        if (i == first) continue;
        const Structure *a = &c->program.structures[first];
        for (size_t j = 0; j < b->field_count; j++) {
            if (!b->fields[j].has_default) continue;
            if (same_saved_value(c, &ir->field_defaults[first][j].saved,
                                  &ir->field_defaults[i][j].saved)) continue;
            call_error(&c->sources, b->fields[j].name, "conflicting field default", b->fields[j].name);
            name_location(&c->sources, a->fields[j].name, "note: previous default here\n");
            return false;
        }
        for (size_t j = 0; j < b->members.count; j++) {
            const ModuleName *y = &b->members.items[j];
            if (y->kind != NAME_CONSTANT) continue;
            const ModuleName *x = associated_name(&c->sources, &a->members, y->name);
            if (!x || same_saved_value(c, &ir->module_constants[x->target].saved,
                                        &ir->module_constants[y->target].saved)) continue;
            call_error(&c->sources, y->name, "conflicting associated constant", y->name);
            name_location(&c->sources, x->name, "note: previous value here\n");
            return false;
        }
    }
    return true;
}

static bool process_bodies(Compilation *compilation, ParsedAction action,
                           const char *output_path) {
    const Sources *sources = &compilation->sources;
    Program *program = &compilation->program;
    IrProgram evaluation = {.sources = sources, .types = &compilation->types};
    IrProgram runtime = {.sources = sources, .types = &compilation->types};
    bool ok = prepare_evaluation(sources, program, &evaluation);
    if (ok && action == SHOW_EVAL_IR) {
        ok = process_ir(compilation, &evaluation, NULL, action, output_path);
    } else if (ok) {
        bool specialise = action == SHOW_TARGET_IR || needs_machine(action);
        ok = evaluate_required(sources, &evaluation) && check_interface_copies(compilation, &evaluation);
        if (ok && compilation->library_module &&
            (action == CHECK_PROGRAM || action == SHOW_INTERFACE || action == EMIT_OBJ)) {
            ok = prepare_interface(compilation, &evaluation);
        }
        if (ok) ok = prepare_runtime(compilation, &evaluation, &runtime, specialise);
        if (ok && action == CHECK_PROGRAM) {
            puts("check ok");
        } else if (ok && action == SHOW_INTERFACE) {
            ok = write_interface(stdout, compilation, &evaluation);
        } else if (ok && action == SHOW_TYPED) {
            for (size_t i = 0; i < program->structure_count; i++)
                print_structure(compilation, &program->structures[i],
                                evaluation.field_defaults ? evaluation.field_defaults[i] : NULL, true);
            for (size_t i = 0; i < program->constant_count; i++) {
                const ModuleConstant *constant = &program->constants[i];
                if (!constant->scope.impl_id || is_template(&constant->scope)) continue;
                const SavedValue *saved = &evaluation.module_constants[i].saved;
                fputs(constant->is_public ? "pub const " : "const ", stdout);
                print_owner(compilation, &constant->scope);
                Token name = constant->declaration.name;
                print_spelling(&sources->items[name.source_id], name);
                fputs(" = ", stdout);
                print_checked_value(compilation, saved->value, saved->components);
                putchar('\n');
            }
            print_function_trees(compilation, true, &evaluation, &runtime);
        } else if (ok) {
            ok = process_ir(compilation, &runtime, &evaluation, action, output_path);
        }
    }
    free_ir_program(&runtime);
    free_ir_program(&evaluation);
    return ok;
}

static int process_program(Compilation *compilation, ParsedAction action,
                           const char *output_path) {
    const Sources *sources = &compilation->sources;
    const Modules *modules = &compilation->modules;
    Program *program = &compilation->program;
    // Keep function indices in discovery order. Export binding will use
    // the separate dependency-first completion order.
    for (size_t i = 0; i < modules->count; i++) {
        if (modules->items[i].kind == MODULE_FOLDER) continue;
        if (!parse_declarations(compilation, i)) return 1;
    }

    bool ok = true;
    if (action == SHOW_SYNTAX) {
        puts("syntax ok");
    } else if (action == SHOW_AST) {
        for (size_t i = 0; i < program->structure_count; i++)
            print_structure(compilation, &program->structures[i], NULL, false);
        print_function_trees(compilation, false, NULL, NULL);
        for (size_t i = 0; i < program->constant_count; i++) {
            const ModuleConstant *constant = &program->constants[i];
            const Statement *decl = &constant->declaration;
            TreePrinter printer = {
                .source = &sources->items[decl->name.source_id],
                .program = program,
                .function = &constant->scope
            };
            if (constant->scope.impl_id) {
                const ImplBlock *block = &program->impls[constant->scope.impl_id - 1];
                print_named_type(printer.source, &program->types, 0, "impl", block->target);
            }
            if (constant->is_public) fputs("pub ", stdout);
            print_statement(&printer, decl, 0);
        }
    } else {
        if (!reserve_structures(compilation)) return 1;
        if (!collect_trait_roles(compilation)) return 1;
        if (!bind_module_names(compilation)) return 1;
        if (!bind_impls(compilation)) return 1;
        if (!resolve_structures(compilation)) return 1;
        if (!bind_members(compilation) || !check_overlap(compilation) ||
            !check_field_bounds(compilation)) return 1;
        if (!collect_requirements(compilation)) return 1;
        if (!check_equal_requirement(compilation)) return 1;
        if (!collect_signatures(compilation) || !check_external_members(compilation)) return 1;
        if (!generate_equal_methods(compilation)) return 1;
        if (!check_implementations(compilation)) return 1;
        // Concrete derived bodies already exist even when never called.
        for (size_t i = 0; i < program->structure_count; i++) {
            const Structure *decl = &program->structures[i];
            if (decl->derive_impl && !decl->type_parameter_count &&
                !prepare_comparisons(compilation, decl->id)) return 1;
        }
        if (!select_entry(compilation)) return 1;
        if (!check_c_symbols(compilation)) return 1;
        if (action == SHOW_SIGNATURES) {
            print_signatures(compilation);
            return 0;
        }
        if (action == SHOW_NAMES) {
            print_module_names(compilation);
            return 0;
        }
        if (!select_c_exports(compilation)) return 1;
        if (!select_ava_exports(compilation)) return 1;
        if (!check_module_constants(compilation)) return 1;
        if (!check_public_types(compilation)) return 1;
        if (!check_field_defaults(compilation)) return 1;
        // Check the contract of every generic body, even an uncalled one.
        for (size_t i = 0; i < program->count; i++) {
            Function *fn = &program->functions[i];
            if (fn->type_parameter_count && !check_function(compilation, fn, NULL)) return 1;
        }
        for (size_t i = 0; i < program->count; i++) {
            Function *function = &program->functions[i];
            if (function->is_anonymous || function->type_parameter_count) continue;
            if (function->implementation != IMPL_SOURCE && !is_external_ava(function))
                continue;
            if (function->requirement &&
                !check_function(compilation, function->requirement, NULL)) return 1;
            if (!check_function(compilation, function, NULL)) return 1;
        }
        if (!complete_instances(compilation) || !check_field_bounds(compilation)) return 1;
        // No active checker holds a pointer into the declaration table now.
        for (size_t i = 0; i < program->pending_count; i++)
            if (!append_module_constant(program, program->pending_constants[i])) return 1;
        if (!plan_layouts(compilation)) return 1;
        if (action == SHOW_LAYOUT) {
            print_layouts(compilation);
            return 0;
        }
        if (compilation->library_module && !plan_interface(compilation)) return 1;
        if (action == SHOW_LINK_NAMES || needs_machine(action) || action == SHOW_INTERFACE) {
            if (!prepare_ava_symbols(compilation)) return 1;
        }
        if (action == SHOW_LINK_NAMES) {
            print_link_names(compilation);
        } else if (action == SHOW_CALLS) {
            print_calls(compilation);
        } else {
            ok = process_bodies(compilation, action, output_path);
        }
    }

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
        } else if (token.kind == TOKEN_STRING) {
            label = "string";
        } else if (token.kind >= TOKEN_FN && token.kind <= TOKEN_NOT) {
            label = "keyword";
        }

        printf("%zu:%zu  %s  ", token.line, token.column, label);
        fwrite(&source->bytes[token.start], 1, token.length, stdout);
        fputc('\n', stdout);
    }

    return 1;
}

static int show_source(const Source *file) {
    if (file->length == 0) return 0;

    size_t written = fwrite(file->bytes, 1, file->length, stdout);
    if (written != file->length || fflush(stdout) == EOF) {
        perror("stdout");
        return 1;
    }
    return 0;
}

static int usage(void) {
    fputs("Usage: ava check SOURCE_FILE\n"
          "       ava run SOURCE_FILE\n"
          "       ava emit {bin|obj} SOURCE_FILE OUTPUT_FILE\n"
          "       ava build SOURCE_FILE [OBJECT_FILE ...] OUTPUT_FILE\n"
          "       ava link OBJECT_FILE [OBJECT_FILE ...] OUTPUT_FILE\n"
          "       ava show {source|tokens|modules|syntax|ast|signatures|names|calls|link-names|interface|typed|layout|eval-ir|ir|target-ir|mir|asm|bytes} SOURCE_FILE\n"
          "       ava show {target|config}\n"
          "Options: --target NAME, --arch ARCH, --os OS, --cpu-features LIST\n"
          "         --no-prelude, --enable NAME, --lib-root DIR, --library NAME=PATH\n"
          "         --as-library [--module NAME] (check, show and emit obj only)\n",
          stderr);
    return 1;
}

typedef struct {
    const char *name;
    ParsedAction action;
} ParsedView;

static int process_source_file(Compilation *compilation, const char *path,
                               ParsedAction action,
                               const char *output_path) {
    int status = 1;
    if (action == SHOW_INTERFACE && !compilation->library_module) {
        fputs("ava: show interface requires --as-library --module NAME\n", stderr);
        return 1;
    }
    if (!configure_libraries(compilation)) return 1;
    if (discover_root(compilation, path, false)) {
        bool needs_core = action != SHOW_SYNTAX && action != SHOW_AST;
        // Signature inspection can still work on a stand-alone compiler.
        if (action == SHOW_SIGNATURES)
            needs_core = find_library(&compilation->libraries, "core", 4) != NULL;
        if (needs_core && !compilation->no_prelude && !discover_core(compilation)) return 1;
        if (action == SHOW_MODULES) {
            print_modules(compilation);
            status = 0;
        } else {
            status = process_program(compilation, action, output_path);
        }
    }
    return status;
}

static int show_file(Compilation *compilation, const char *view, const char *path) {
    bool source = string_equals(view, "source");
    if (source || string_equals(view, "tokens")) {
        Source file = {.path = path};
        if (read_source(&file) != 0) return 1;
        int status = source ? show_source(&file) : show_tokens(&file);
        free(file.bytes);
        return status;
    }

    static const ParsedView views[] = {
        {"modules", SHOW_MODULES},
        {"syntax", SHOW_SYNTAX},
        {"ast",    SHOW_AST},
        {"signatures", SHOW_SIGNATURES},
        {"names",  SHOW_NAMES},
        {"calls",  SHOW_CALLS},
        {"link-names", SHOW_LINK_NAMES},
        {"interface", SHOW_INTERFACE},
        {"typed",  SHOW_TYPED},
        {"layout", SHOW_LAYOUT},
        {"eval-ir", SHOW_EVAL_IR},
        {"ir",     SHOW_IR},
        {"target-ir", SHOW_TARGET_IR},
        {"mir",    SHOW_MIR},
        {"asm",    SHOW_ASM},
        {"bytes",  SHOW_BYTES}
    };

    size_t count = sizeof views / sizeof views[0];
    for (size_t i = 0; i < count; i++) {
        if (string_equals(view, views[i].name)) {
            return process_source_file(compilation, path, views[i].action, NULL);
        }
    }
    return usage();
}

// A name can be a slice of an option or, later, an Ava source token.
static size_t find_feature(const char *name, size_t length) {
    for (size_t i = 0; i < FEATURE_COUNT; i++) {
        if (strlen(feature_names[i]) == length &&
            memcmp(feature_names[i], name, length) == 0) return i;
    }
    return FEATURE_COUNT;
}

static bool read_features(Compilation *compilation, const char *item) {
    for (;;) {
        if (*item != '+' && *item != '-') {
            fputs("expected +NAME or -NAME in --cpu-features\n", stderr);
            return false;
        }
        FeatureSetting setting = *item == '+' ? FEATURE_ENABLED : FEATURE_DISABLED;
        const char *name = item + 1;
        size_t length = strcspn(name, ",");
        if (!length) {
            fputs("expected a processor feature name\n", stderr);
            return false;
        }
        size_t i = find_feature(name, length);
        if (i == FEATURE_COUNT) {
            fputs("unknown processor feature '", stderr);
            fwrite(name, 1, length, stderr);
            fputs("'\n", stderr);
            return false;
        }

        FeatureSetting previous = compilation->features[i];
        if (previous != FEATURE_DEFAULT && previous != setting) {
            fprintf(stderr, "conflicting settings for '%s'\n", feature_names[i]);
            return false;
        }
        compilation->features[i] = setting;
        if (name[length] == '\0') return true;
        item = name + length + 1;
    }
}

static void show_target(const Compilation *compilation) {
    const Target *target = compilation->target;
    printf("architecture    %s\n", target->arch);
    printf("os              %s\n", target->os);
    printf("abi             %s\n", target->abi);
    printf("object format   %s\n", target->format);
    printf("pointer width   %u\n", target->pointer_width);
    printf("endianness      %s\n", target->endianness);
    fputs("features        ", stdout);
    bool any = false;
    for (size_t i = 0; i < FEATURE_COUNT; i++) {
        if (!feature_enabled(compilation, i)) continue;
        if (any) fputs(", ", stdout);
        fputs(feature_names[i], stdout);
        any = true;
    }
    puts(any ? "" : "(none)");
}

static bool build_has(const BuildOptions *build, const char *name, size_t length) {
    for (size_t i = 0; i < build->count; i++) {
        const char *option = build->names[i];
        if (strlen(option) == length && memcmp(option, name, length) == 0) {
            return true;
        }
    }
    return false;
}

static bool enable_option(BuildOptions *build, const char *name) {
    bool valid = is_word_start(name[0]);
    for (size_t i = 1; valid && name[i]; i++) {
        valid = is_word_continue(name[i]);
    }
    size_t count = sizeof keywords / sizeof keywords[0];
    for (size_t i = 0; valid && i < count; i++) {
        if (string_equals(name, keywords[i].spelling)) valid = false;
    }
    if (!valid) {
        fprintf(stderr, "expected an Ava identifier after --enable, got '%s'\n", name);
        return false;
    }
    if (build_has(build, name, strlen(name))) return true;

    if (build->count == build->capacity) {
        if (build->capacity > SIZE_MAX / sizeof *build->names / 2) {
            fputs("too many build options\n", stderr);
            return false;
        }
        size_t capacity = build->capacity ? build->capacity * 2 : 4;
        const char **names = realloc(build->names, capacity * sizeof *names);
        if (!names) {
            perror("realloc");
            return false;
        }
        build->names = names;
        build->capacity = capacity;
    }
    build->names[build->count++] = name;
    return true;
}

// Import conditions are checked before application names exist.
static bool condition_error(const Source *source, Token at, const char *message) {
    fprintf(stderr, "%s:%zu:%zu: error: %s\n",
            source->path, at.line, at.column, message);
    return false;
}

static bool named_leaf(const Source *source, const Expression *node, const char *name) {
    return node->kind == EXPR_LEAF && node->token.kind == TOKEN_IDENTIFIER &&
           spelling_equals(source, &node->token, name);
}

static void set_boolean(Expression *node, bool value) {
    node->kind = EXPR_LEAF;
    node->token.kind = value ? TOKEN_TRUE : TOKEN_FALSE;
}

static bool resolve_query(const Compilation *c, const Source *source,
                          Expression *nodes, Expression *call) {
    Expression *callee = &nodes[call->callee_index];
    if (callee->kind != EXPR_MEMBER ||
        !spelling_equals(source, &callee->token, "has")) {
        return condition_error(source, call->token,
                               "ordinary calls are unavailable in import conditions");
    }
    if (call->argument_count != 1 || call->arguments[0].named) {
        return condition_error(source, call->token, "expected one .name argument");
    }
    Expression *arg = &nodes[call->arguments[0].value_index];
    if (arg->kind != EXPR_LEAF || arg->token.kind != TOKEN_DOT) {
        return condition_error(source, arg->token, "expected a .name argument");
    }
    Token key = arg->token;
    const char *name = (const char *)source->bytes + key.start;
    Expression *base = &nodes[callee->base_index];
    bool value;
    if (named_leaf(source, base, "build")) {
        value = build_has(&c->build, name, key.length);
    } else if (base->kind == EXPR_MEMBER &&
               spelling_equals(source, &base->token, "cpu") &&
               named_leaf(source, &nodes[base->base_index], "target")) {
        size_t i = find_feature(name, key.length);
        if (i == FEATURE_COUNT) {
            return condition_error(source, key, "unknown processor feature");
        }
        value = feature_enabled(c, i);
    } else {
        return condition_error(source, base->token, "unknown import query");
    }

    // free_function releases arguments only for nodes still marked EXPR_CALL.
    free(call->arguments);
    call->arguments = NULL;
    call->argument_count = 0;
    set_boolean(call, value);
    return true;
}

static bool resolve_condition(const Compilation *c, const Source *source,
                              Expression *nodes, size_t index) {
    Expression *node = &nodes[index];
    Token at = node->token;
    if (node->kind == EXPR_CALL) return resolve_query(c, source, nodes, node);
    if (node->kind == EXPR_LEAF &&
        (at.kind == TOKEN_TRUE || at.kind == TOKEN_FALSE || at.kind == TOKEN_INTEGER)) {
        return true;
    }
    if (node->kind == EXPR_MEMBER &&
        named_leaf(source, &nodes[node->base_index], "target") &&
        spelling_equals(source, &at, "pointer_width")) {
        node->kind = EXPR_LEAF;
        node->token.kind = TOKEN_INTEGER;
        node->token.suffix_type = TYPE_I32;
        node->magnitude = c->target->pointer_width;
        node->has_magnitude = true;
        return true;
    }
    if (node->kind == EXPR_UNARY) {
        return resolve_condition(c, source, nodes, node->operand);
    }
    if (node->kind == EXPR_BINARY) {
        Expression *left = &nodes[node->left];
        Expression *right = &nodes[node->right];
        if (left->kind == EXPR_MEMBER &&
            named_leaf(source, &nodes[left->base_index], "target") &&
            (at.kind == TOKEN_EQUAL || at.kind == TOKEN_NOT_EQUAL) &&
            right->kind == EXPR_LEAF && right->token.kind == TOKEN_DOT) {
            const char *property = NULL;
            if (spelling_equals(source, &left->token, "arch")) property = c->target->arch;
            if (spelling_equals(source, &left->token, "os")) property = c->target->os;
            if (spelling_equals(source, &left->token, "abi")) property = c->target->abi;
            if (!property) return condition_error(source, left->token, "unknown target property");
            bool equal = spelling_equals(source, &right->token, property);
            set_boolean(node, at.kind == TOKEN_EQUAL ? equal : !equal);
            return true;
        }
        return resolve_condition(c, source, nodes, node->left)
            && resolve_condition(c, source, nodes, node->right);
    }
    return condition_error(source, at, "unsupported expression in import condition");
}

static bool evaluate_condition(Compilation *c, Parser *parser,
                               bool active, bool *result) {
    Token at = parser->current;
    Function scope = {.name = at, .result_kind = TYPE_BOOL};
    Parser input = *parser;
    input.expressions = &scope.expressions;
    input.in_condition = true;
    size_t root;
    const Source *source = input.lexer.source;
    ActiveBindings bindings = {.compilation = c};
    bool ok = parse_expression(&input, PREC_LOWEST, &root, "expected import condition")
           && resolve_condition(c, source, scope.expressions.nodes, root)
           && visit_expected_expression(source, &scope, &bindings, root,
                                        TYPE_BOOL, "import condition");
    *result = false;
    if (ok && active) {
        Statement condition = {.keyword = at, .name = at, .value_index = root};
        condition.keyword.kind = TOKEN_CONST;
        IrProgram empty = {0};
        IrFunction unit = {.owner = &empty, .initialiser = &condition, .result_kind = TYPE_BOOL};
        SavedValue saved = {0};
        ok = lower_function(source, &scope, LOWER_INITIALISER, NULL, NULL, &unit)
          && verify_ir(&unit, IR_UNRESOLVED)
          && execute_program(&c->sources, &unit, &saved);
        if (ok) *result = saved.value.bits != 0;
        free(saved.components);
        free_ir_function(&unit);
    }
    free_inference(&bindings.results);
    free_function(&scope);
    if (ok) {
        parser->lexer = input.lexer;
        parser->current = input.current;
        parser->line_break_before = input.line_break_before;
    }
    return ok;
}

static void show_config(const Compilation *compilation) {
    show_target(compilation);
    const BuildOptions *build = &compilation->build;
    fputs("build options   ", stdout);
    for (size_t i = 0; i < build->count; i++) {
        if (i) fputs(", ", stdout);
        fputs(build->names[i], stdout);
    }
    puts(build->count ? "" : "(none)");
}

static int dispatch(Compilation *compilation, int argc, char *argv[]) {
    const char *command = argv[1];
    if (compilation->kind == COMPILE_LIBRARY &&
        !string_equals(command, "check") && !string_equals(command, "show") &&
        !(string_equals(command, "emit") && argc >= 3 && string_equals(argv[2], "obj"))) {
        fputs("ava: --as-library requires check, show or emit obj\n", stderr);
        return 1;
    }

    if (argc == 3 && string_equals(command, "show") &&
        string_equals(argv[2], "target")) {
        show_target(compilation);
        return 0;
    }
    if (argc == 3 && string_equals(command, "show") &&
        string_equals(argv[2], "config")) {
        show_config(compilation);
        return 0;
    }
    if (argc == 3 && string_equals(command, "check")) {
        return process_source_file(compilation, argv[2], CHECK_PROGRAM, NULL);
    }
    if (argc == 3 && string_equals(command, "run")) {
        return process_source_file(compilation, argv[2], RUN_PROGRAM, NULL);
    }
    if (argc == 4 && string_equals(command, "show")) {
        return show_file(compilation, argv[2], argv[3]);
    }
    if (argc == 5 && string_equals(command, "emit")) {
        if (string_equals(argv[2], "bin")) {
            return process_source_file(compilation, argv[3], EMIT_BIN, argv[4]);
        }
        if (string_equals(argv[2], "obj")) {
            return process_source_file(compilation, argv[3], EMIT_OBJ, argv[4]);
        }
        return usage();
    }
    if (argc >= 4 && string_equals(command, "build")) {
        compilation->objects = (ObjectPaths){argv + 3, (size_t)argc - 4};
        return process_source_file(compilation, argv[2], BUILD_PROGRAM, argv[argc - 1]);
    }
    if (argc >= 4 && string_equals(command, "link")) {
        size_t count = (size_t)argc - 3;
        return link_files(NULL, argv + 2, count, argv[argc - 1]) ? 0 : 1;
    }
    return usage();
}

// Keep the original argument string. Its lifetime extends through dispatch.
static bool take_option(int argc, char **argv, int *index, const char **value) {
    const char *option = argv[*index];
    if (*value) {
        fprintf(stderr, "duplicate %s option\n", option);
        return false;
    }
    int next = *index + 1;
    if (next >= argc || !argv[next][0] || strncmp(argv[next], "--", 2) == 0) {
        fprintf(stderr, "expected a value after %s\n", option);
        return false;
    }
    *value = argv[next];
    *index = next;
    return true;
}

// Read options once and keep the positional arguments in their original order.
static bool read_options(Compilation *compilation, int *argc, char **argv) {
    const char *requested = NULL;
    const char *arch = NULL;
    const char *os = NULL;
    int count = 2;
    bool options = true;
    for (int i = 2; i < *argc; i++) {
        if (options && string_equals(argv[i], "--")) {
            options = false;
        } else if (options && string_equals(argv[i], "--no-prelude")) {
            compilation->no_prelude = true;
        } else if (options && string_equals(argv[i], "--as-library")) {
            compilation->kind = COMPILE_LIBRARY;
        } else if (options && string_equals(argv[i], "--module")) {
            if (!take_option(*argc, argv, &i, &compilation->library_module)) return false;
        } else if (options && string_equals(argv[i], "--enable")) {
            const char *name = NULL;
            if (!take_option(*argc, argv, &i, &name)) return false;
            if (!enable_option(&compilation->build, name)) return false;
        } else if (options && string_equals(argv[i], "--cpu-features")) {
            if (++i == *argc) {
                fputs("expected a list after --cpu-features\n", stderr);
                return false;
            }
            if (!read_features(compilation, argv[i])) return false;
        } else if (options && string_equals(argv[i], "--target")) {
            if (!take_option(*argc, argv, &i, &requested)) return false;
        } else if (options && string_equals(argv[i], "--arch")) {
            if (!take_option(*argc, argv, &i, &arch)) return false;
        } else if (options && string_equals(argv[i], "--os")) {
            if (!take_option(*argc, argv, &i, &os)) return false;
        } else if (options && string_equals(argv[i], "--lib-root")) {
            if (compilation->lib_root) {
                fputs("duplicate --lib-root option\n", stderr);
                return false;
            }
            if (++i == *argc || !argv[i][0]) {
                fputs("expected DIR after --lib-root\n", stderr);
                return false;
            }
            compilation->lib_root = argv[i];
        } else if (options && string_equals(argv[i], "--library")) {
            if (++i == *argc) {
                fputs("expected NAME=PATH after --library\n", stderr);
                return false;
            }
            const char *spec = argv[i];
            const char *equal = strchr(spec, '=');
            if (!equal || equal == spec || !equal[1]) {
                fputs("expected NAME=PATH after --library\n", stderr);
                return false;
            }
            if (!add_library(&compilation->libraries, spec,
                             (size_t)(equal - spec), equal + 1)) return false;
        } else if (options && strncmp(argv[i], "--", 2) == 0) {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            return false;
        } else {
            argv[count++] = argv[i];
        }
    }
    if (compilation->library_module) {
        if (compilation->kind != COMPILE_LIBRARY) {
            fputs("ava: --module requires --as-library\n", stderr);
            return false;
        }
        const char *name = compilation->library_module;
        if (!valid_module_name((const unsigned char *)name, strlen(name))) {
            fprintf(stderr, "ava: invalid module name '%s'\n", compilation->library_module);
            return false;
        }
    }
    if (requested && !string_equals(requested, x86_64_linux.name)) {
        fprintf(stderr, "unsupported target '%s'\n", requested);
        fprintf(stderr, "supported target: %s\n", x86_64_linux.name);
        return false;
    }
    // Check all constraints together so argument order cannot select a winner.
    const Target *target = &x86_64_linux;
    if (arch && !string_equals(arch, target->arch)) {
        fprintf(stderr, "--arch %s is incompatible with target %s\n", arch, target->name);
        return false;
    }
    if (os && !string_equals(os, target->os)) {
        fprintf(stderr, "--os %s is incompatible with target %s\n", os, target->name);
        return false;
    }
    compilation->target = target;
    argv[count] = NULL;
    *argc = count;
    return true;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return usage();

    Compilation compilation = {0};
    int status = 1;
    if (read_options(&compilation, &argc, argv)) {
        status = dispatch(&compilation, argc, argv);
    }
    free_compilation(&compilation);
    return status;
}
