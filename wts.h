#ifndef WTS_H
#define WTS_H

/**
 *  **WTS - What the script!?**
 */

/**
 * # Definitions
 * These constants can be set when compiling the module to control some aspects of the
 * interpreter.
 *
 * * `MAX_CODE` - Number of bytes reserved for instructions in the bytecode.
 * * `MAX_CONST` - Number of bytes reserved for constants in the bytecode,
 *               like string literals, GOTO labels, variable names and line numbers.
 * * `MAX_ROM` - Number of bytes required for ROM: `MAX_CODE` + `MAX_CONST`
 * * `MAX_RAM` - Bytes of RAM available to the interpreter. The stack and variables
 *               are stored in a buffer of this size.
 * * `STRING_SIZE` - Maximum size of strings that the interpreter can handle,
 *               as well as the size of the buffers that will hold strings during
 *               parsing.
 */

#define MAX_CODE        4096
#define MAX_CONST       4096
#define MAX_ROM         (MAX_CODE + MAX_CONST)
#define MAX_RAM         4096
#define STRING_SIZE     256

/**
 * # Typedefs
 *
 * * `w_int` - Signed 16-bit integer
 * * `w_uint` - Unsigned 16-bit integer
 * * `w_ptr` - _Pointer_ type - an unsigned 16-bit integer index into either the VM's ROM or RAM
 * * `typedef enum {WV_NUM, WV_STR, WV_PTR} W_type` - Types of variables/constants stored in the interpreter
 */

typedef signed short   w_int;
typedef unsigned short w_uint;
typedef unsigned short w_ptr;

typedef enum {WV_NUM, WV_STR, WV_PTR} W_type;

/**
 * # Global variables
 *
 * ## `extern int w_debug_info`
 *
 * If non-zero (default) the compiler will add line number information
 */
extern int w_debug_info;

/**
 * ## `extern void (*w_error_fun)(const char *)`
 *
 * Function used for error reporting. It takes a string as argument.
 *
 * The default just writes the argument to `stderr`
 */
extern void (*w_error_fun)(const char *);

/**
 * # Structures
 *
 * ## `typedef struct W_bytecode W_bytecode`
 *
 * Stores the byte code that has been compiled.
 */
typedef struct W_bytecode {
    unsigned char rom[MAX_ROM];
    w_uint romsize;
} W_bytecode;

/**
 * ## `typedef struct W_value W_value`
 *
 * Variables and values stored in the VM
 */
typedef struct W_value {
    W_type type;
    union {
        w_int n;
        w_ptr   p;
        w_ptr   sp;
    } v;
} W_value;

/**
 * ## `typedef struct W_runtime W_runtime`
 *
 * Runtime data structure of the virtual machine
 */
typedef struct W_runtime {

    W_bytecode *bc;

    unsigned char ram[MAX_RAM];

    unsigned char *code;
    char *meta;

    w_uint nvars, ncode;
    w_ptr bump, heap;

    W_value *variables;
    W_value *stack;

    w_ptr sp, pc;

} W_runtime;

/**
 *  # API functions
 */

/**
 * ## Compiling scripts to bytecode
 *
 * ### `int w_compile_string(W_bytecode *bc, const char *str)`
 * Compiles a string `str` and stores the bytecode in `bc`.
 *
 * Returns 1 on success, 0 on failure, in which case an error message
 * would be written through `w_error()`
 */
int w_compile_string(W_bytecode *bc, const char *str);

/**
 * ### `int w_compile_file(W_bytecode *bc, FILE *file)`
 * Compiles a file `file` and stores the bytecode in `bc`.
 *
 * Returns 1 on success, 0 on failure, in which case an error message
 * would be written through `w_error()`
 */
int w_compile_file(W_bytecode *bc, FILE *file);

/**
 * ### `void w_show_info(W_bytecode *bc, FILE *dest)`
 * Writes information about compiled bytecode to the file `dest`
 */
void w_show_info(W_bytecode *bc, FILE *dest);

/**
 * ## Saving and loading bytecode
 *
 * ### `int w_save_bytecode(const W_bytecode *bc, const char *filename)`
 * Saves bytecode `bc` to a file named `filename`.
 *
 * Returns 1 on success, 0 on failure.
 */
int w_save_bytecode(const W_bytecode *bc, const char *filename);

/**
 * ### `int w_load_bytecode(W_bytecode *bc, const char *filename)`
 * Loads bytecode from a file named `filename` into `bc`
 *
 * Returns 1 on success, 0 on failure.
 */
int w_load_bytecode(W_bytecode *bc, const char *filename);

/**
 * ## Executing a script
 *
 * ### `int w_init_runtime(W_runtime *rt, W_bytecode *bc)`
 * Initializes a runtime `rt` to execute the bytecode in `bc`
 */
int w_init_runtime(W_runtime *rt, W_bytecode *bc);

/**
 * ### `int w_execute(W_runtime *rt)`
 * Executes the runtime `rt`.
 */
int w_execute(W_runtime *rt);

/**
 * ### `int w_gosub(W_runtime *rt, const char *sub)`
 * Finds a subroutine named `sub` in the runtime, and executes it until a `RETURN`
 * or `END` statement is encountered.
 *
 * It returns -1 if the subroutine couldn't be found, 0 if an error occurred,
 * or 1 on success.
 */
int w_gosub(W_runtime *rt, const char *sub);

/**
 * ### `W_value *w_get_variable(W_runtime *rt, const char *name)`
 * Gets a variable named `name` in the runtime `rt`.
 *
 * It returns `NULL` if the variable is not available in the runtime (which
 * just means that the script does not refer to that variable).
 */
W_value *w_get_variable(W_runtime *rt, const char *name);

/**
 * ### `int w_set_variable_stringl(W_runtime *rt, const char *name, const char *str, size_t len)`
 * Sets a variable named `name` to the string value `str` of length `len`.
 *
 * It returns 1 on success, -1 if the variable is not available in the runtime,
 * and 0 on error.
 */
int w_set_variable_stringl(W_runtime *rt, const char *name, const char *str, size_t len);

/**
 * ### `int w_set_variable_string(W_runtime *rt, const char *name, const char *str)`
 * Sets a variable named `name` to the string value `str`.
 *
 * It returns 1 on success, -1 if the variable is not available in the runtime,
 * and 0 on error.
 */
int w_set_variable_string(W_runtime *rt, const char *name, const char *str);

/**
 * ### `int w_set_variable_number(W_runtime *rt, const char *name, w_int num)`
 * Sets a variable named `name` to the numeric value `num`.
 *
 * It returns 1 on success, -1 if the variable is not available in the runtime.
 * There are no error conditions.
 */
int w_set_variable_number(W_runtime *rt, const char *name, w_int num);

/**
 * ### `const char *w_get_variable_string(W_runtime *rt, const char *name, char buffer[], unsigned int bufsize)`
 * Retrieves the string value of a variable named `name`.
 *
 * The result is copied to `buffer`. The size of `buffer` is passed through `bufsize`.
 * It must have at least `STRING_SIZE+1` bytes to ensure it will be able to hold any
 * string in the interpreter.
 */
const char *w_get_variable_string(W_runtime *rt, const char *name, char buffer[], unsigned int bufsize);

/**
 * ### `w_int w_get_variable_number(W_runtime *rt, const char *name)`
 * Retrieves the numeric value of a variable named `name`.
 */
w_int w_get_variable_number(W_runtime *rt, const char *name);

/**
 * ## Handling errors
 *
 * ### `int w_error(const char *fmt, ...)`
 * Writes an error message through `w_error_fun`
 */
int w_error(const char *fmt, ...);

/**
 * ### `w_uint w_current_line(W_runtime *rt)`
 * Returns the last line executed in the runtime `rt`.
 *
 * It will return 0 if the bytecode was compiled without debug information (see `w_debug_info` above).
 */
w_uint w_current_line(W_runtime *rt);

/**
 * ### `int w_show_variables(W_runtime *rt, FILE *dest)`
 * Writes the contents of all the variables to `dest`; useful for debugging scripts.
 */
int w_show_variables(W_runtime *rt, FILE *dest);

/**
 * ## Adding functions to the interpreter
 *
 * This section explains how to add functions that can be called from scripts.
 *
 * ### `int w_add_function(const char *name, W_function fun)`
 * Registers a function pointed to by `fun` under the name `name` to the
 * list of functions that the interpreter can call.
 *
 * `fun` must match the following prototype:
 *
 * ```
 * typedef int (*W_function)(W_runtime *rt, int argc, W_value *argv)
 * ```
 *
 * where `rt` will be the runtime from which the function is called,
 * `argc` is the number of arguments passed, and `argv` is an array of all
 * the arguments passed to the function.
 */
typedef int (*W_function)(W_runtime *rt, int argc, W_value *argv);

int w_add_function(const char *name, W_function fun);

/**
 * ### `void w_init_stdlib()`
 * Initializes WTS' standard library.
 *
 * It adds several useful built-in functions through `w_add_function()`.
 *
 * See section Built-in functions
 */
void w_init_stdlib();

/**
 * ### Getting function arguments
 *
 * #### `int w_is_string(W_value *val)`
 * Returns 1 if a value `val` is a string (`WV_STR`), 0 if it is not.
 */
int w_is_string(W_value *val);

/**
 * #### `const char *w_as_string(W_runtime *rt, W_value *val, char buffer[], unsigned int bufsize)`
 * Retrieves a value as a C-string.
 *
 * The string value is copied into `buffer`, whose size is passed through `bufsize`.
 * The buffer must have at least `STRING_SIZE+1` bytes available to ensure it will
 * be able to hold any string in the interpreter.
 */
const char *w_as_string(W_runtime *rt, W_value *val, char buffer[], unsigned int bufsize);

/**
 * #### `int w_is_number(W_value *val)`
 * Returns 1 if a value `val` is a number (`WV_NUM`), 0 if it is not.
 */
int w_is_number(W_value *val);

/**
 * #### `w_int w_as_number(W_runtime *rt, W_value *val)`
 * Retrieves a value as a `w_int` number.
 */
w_int w_as_number(W_runtime *rt, W_value *val);

/**
 * ### Setting the return value
 * The return value of functions is stored in a variable at
 * position 0. The functions in this section can be used to
 * manipulate that variable.
 *
 * #### `int w_return_val(W_runtime *rt, W_value *val)`
 * Sets the return value of a function to `val`
 */
int w_return_val(W_runtime *rt, W_value *val);

/**
 * #### `int w_return_number(W_runtime *rt, w_int num)`
 * Sets the return value of a function to the number `num`
 */
int w_return_number(W_runtime *rt, w_int num);

/**
 * #### `int w_return_stringl(W_runtime *rt, const char *str, size_t len)`
 * Sets the return value of a function to a string `str` of length `len`
 */
int w_return_stringl(W_runtime *rt, const char *str, size_t len);

/**
 * #### `int w_return_string(W_runtime *rt, const char *str)`
 * Sets the return value of a function to a string `str`
 */
int w_return_string(W_runtime *rt, const char *str);

#endif