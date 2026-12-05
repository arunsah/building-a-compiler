#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

typedef struct {
    const char *path;
    unsigned char *bytes;
    size_t length;
} Source;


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

int main(int argc, char *argv[]) {
    if(argc != 4 || !string_equals(argv[1], "show") || !string_equals(argv[2], "source")) {
        fprintf(stderr, "Usage: ava show source SOURCE_FILE\n");
        return 1;
    }

    Source source = {.path = argv[3] };
    if(read_source(&source) != 0){
        return 1;
    }
    if(source.length == 0){
        return 0;
    }

    size_t bytes_written = fwrite(source.bytes, 1, source.length, stdout);
    free(source.bytes);
    if(bytes_written != source.length || fflush(stdout) == EOF){
        perror("stdout");
        return 1;
    }
    return 0;
}