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

    TOKEN_LEFT_PAREN,
    TOKEN_RIGHT_PAREN,
    TOKEN_LEFT_BRACE,
    TOKEN_RIGHT_BRACE,
    TOKEN_ARROW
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

static bool word_equals(const Source *source, const Token *token,
                        const char *word){
    if(token->length != strlen(word)){
        return false;
    }

    const unsigned char *spelling = &source->bytes[token->start];
    return memcmp(spelling, word, token->length) == 0;
}

static Token scan_word(Lexer *lexer){
    Token token = {
        .kind = TOKEN_IDENTIFIER,
        .start = lexer->position,
        .line = lexer->line,
        .column = lexer->column,
    };

    const Source *source = lexer->source;
    advance(lexer);

    while(lexer->position < source->length &&
        is_word_continue(source->bytes[lexer->position])){
        advance(lexer);
    }

    token.length = lexer->position - token.start;

    if(word_equals(source, &token, "fn")){
        token.kind = TOKEN_FN;
    }else if(word_equals(source, &token, "return")){
        token.kind = TOKEN_RETURN;
    }

    return token;
}

static int read_source(Source *source)
{
    const char *path = source->path;
    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        perror(path);
        return 1;
    }

    if (fseek(file, 0, SEEK_END) != 0)
    {
        perror(path);
        fclose(file);
        return 1;
    }

    long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0)
    {
        perror(path);
        fclose(file);
        return 1;
    }

    size_t byte_count = (size_t)length;
    if (byte_count == 0)
    {
        fclose(file);
        return 0;
    }

    unsigned char *bytes = malloc(byte_count);
    if (bytes == NULL)
    {
        perror("malloc");
        fclose(file);
        return 1;
    }

    size_t bytes_read = fread(bytes, 1, byte_count, file);
    if (bytes_read != byte_count)
    {
        if (ferror(file))
        {
            perror(path);
        }
        else
        {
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

static bool string_equals(const char *left, const char *right)
{
    return strcmp(left, right) == 0;
}

static int show_tokens(const Source *source){
    Lexer lexer = {.source = source, .line = 1, .column = 1};

    while(lexer.position < source->length){
        unsigned char byte = source->bytes[lexer.position];

        if(byte == ' ' || byte == '\t' || byte == '\r' || byte == '\n'){
            advance(&lexer);
            continue;
        }

        if(!is_word_start(byte)){
            fprintf(stderr, "%s:%zu:%zu: cannot scan byte 0x%02X yet\n",
                source->path, lexer.line, lexer.column, (unsigned int)byte);
            return 1;
        }

        Token token = scan_word(&lexer);
        const char *kind = "keyword";
        if(token.kind == TOKEN_IDENTIFIER){
            kind = "identifier";
        }

        printf("%zu:%zu  %s  ", token.line, token.column, kind);
        fwrite(&source->bytes[token.start], 1, token.length, stdout);
        fputc('\n', stdout);
    }

    return 0;
}

int main(int argc, char *argv[])
{
    if (argc != 4 || !string_equals(argv[1], "show"))
    {
        fprintf(stderr, "Usage: ava show {source|tokens} SOURCE_FILE\n");
        return 1;
    }

    bool want_tokens = string_equals(argv[2], "tokens");
    if(!want_tokens && !string_equals(argv[2], "source")){
        fprintf(stderr, "Usage: ava show {source|tokens} SOURCE_FILE\n");
        return 1;
    }

    Source source = {.path = argv[3]};
    if (read_source(&source) != 0) {
        return 1;
    }

    if(want_tokens) {
        int status = show_tokens(&source);
        free(source.bytes);
        return status;
    }

    if (source.length == 0) {
        return 0;
    }

    size_t bytes_written = fwrite(source.bytes, 1, source.length, stdout);
    free(source.bytes);
    if (bytes_written != source.length || fflush(stdout) == EOF)
    {
        perror("stdout");
        return 1;
    }
    return 0;
}
