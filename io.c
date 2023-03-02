#ifdef _MSC_VER
#  define _CRT_SECURE_NO_WARNINGS
#endif
#include <stdio.h>

/**
 * ## Sequential Text File Functions
 *
 * Functions for working with Sequential Text Files.
 *
 * These files contain lines, each line containing a series of fields separated
 * by commas. The fields themselves can be numeric or strings delimited by double
 * quotes.
 *
 * This is an example of such a file:
 *
 * ```
 * "Orc",9,12,"rusty sword"
 * "Cave Troll",12,14,"club"
 * ```
 *
 * These functions are available if the optional **io.c** is included and
 * `register_io_funs()` is called after `w_init_stdlib()`.
 */

#include "wts.h"

#define SEQIO_NO_FLOAT 1
#define SEQIO_IMPL
#include "seqio.h"

#define NUM_FILES 4

static SeqIO files[NUM_FILES];

/**
 * `OPEN(filename, mode)`
 * :   Opens a file named `filename` in the specified mode.
 *
 *     `mode` must be either `'input'` for reading from the file,
 *     or `'output'` for writing to the file.
 *
 *     It returns a _filenumber_ that is used with the `CLOSE`,
 *     `READ` and `WRITE` functions in this module.
 */
static int io_open(W_runtime *rt, int argc, W_value *argv) {
    const char *filename, *mode;
    int fileno;
    if(argc < 2 || !w_is_string(&argv[0]) || !w_is_string(&argv[1]))
        return w_error("%u: OPEN() expects a filename and a mode ['input'|'output'] as arguments", w_current_line(rt));
    filename = w_as_string(rt, &argv[0]);
    mode = w_as_string(rt, &argv[1]);

    for(fileno = 0; fileno < NUM_FILES; fileno++)
        if(!files[fileno].data)
            break;
    if(fileno >= NUM_FILES)
        return w_error("%u: too many OPEN()ed files", w_current_line(rt));

    if(!strcmp(mode, "input")) {
        if(!seq_infile(&files[fileno], filename))
            return w_error("%u: error opening input file%s: %s\n", w_current_line(rt), filename, seq_error(&files[fileno]));
    } else if(!strcmp(mode, "output")) {
        if(!seq_outfile(&files[fileno], filename))
            return w_error("%u: error opening input file %s: %s\n", w_current_line(rt), filename, seq_error(&files[fileno]));
    } else
        return w_error("%u: mode must be 'input' or 'output' in OPEN()", w_current_line(rt));

    return w_return_number(rt, fileno);
}

/**
 * `CLOSE(filenumber)`
 * :   Closes a file.
 *
 *     `filenumber` is the value returned by the `OPEN()` call that opened the file.
 */
static int io_close(W_runtime *rt, int argc, W_value *argv) {
    int n;
    if(argc < 1)
        return w_error("%u: CLOSE() expects a file number as argument", w_current_line(rt));
    n = w_as_number(rt, &argv[0]);
    if(n < 0 || n >= NUM_FILES)
        return w_error("%u: Invalid file number in call to CLOSE()", w_current_line(rt));
    seq_close(&files[n]);
    return w_return_number(rt, n);
}

/**
 * `WRITE(filenumber, val1, val2, ...)`
 * :   Writes a series of values `val1`, `val2`, etc to a sequential file.
 *
 *     `filenumber` is the value returned by the `OPEN()` call that opened the file.
 */
static int io_write(W_runtime *rt, int argc, W_value *argv) {
    int i, n;

    if(argc < 1)
        return w_error("%u: WRITE() expects a file number as first argument", w_current_line(rt));
    n = w_as_number(rt, &argv[0]);
    if(n < 0 || n >= NUM_FILES)
        return w_error("%u: Invalid file number in call to WRITE()", w_current_line(rt));

    for(i = 1; i < argc; i++) {
        if(w_is_number(&argv[i])) {
            seq_write_int(&files[n], w_as_number(rt, &argv[i]));
        } else if(w_is_string(&argv[i])) {
            seq_write(&files[n], w_as_string(rt, &argv[i]));
        }
        if(seq_error(&files[n]))
            return w_error("%u: Error in WRITE(): %s", w_current_line(rt), seq_error(&files[n]));
    }
    seq_endl(&files[n]);
    return w_return_number(rt, argc - 1);
}

/**
 * `READ(filenumber, @var1, @var2, ...)`
 * :   Reads a series of values from a sequential file into the variables `var1`, `var2`, etc.
 *
 *     `filenumber` is the value returned by the `OPEN()` call that opened the file.
 */
static int io_read(W_runtime *rt, int argc, W_value *argv) {
    int i, n;

    if(argc < 1)
        return w_error("%u: READ() expects a file number as first argument", w_current_line(rt));
    n = w_as_number(rt, &argv[0]);
    if(n < 0 || n >= NUM_FILES)
        return w_error("%u: Invalid file number in call to READ()", w_current_line(rt));

    for(i = 1; i < argc; i++) {
        if(w_is_string(&argv[i])) {
            const char *value = seq_read(&files[n]);
            w_set_variable_string(rt, w_as_string(rt, &argv[i]), value);
        } else {
            return w_error("%u: READ() expects a varname in position %d", w_current_line(rt), i + 1);
        }
        if(seq_error(&files[n]))
            return w_error("%u: Error in READ(): %s", w_current_line(rt), seq_error(&files[n]));
    }
    return w_return_number(rt, argc - 1);
}

int register_io_funs( void ) {
    int i;
    for(i = 0; i < NUM_FILES; i++) {
        files[i].data = NULL;
    }
    if(!w_add_function("OPEN", io_open)) return 0;
    if(!w_add_function("CLOSE", io_close)) return 0;
    if(!w_add_function("WRITE", io_write)) return 0;
    if(!w_add_function("READ", io_read)) return 0;
    return 1;
}

