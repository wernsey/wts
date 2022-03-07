#ifndef WTS_H
#define WTS_H

/**
 *	**WTS - What the script!?**
 */

/**
 * # Definitions
 *
 * * `MAX_CODE` - Number of bytes reserved for byte code.
 * * `MAX_CONST` - Number of bytes reserved for string literals.
 *               Each string literal consumes length+2 bytes
 * * `MAX_ROM` - Number of bytes required for ROM: `MAX_CODE` + `MAX_CONST`
 * * `MAX_RAM` - Bytes of RAM available to the interpreter
 */

#define MAX_CODE		4096
#define MAX_CONST		4096
#define MAX_ROM			(MAX_CODE + MAX_CONST)
#define MAX_RAM			4096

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
		w_ptr	p;
		w_ptr	sp;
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
 * ## `int w_error(const char *fmt, ...)`
 * Writes an error message through `w_error_fun`
 */
int w_error(const char *fmt, ...);

/**
 * ## `int w_compile_string(W_bytecode *bc, const char *str)`
 * Compiles a string `str` and stores the bytecode in `bc`.
 *
 * Returns 1 on success, 0 on failure, in which case an error message
 * would be written through `w_error()`
 */
int w_compile_string(W_bytecode *bc, const char *str);

/**
 * ## `int w_compile_file(W_bytecode *bc, FILE *file)`
 * Compiles a file `file` and stores the bytecode in `bc`.
 *
 * Returns 1 on success, 0 on failure, in which case an error message
 * would be written through `w_error()`
 */
int w_compile_file(W_bytecode *bc, FILE *file);

/**
 * ## `void w_show_info(W_bytecode *bc, FILE *dest)`
 * Writes information about compiled bytecode to the file `dest`
 */
void w_show_info(W_bytecode *bc, FILE *dest);

/**
 * ## `int w_save_bytecode(const W_bytecode *bc, const char *filename)`
 * Saves bytecode `bc` to a file named `filename`.
 *
 * Returns 1 on success, 0 on failure.
 */
int w_save_bytecode(const W_bytecode *bc, const char *filename);

/**
 * ## `int w_load_bytecode(W_bytecode *bc, const char *filename)`
 * Loads bytecode from a file named `filename` into `bc`
 *
 * Returns 1 on success, 0 on failure.
 */
int w_load_bytecode(W_bytecode *bc, const char *filename);

/**
 * ## `int w_init_runtime(W_runtime *rt, W_bytecode *bc)`
 * Initializes a runtime `rt` to execute the bytecode in `bc`
 */
int w_init_runtime(W_runtime *rt, W_bytecode *bc);

/**
 * ## `int w_execute(W_runtime *rt)`
 * Executes the runtime `rt`.
 */
int w_execute(W_runtime *rt);

/**
 * ## `int w_gosub(W_runtime *rt, const char *sub)`
 * Finds a subroutine named `sub` in the runtime, and executes it until a `RETURN` 
 * or `END` statement is encountered.
 *
 * It returns -1 if the subroutine couldn't be found, 0 if an error occurred, 
 * or 1 on success.
 */
int w_gosub(W_runtime *rt, const char *sub);

/**
 * ## `w_uint w_current_line(W_runtime *rt)`
 * Returns the last line executed in the runtime `rt`.
 *
 * It will return 0 if the bytecode was compiled without debug information (see `w_debug_info` above).
 */
w_uint w_current_line(W_runtime *rt);

/**
 * ## `int w_show_variables(W_runtime *rt, FILE *dest)`
 * Writes the contents of all the variables to `dest`; useful for debugging scripts.
 */
int w_show_variables(W_runtime *rt, FILE *dest);

/**
 * ## `int w_add_function(const char *name, W_function fun)`
 * Adds a function pointed to by `fun` under the name `name` to the
 * global list of functions that the interpreter can call.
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
 * ## `void w_init_stdlib()`
 * Adds all the built-in functions.
 */
void w_init_stdlib();

/**
 * ## `int w_is_string(W_value *val)`
 */
int w_is_string(W_value *val);

/**
 * ## `const char *w_as_string(W_runtime *rt, W_value *val)`
 */
const char *w_as_string(W_runtime *rt, W_value *val);

/**
 * ## `int w_is_number(W_value *val)`
 */
int w_is_number(W_value *val);

/**
 * ## `w_int w_as_number(W_runtime *rt, W_value *val)`
 */
w_int w_as_number(W_runtime *rt, W_value *val);

/**
 * ## `int w_return_val(W_runtime *rt, W_value *val)`
 */
int w_return_val(W_runtime *rt, W_value *val);

/**
 * ## `int w_return_number(W_runtime *rt, w_int num)`
 */
int w_return_number(W_runtime *rt, w_int num);

/**
 * ## `int w_return_stringl(W_runtime *rt, const char *str, size_t len)`
 */
int w_return_stringl(W_runtime *rt, const char *str, size_t len);

/**
 * ## `int w_return_string(W_runtime *rt, const char *str)`
 */
int w_return_string(W_runtime *rt, const char *str);

#endif