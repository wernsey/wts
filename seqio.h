/**
 * # Sequential IO
 *
 * Functions for working with Visual Basic-style Sequential Text Files.
 *
 * To use this library, define `SEQIO_IMPL` before including **seqio.h** in _one_
 * of your C files (other C files include **seqio.h** normally), like so:
 *
 * ```
 * #define SEQIO_IMPL
 * #include "seqio.h"
 * ```
 *
 * The only reason for this code's existence is because I was bored and it
 * scratched a certain nostalgia itch: In my youth I used these types of files
 * many times for custom file formats that could be created by a tool written
 * in one language (Visual Basic 6) and then consumed by a program written in
 * another (in my case, a game written in Visual C++), while having the benefit
 * of being human readable and easy to parse with my limited experience at the
 * time.
 *
 * This was before I knew what XML was (maybe not such a bad thing) and before
 * JSON became a thing.
 *
 * You might want to look at [this VB6 guide][vb-files] for more information
 * about how these files were used in practice.
 *
 * There is a test program at the bottom of this file. You can compile it like so:
 *
 * ```sh
 * gcc -DSEQIO_TEST -Wall -std=c89 -xc -g -O0 seqio.h
 * ```
 *
 * TODO: I want some form of Visual Basic compatibility. Unfortunately there does
 * not seem to be an _official_ specification; The best I could find seems to be
 * the documentation on VBA's [WRITE][vba-write] and [INPUT][vba-input] statements.
 * It could be something along these lines:
 *
 * ```
 * #ifdef VB_COMPAT
 * #  define SEQIO_NOCOMMENT
 * #  define // other things that are VB-like
 * #endif
 * ```
 *
 * [vb-files]: https://www.informit.com/articles/article.aspx?p=20992&seqNum=4#
 * [vba-write]: https://learn.microsoft.com/en-us/office/vba/language/reference/user-interface-help/writestatement
 * [vba-input]: https://learn.microsoft.com/en-us/office/vba/language/reference/user-interface-help/inputstatement
 */
#ifndef SEQIO_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SEQIO_MAXLEN
#  define SEQIO_MAXLEN  256
#endif

#ifndef SEQIO_NOCOMMENT
#  define SEQIO_COMMENT_CHAR    '#'
#endif

#ifndef SEQIO_FLOAT_FORMAT
#  define SEQIO_FLOAT_FORMAT "%g"
#endif

#ifndef SEQIO_ESCAPE_QUOTES
#  define SEQIO_ESCAPE_QUOTES 1
#endif

#ifndef SEQIO_NO_FLOAT
/* I actually tried this on Turbo C, which
does not enable floating point by default. */
#  define SEQIO_NO_FLOAT 0
#endif

/**
 * ## Definitions
 *
 * ### Function types
 *
 * * `typedef int (*seq_getchar_fun)(void *)`
 * * `typedef int (*seq_putchar_fun)(int, void *)`
 * * `typedef int (*seq_close_fun)(void *)`
 * * `typedef int (*seq_eof_fun)(void *)`
 */
typedef int (*seq_getchar_fun)(void *);
typedef int (*seq_putchar_fun)(int, void *);
typedef int (*seq_close_fun)(void *);
typedef int (*seq_eof_fun)(void *);

/**
 * ### `typedef struct SeqIO`
 *
 * It has these members
 *
 * * `seq_getchar_fun getc`
 * * `seq_putchar_fun putc`
 * * `seq_close_fun close`
 * * `seq_eof_fun eof`
 * * `int error, ateof`
 * * `unsigned int pos`
 * * `char buffer[SEQIO_MAXLEN]`
 */
typedef struct {
    void *data;
    seq_getchar_fun getc;
    seq_putchar_fun putc;
    seq_close_fun close;
    seq_eof_fun eof;
    int error, ateof;
    unsigned int pos;
    char buffer[SEQIO_MAXLEN];
} SeqIO;

/**
 * ## Open/Close Functions
 *
 * These functions opens and close streams.
 */

/**
 * ### `int seq_istream(SeqIO *a, void *data, seq_getchar_fun get_fn)`
 */
int seq_istream(SeqIO *S, void *data, seq_getchar_fun get_fn);

/**
 * ### `int seq_ostream(SeqIO *S, void *data, seq_putchar_fun put_fn)`
 */
int seq_ostream(SeqIO *S, void *data, seq_putchar_fun put_fn);

/**
 * ### `int seq_infile(SeqIO *S, const char *name)`
 */
int seq_infile(SeqIO *S, const char *name);

/**
 * ### `int seq_outfile(SeqIO *S, const char *name)`
 */
int seq_outfile(SeqIO *S, const char *name);

/**
 * ### `void seq_close(SeqIO *S)`
 *
 * Closes the stream `S` by calling the `S->close` function
 * (if any) and then setting `S->data` to `NULL`
 */
void seq_close(SeqIO *S);

/**
 * ### `int seq_eof(SeqIO *S)`
 *
 * Checks whether the end of an (input) stream has been reached by
 * first calling the `S->eof` function (if any) and then checking
 * the `S->ateof` flag.
 */
int seq_eof(SeqIO *S);

/**
 * ### `const char *seq_error(SeqIO *S)`
 *
 * Checks the `S->error` flag after reading or writing
 * operations to see if an error occured.
 *
 * If an error occured it returns the error message (which
 * is stored internally in `S->buffer`).
 */
const char *seq_error(SeqIO *S);

/**
 * ## Input Functions
 */

const char *seq_read(SeqIO *S);

int seq_read_int(SeqIO *S);

#if !SEQIO_NO_FLOAT
double seq_read_float(SeqIO *S);
#endif

int seq_readln(SeqIO *S, const char *fmt, ...);

/**
 * ## Ouput Functions
 */

void seq_write(SeqIO *S, const char *str);

void seq_write_int(SeqIO *S, int value);

#if !SEQIO_NO_FLOAT
void seq_write_float(SeqIO *S, double value);
#endif

void seq_endl(SeqIO *S);

int seq_writeln(SeqIO *S, const char *fmt, ...);

void seq_comment(SeqIO *S, const char *str);

#if defined(SEQIO_IMPL) || defined(SEQIO_TEST)

#ifdef _MSC_VER
#  define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <assert.h>
#include <stdarg.h>

static int _s_set_error(SeqIO *S, const char *msg) {
    size_t len = strlen(msg);
    if(len >= SEQIO_MAXLEN)
        len = SEQIO_MAXLEN - 1;
    memcpy(S->buffer, msg, len);
    S->buffer[len] = '\0';
    S->pos = len;
    S->error = 1;
    return 0;
}

int seq_istream(SeqIO *S, void *data, seq_getchar_fun get_fn) {
    S->data = data;
    S->getc = get_fn;
    S->putc = NULL;
    S->close = NULL;
    S->eof = NULL;
    S->error = 0;
    S->ateof = 0;
    return 1;
}

#ifdef feof
/* feof() is a macro */
static int _s_file_eof(void *fp) {
    FILE *f = fp;
    return feof(f);
}
#define FEOF _s_file_eof
#else
/* feof() is a function */
#define FEOF feof
#endif

int seq_infile(SeqIO *S, const char *name) {
    FILE *f = fopen(name, "r");
    if(!f)
        return _s_set_error(S, strerror(errno));
    if(!seq_istream(S, f, (seq_getchar_fun)fgetc))
        return 0;
    S->close = (seq_close_fun)fclose;
    S->eof = (seq_eof_fun)FEOF;
    return 1;
}

int seq_ostream(SeqIO *S, void *data, seq_putchar_fun put_fn) {
    S->data = data;
    S->getc = NULL;
    S->putc = put_fn;
    S->close = NULL;
    S->eof = NULL;
    S->error = 0;
    S->ateof = 0;
    return 1;
}

int seq_outfile(SeqIO *S, const char *name) {
    FILE *f = fopen(name, "w");
    if(!f)
        return _s_set_error(S, strerror(errno));
    if(!seq_ostream(S, f, (seq_putchar_fun)fputc))
        return 0;
    S->close = (seq_close_fun)fclose;
    S->eof = (seq_eof_fun)FEOF;
    return 1;
}

void seq_close(SeqIO *S) {
    if(S->close)
        (S->close)(S->data);
    S->data = NULL;
    S->ateof = 1;
}

int seq_eof(SeqIO *S) {
    if(S->eof)
        return (S->eof)(S->data);
    return S->ateof;
}

static int _s_getc(SeqIO *S) {
    return (S->getc)(S->data);
}

static int _s_putc(SeqIO *S, int c) {
    return (S->putc)(c, S->data);
}

static int _s_read(SeqIO *S) {
    int c, unget = 0;
    enum {pre, word, quote, post, error, comment} state = pre;

    S->buffer[0] = '\0';
    S->pos = 0;
    S->error = 0;

    if(!S->getc)
        return _s_set_error(S, "not an input stream");

    if(S->ateof)
        return _s_set_error(S, "end of stream");

    for(;;) {
        if(unget) {
            unget = 0;
        } else {
            c = _s_getc(S);
        }
        if(c == EOF || c == '\0') {
            if(state == quote)
                _s_set_error(S, "unterminated string");
            S->ateof = 1;
            break;
        }

        if(S->pos >= SEQIO_MAXLEN) {
            _s_set_error(S, "token too long");
            state = error;
        }

        switch(state) {
            case error:
                if(c == '\n' || c == ',')
                    goto end;
            break;
            case comment:
                if(c == '\n')
                    state = pre;
            break;
            case pre:
                if(c == '\n' || c == ',')
                    goto end;
#ifdef SEQIO_COMMENT_CHAR
                else if(c == SEQIO_COMMENT_CHAR)
                    state = comment;
#endif
                else if(isspace(c))
                    continue;
                else if(c == '"') {
                    state = quote;
                } else {
                    state = word;
                    unget = 1;
                }
            break;
            case word:
                if(c == '\n' || c == ',')
                    goto end;
                else if(isspace(c)) {
                    state = post;
                } else {
                    S->buffer[S->pos++] = c;
                }
            break;
            case quote:
                if(c == '"') {
#if SEQIO_ESCAPE_QUOTES
                    c = _s_getc(S);
                    if(c == '"') {
                        S->buffer[S->pos++] = '"';
                    } else {
                        unget = 1;
                        state = post;
                    }
#else
                    state = post;
#endif
                } else {
                    S->buffer[S->pos++] = c;
                }
            break;
            case post:
                if(c == '\n' || c == ',')
                    goto end;
                else if(isspace(c))
                    continue;
                else {
                    _s_set_error(S, "expected ',' or EOL");
                    state = error;
                }
            break;
        }
    }

end:
    S->buffer[S->pos] = '\0';
    return S->pos;
}

const char *seq_read(SeqIO *S) {
    _s_read(S);
    if(S->error)
        return "";
    return S->buffer;
}

int seq_read_int(SeqIO *S) {
    _s_read(S);
    if(S->error)
        return 0;
    return atoi(S->buffer);
}

#if !SEQIO_NO_FLOAT
double seq_read_float(SeqIO *S) {
    _s_read(S);
    if(S->error)
        return 0.0;
    return atof(S->buffer);
}
#endif

int seq_readln(SeqIO *S, const char *fmt, ...) {
    va_list arg;
    int s_len = SEQIO_MAXLEN - 1;

    if(!S->getc)
        return _s_set_error(S, "not an input stream");

    va_start(arg, fmt);
    S->error = 0;
    while(*fmt) {
        switch(*fmt++) {
            case '%': {
                if(isdigit(*fmt)) {
                    char *e;
                    s_len = strtol(fmt, &e, 10);
                    fmt = e;
                } else if(*fmt == '*') {
                    s_len = va_arg(arg, int);
                    fmt++;
                }

                if(!strchr("sif", *fmt)) {
                    _s_set_error(S, "bad % format");
                }
            } break;
            case 's': {
                /* Note about safety: It assumes the buffer is big enough to hold the
                token. To ensure that it is, it must be at least SEQIO_MAXLEN bytes,
                or you can use the %*s or %[len]s form */
                const char *s = seq_read(S);
                char *dest = va_arg(arg, char *);
                if(!seq_error(S)) {
                    strncpy(dest, s, s_len - 1);
                    dest[s_len-1] = '\0';
                    s_len = SEQIO_MAXLEN - 1; /* reset s_len */
                }
            } break;
            case 'i': {
                int i = seq_read_int(S);
                if(!seq_error(S))
                    *va_arg(arg, int *) = i;
            } break;
#if !SEQIO_NO_FLOAT
            case 'f': {
                double f = seq_read_float(S);
                if(!seq_error(S))
                    *va_arg(arg, double *) = f;
            } break;
#endif
            default:
                _s_set_error(S, "bad format");
                break;
        }
        if(S->error)
            break;
    }
    va_end(arg);
    return !S->error;
}

static void _s_write(SeqIO *S, const char *str) {
    if(!S->putc) {
        _s_set_error(S, "not an output stream");
        return;
    }
    if(S->pos++)
        _s_putc(S, ',');
    while(*str)
        _s_putc(S, *str++);
    S->pos++;
}

void seq_write(SeqIO *S, const char *str) {
    S->error = 0;
    if(!S->putc) {
        _s_set_error(S, "not an output stream");
        return;
    }
    if(S->pos++)
        _s_putc(S, ',');
    _s_putc(S, '"');
    while(*str) {
        int c = *str++;
#if SEQIO_ESCAPE_QUOTES
        if(c == '"')
            _s_putc(S, '"');
#endif
        _s_putc(S, c);
    }
    _s_putc(S, '"');
}

void seq_write_int(SeqIO *S, int value) {
    S->error = 0;
    sprintf(S->buffer, "%d", value);
    _s_write(S, S->buffer);
}

#if !SEQIO_NO_FLOAT
void seq_write_float(SeqIO *S, float value) {
    S->error = 0;
    sprintf(S->buffer, SEQIO_FLOAT_FORMAT, value);
    _s_write(S, S->buffer);
}
#endif

int seq_writeln(SeqIO *S, const char *fmt, ...) {
    va_list arg;

    if(!S->putc)
        return _s_set_error(S, "not an output stream");

    va_start(arg, fmt);
    S->error = 0;
    while(*fmt) {
        switch(*fmt++) {
            case '%': break; /* % is optional; there are no length specifiers for %s as with seq_readln() */
            case 's':
                seq_write(S, va_arg(arg, const char *));
                break;
            case 'i':
                seq_write_int(S, va_arg(arg, int));
                break;
#if !SEQIO_NO_FLOAT
            case 'f':
                seq_write_float(S, va_arg(arg, double));
                break;
#endif
            default:
                _s_set_error(S, "bad format");
                break;
        }
        if(S->error)
            break;
    }
    va_end(arg);
    _s_putc(S, '\n');
    S->pos = 0;
    return !S->error;
}

void seq_comment(SeqIO *S, const char * str) {
    if(!S->putc) {
        _s_set_error(S, "not an output stream");
        return;
    }
    _s_putc(S, '#');
    _s_putc(S, ' ');
    while(*str) {
        _s_putc(S, *str++);
    }
    _s_putc(S, '\n');
    S->pos = 0;
}

void seq_endl(SeqIO *S) {
    if(!S->putc) {
        _s_set_error(S, "not an output stream");
        return;
    }
    _s_putc(S, '\n');
    S->pos = 0;
}

const char *seq_error(SeqIO *S) {
    if(!S->error)
        return NULL;
    return S->buffer;
}

/* ## TEST PROGRAM ############################################################## */

#  ifdef SEQIO_TEST
int main(int argc, char *argv[]) {
    const char *filename = NULL;
    char *strings[] = {"foo", "bar", "baz", "fred", "quux"};
    int i, count =  sizeof strings / sizeof strings[0];

    SeqIO stream;

    if(argc > 1)
        filename = argv[1];

    if(filename) {
        if(!seq_infile(&stream, filename)) {
            fprintf(stderr, "error opening input file: %s\n", seq_error(&stream));
            return 1;
        }

        while(!seq_eof(&stream)) {
            const char *s = seq_read(&stream);
            if(seq_error(&stream)) {
                fprintf(stderr, "error: %s\n", seq_error(&stream));
                break;
            }
            printf("token: '%s'\n", s);
        }

        seq_close(&stream);
    }

    if(!seq_outfile(&stream, "seqio.out")) {
        fprintf(stderr, "error opening output file: %s\n", seq_error(&stream));
        return 1;
    }

    seq_comment(&stream, "Examples using seq_writeln");
    for(i = 0; i < count; i++) {
        seq_writeln(&stream, "isfs", i, strings[i], (float)(i*i)/3.0, strings[(i+1) % count] );
        if(seq_error(&stream)) {
            fprintf(stderr, "error: %s\n", seq_error(&stream));
            break;
        }
    }

    seq_comment(&stream, "Examples using the other functions");
    for(i = 0; i < count; i++) {
        seq_write_int(&stream, i+count);
        seq_write(&stream, strings[(i+2) % count]);
        seq_write_float(&stream, (i*i + 7)/3.0);
        seq_write(&stream, strings[(i+4) % count]);
        seq_endl(&stream);
        if(seq_error(&stream)) {
            fprintf(stderr, "error: %s\n", seq_error(&stream));
            break;
        }
    }

    /* If you don't use SEQIO_ESCAPE_QUOTES you're in for a world
    of hurt if you try to read this file */
    seq_write(&stream, "A string with embedded \"quote\" values" );

    seq_close(&stream);

#if 0
    /* Demo of how to use seq_readln */
    if(!seq_infile(&stream, "seqio.out")) {
        fprintf(stderr, "error opening input file: %s\n", seq_error(&stream));
        return 1;
    }
    for(i = 0; i < count; i++) {
        char a[SEQIO_MAXLEN], b[SEQIO_MAXLEN];
        int x;
        double y;
        /*seq_readln(&stream, "i%*sfs", &x, 3, a, &y, b);*/
        /*seq_readln(&stream, "i%3sfs", &x, a, &y, b);*/
        seq_readln(&stream, "i%sfs", &x, a, &y, b);
        if(seq_error(&stream)) {
            fprintf(stderr, "error: %s\n", seq_error(&stream));
            break;
        }
        printf("** x=%d; y=%g a='%s'; b='%s'\n", x, y, a, b);
        fflush(stdout);
    }
    seq_close(&stream);
#endif

    return 0;
}
#  endif /* SEQIO_TEST */

#endif /* SEQIO_IMPL */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* SEQIO_H */
