#ifndef WTS_H
#define WTS_H

/**
 *  WTS - What the script!?
 *  =======================
 *
 *  ![toc]
 *
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * C API
 * =====
 *
 * Definitions
 * -----------
 *
 * ### Constants
 *
 * These constants can be set when compiling the module to control some aspects of the
 * interpreter.
 *
 * * `W_MAX_CODE` - Number of bytes reserved for instructions in the bytecode.
 * * `W_MAX_CONST` - Number of bytes reserved for constants in the bytecode,
 *               like string literals, GOTO labels, variable names and line numbers.
 * * `W_MAX_ROM` - Number of bytes required for ROM: `W_MAX_CODE` + `W_MAX_CONST`
 * * `W_MAX_RAM` - Bytes of RAM available to the interpreter. The stack and variables
 *               are stored in a buffer of this size.
 * * `W_STR_SIZE` - Maximum size of strings that the interpreter can handle,
 *               as well as the size of the buffers that will hold strings during
 *               parsing.
 */

#define W_MAX_CODE     4096
#define W_MAX_CONST    4096
#define W_MAX_ROM      (W_MAX_CODE + W_MAX_CONST)
#define W_MAX_RAM      16384
#define W_STR_SIZE     256

/**
 * ### Typedefs
 *
 * `w_op_t`
 * :    Type for the _opcode_ part for each bytecode instruction.
 *      It should be at least two bytes to keep the instructions word aligned.
 *      For instructions with small operands, the high byte can contain the operand.
 * `w_int`
 * :    Signed integer
 * `w_uint`
 * :    Unsigned integer type
 * `w_ptr`
 * :    _Pointer_ type - an unsigned integer index into either the VM's ROM or RAM
 *
 * `typedef enum {WV_NUM, WV_DSTR, WV_CSTR, WV_ARR, WV_DICT, WV_CONS, WV_PTR} W_type`
 * :    Types of variables/constants stored in the interpreter.
 *
 *      `WV_NUM` is for numeric types.
 *
 *      `WV_DSTR` is for dynamic strings that are allocated in the interpreter's RAM and
 *      is managed by the garbage collector. `WV_CSTR` is for constant strings in the
 *      bytecode that are not garbage collected.
 *
 *      `WV_ARR` is used for array values.
 *
 *      `WV_DICT` is used for dictionary objects values.
 *
 *      `WV_CONS` is used internally to store lists.
 *
 *      `WV_PTR` is a pointer type that is only used internally (It is actually an
 *      index into either the interpreter's RAM or ROM, depending on context).
 */

#ifndef WTS_32BIT
#  define WTS_32BIT 0
#endif

typedef unsigned short  w_op_t;

#if WTS_32BIT
typedef signed int      w_int;
typedef unsigned int    w_uint;
typedef unsigned int    w_ptr;
typedef signed short    w_word;
#else
typedef signed short    w_int;
typedef unsigned short  w_uint;
typedef unsigned short  w_ptr;
#endif
#define WTS_UINT_MAX    ((w_uint)(~0))

typedef enum {WV_NUM, WV_DSTR, WV_CSTR, WV_ARR, WV_DICT, WV_CONS, WV_PTR} W_type;

/**
 * ### Structures
 *
 * #### `typedef struct W_bytecode W_bytecode`
 *
 * Stores the byte code that has been compiled.
 */
typedef struct W_bytecode {
    unsigned char rom[W_MAX_ROM];
    w_uint romsize;
} W_bytecode;

/**
 * #### `typedef struct W_value W_value`
 *
 * Variables and values stored in the VM
 */
typedef struct W_value {
    /* W_type type -> too many bytes on modern systems, so use w_uint instead. */
    w_uint type;
    union {
        w_int   n;
        w_ptr   p;
        w_ptr   sp;
        w_ptr   ap;
    } v;
} W_value;

/**
 * #### `enum W_rt_state`
 *
 * State the interpreter could be in:
 *
 * * `W_STATE_OK` - interpreter is ready
 * * `W_STATE_HALTED` - interpreter reached the end of a script
 * * `W_STATE_YIELDED` - interpreter is in a _yielded_ state.
 * * `W_STATE_PREEMPT` - interpreter was yielded because the script
 *        had too many instructions to execute. See the `max_cycles`
 *        member of `W_runtime`
 */
enum W_rt_state {
    W_STATE_OK = 0,
    W_STATE_HALTED,
    W_STATE_YIELDED,
    W_STATE_PREEMPT
};

/**
 * #### `typedef struct W_runtime W_runtime`
 *
 * Runtime data structure of the virtual machine.
 *
 * It has these members:
 */
typedef struct W_runtime {

    /** * `W_bytecode *bc` - the current bytecode being executed */
    W_bytecode *bc;

    /** * `unsigned char ram[W_MAX_RAM]` - the RAM of the virtual machine */
    unsigned char ram[W_MAX_RAM];

    unsigned char *code;
    char *meta;

    w_uint ncode;
    w_ptr bump, heap;

    W_value *variables;
    W_value *stack;

	W_value *globals;

    /** * `w_ptr sp, fp, bp, pc` - Stack pointer, frame pointer, base pointer and program counter registers of the VM */
    w_ptr sp, fp, bp, pc;

    /** * `enum W_rt_state state` - the state of the interpreter. See above. */
    enum W_rt_state state;

    /** * `w_uint max_cycles` - maximum number of cycles the interpreter should run */
    w_uint max_cycles;

} W_runtime;

/**
 * Global variables
 * ----------------
 *
 * * `extern int w_debug_info;`
 *
 * If non-zero (default) the compiler will add line number information.
 *
 * Line number information is required by the `w_current_line()` function
 * (described in the Handling errors subsection below) to provide accurate error
 * messages, but it increases the size of the bytecode slightly.
 */
extern int w_debug_info;

/**
 * * `extern int (*W_rand_fun)()`
 *
 * The function that will be used to generate random numbers for the
 * `RND()` built-in function. The default will just use `rand()` from
 * the C library.
 */
extern int (*W_rand_fun)();

/**
 * API functions
 * -------------
 *
 * ### Output functions
 *
 * * `typedef void (*W_output_fun)(const char *)`
 * * `extern W_output_fun w_print_fun`
 * * `extern W_output_fun w_error_fun`
 * * `int w_printf(const char *fmt, ...)`
 *
 * `w_print_fun` is a pointer to a function that will be used for
 * printing text. `w_error_fun` is a pointer to a function that
 * will be used for error reporting.
 *
 * WTS provides default implementations for `w_print_fun` and
 * `w_error_fun` that just writes the text to `stdout` and `stderr`
 * respectively.
 *
 * `w_printf` writes `printf`-style formatted text through
 * `w_print_fun`.
 *
 * `w_error_fun` is used by the the `w_error()` function described
 * in the Handling errors subsection
 */
typedef void (*W_output_fun)(const char *);
extern W_output_fun w_print_fun;
extern W_output_fun w_error_fun;

int w_printf(const char *fmt, ...);

/**
 * ### Compiling scripts to bytecode
 *
 * * `int w_compile_string(W_bytecode *bc, const char *str)`
 * * `int w_compile_file(W_bytecode *bc, FILE *file)`
 * * `int w_compile_custom(W_bytecode *bc, int (*get_char)(void *), void *data)`
 * * `void w_show_info(W_bytecode *bc)`
 * * `void w_details()`
 *
 * `w_compile_string`and `w_compile_file` compiles a script from a string `str`
 * or a file `file`, respectively, and stores the compiled bytecode in `bc`.
 *
 * `w_compile_custom` allows you to specify a custom function `get_char` to load
 * the script from an arbitrary source. This `get_char` function will be called
 * with the `data` parameter by the parser every time it needs a character from
 * the script. The `get_char` function should return 0 when it reaches the end of
 * the script.
 *
 * `w_compile_string`and `w_compile_file` actually uses `w_compile_custom` internally
 * so you can look at their implementations to see how to use `w_compile_custom`.
 *
 * They return 1 on success and 0 on failure, in which case the error message
 * would be written through `w_error()`.
 *
 * `w_show_info` writes information about compiled bytecode through `w_print_fun`.
 *
 * `w_details` writes information about the interpreter through `w_print_fun`. It is
 * mostly internal information about how the interpreter was compiled for development
 * purposes.
 */
int w_compile_string(W_bytecode *bc, const char *str);
#ifdef EOF /* is <stdio.h> #included? */
int w_compile_file(W_bytecode *bc, FILE *file);
#endif
int w_compile_custom(W_bytecode *bc, int (*get_char)(void *), void *data);

void w_show_info(W_bytecode *bc);

void w_details();

/**
 * ### Saving and loading bytecode
 *
 * * `int w_save_bytecode(const W_bytecode *bc, const char *filename)`
 * * `int w_load_bytecode(W_bytecode *bc, const char *filename)`
 *
 * `w_save_bytecode` saves a bytecode object `bc` to a file named `filename`.
 *
 * `w_load_bytecode` loads bytecode from a file named `filename` into `bc`.
 *
 * Both returns 1 on success and 0 on failure, in which case an error message
 * would be written through `w_error()`.
 */
int w_save_bytecode(const W_bytecode *bc, const char *filename);
int w_load_bytecode(W_bytecode *bc, const char *filename);

/**
 * ### Executing a script
 * These functions are used to execute the bytecode:
 *
 * * `int w_init_runtime(W_runtime *rt, W_bytecode *bc)`
 * * `int w_execute(W_runtime *rt)`
 * * `int w_yield(W_runtime *rt)`
 * * `int w_yielded(W_runtime *rt)`
 * * `int w_resume(W_runtime *rt)`
 * * `int w_show_variables(W_runtime *rt)`
 * * `const char *w_get_ram(W_runtime *rt, w_ptr *size)`
 * * `void w_set_ram(W_runtime *rt, const char *ram, w_ptr size)`
 *
 * A `W_runtime` object is required to store the variables and stack and
 * of the virtual machine. It is initialised through `w_init_runtime`, which
 * also takes the bytecode `bc`
 *
 * `w_execute` then runs the bytecode. It returns 1 if the script ran to completion,
 * or 0 if an error occured.
 *
 * It returns -1 if the subroutine couldn't be found, 0 if an error occurred,
 * or 1 on success.
 *
 * `w_show_variables` will print the names and values of all the variables in
 * the runtime through the print function `w_print_fun`.
 *
 * `w_get_ram` retrieves a pointer to the VM's ram. The `size` parameter will contain
 * the size of the memory. `w_set_ram` fills the VM's memory with the bytes pointed to
 * by the `ram` parameter. These functions can be used to save and restore the
 * state of the VM
 *
 * Care must be taken because it doesn't concern itself with the state of the other
 * VM registers.
 */
int w_init_runtime(W_runtime *rt, W_bytecode *bc);

int w_execute(W_runtime *rt);

int w_yield(W_runtime *rt);

int w_yielded(W_runtime *rt);

int w_resume(W_runtime *rt);

int w_show_variables(W_runtime *rt);

const unsigned char *w_get_ram(W_runtime *rt, w_ptr *size);

void w_set_ram(W_runtime *rt, const unsigned char *ram, w_ptr size);

/**
 * ### Calling functions in a script
 *
 * * `typedef struct W_caller W_caller`
 * * `int w_start_call(W_runtime *rt, const char *func, W_caller *caller)`
 * * `W_value *w_push(W_runtime *rt)`
 * * `void w_call_restore(W_runtime *rt, W_caller *caller)`
 * * `int w_do_call(W_runtime *rt, W_caller *caller)`
 * * `int w_call(W_runtime *rt, const char *func, const char *argspec, ...)`
 * * `int w_calla(W_runtime *rt, const char *func, int argc, W_value *argv)`
 *
 * `w_start_call()` gets the interpreter ready to execute a call. It searches
 * the bytecode loaded into `rt` for a function named `func` and saves the
 * registers into the structure pointed to by `caller`.
 *
 * The next step is to push all the parameters for the func onto the stack.
 * `w_push()` will push a parameter with value 0 onto the stack. You can change
 * this value to the actual value of the argument.
 *
 * When the parameters have been pushed, use `w_do_call()` to execute the func.
 *
 * `w_call_restore()` restores the registers. It is called by `w_do_call()`
 * automatically, so doesn't need to be called under normal circumstances. It is
 * provided to abort the call if an error condition occurs while pushing the
 * arguments onto the stack.
 *
 * `w_call()` and `w_calla()` are convenience functions that wrap around these
 * functions to simplify calling functions.
 *
 */

typedef struct W_caller {
    w_ptr dest, is_bif;
    w_ptr savsp, savbp, savfp, savpc;
} W_caller;

int w_start_call(W_runtime *rt, const char *func, W_caller *caller);

W_value *w_push(W_runtime *rt);

/* TODO: Document these... */
W_value *w_push_value(W_runtime *rt, W_value *val);

W_value *w_push_string(W_runtime *rt, const char *str);

W_value *w_push_number(W_runtime *rt, w_int num);

W_value *w_pop(W_runtime *rt);

/* w_dim() and w_dict() actually belong with w_push() */

void w_call_restore(W_runtime *rt, W_caller *caller);

int w_do_call(W_runtime *rt, W_caller *caller);

int w_call(W_runtime *rt, const char *func, const char *argspec, ...);

int w_calla(W_runtime *rt, const char *func, int argc, W_value *argv);

/**
 * ### Manipulating variables in the interpreter
 *
 * * `int w_value_cmp(W_runtime *rt, const W_value *p, const W_value *q)`
 *
 * `w_value_cmp` compares two `W_value` objects in the interpreter. It returns 0 if the two
 * values are the same, a positive integer if `a` comes _after_ `b` and a negative integer
 * if `a` comes _before_ `b`
 *
 * #### Getting variables from the interpreter
 *
 * These functions searches the runtime `rt` for a global variable named `name`:
 *
 * * `W_value *w_get_variable(W_runtime *rt, const char *name)`
 * * `const char *w_get_variable_string(W_runtime *rt, const char *name, char buffer[], unsigned int bufsize)`
 * * w_int w_get_variable_number(W_runtime *rt, const char *name)`
 *
 * `w_get_variable()` finds the global variable, pushes it onto the stack and returns a
 *
 * `w_get_variable_string` uses `w_get_variable()` to find a variable, then pops it off the
 * stack as a string value.
 *
 * The result is copied to `buffer`. The size of `buffer` is passed through `bufsize`.
 * It must have at least `W_STR_SIZE+1` bytes to ensure it will be able to hold any
 * string in the interpreter.
 *
 * `w_get_variable_number()`uses `w_get_variable()` to find a variable, then pops it off the
 * stack as a numeric value.
 */
int w_value_cmp(W_runtime *rt, W_value *p, W_value *q);

W_value *w_get_variable(W_runtime *rt, const char *name);
const char *w_get_variable_string(W_runtime *rt, const char *name);
w_int w_get_variable_number(W_runtime *rt, const char *name);

/**
 * ####  Setting variables in the interprter
 *
 * These functions are used to set the value of a variable named `name` in a runtime:
 *
 * * `int w_set_variable(W_runtime *rt, const char *name)`
 * * `int w_set_variable_stringl(W_runtime *rt, const char *name, const char *str, unsigned int len)`
 * * `int w_set_variable_string(W_runtime *rt, const char *name, const char *str)`
 * * `int w_set_variable_number(W_runtime *rt, const char *name, w_int num)`
 *
 * `w_set_variable()` pops a value off the top of the stack and
 * assigns its value to the global
 *
 * The other versions pushes a value on the stack and then calls
 * `w_set_variable()`.
 *
 * (It needs to use the stack like this so that the garbage collector
 * can track the objects during the operation)
 *
 * They return 1 on success, -1 if the variable is not available in the runtime,
 * and 0 on error.
 */
int w_set_variable(W_runtime *rt, const char *name);
int w_set_variable_stringl(W_runtime *rt, const char *name, const char *str, unsigned int len);
int w_set_variable_string(W_runtime *rt, const char *name, const char *str);
int w_set_variable_number(W_runtime *rt, const char *name, w_int num);

/**
 * ### Adding functions to the interpreter
 *
 * These functions can be used to add _built-in functions_ to the interpreter that
 * can be called from scripts:
 *
 * * `int w_add_function(const char *name, W_function fun)`
 * * `void w_init_stdlib()`
 *
 * `w_add_function` registers a function pointed to by `fun` under the name `name`
 * in the list of functions that the interpreter can call.
 *
 * The function `fun` must match the following prototype:
 *
 * ```
 * typedef int (*W_function)(W_runtime *rt, int argc, W_value *argv)
 * ```
 *
 * where `rt` will be the runtime from which the function is called,
 * `argc` is the number of arguments passed, and `argv` is an array of all
 * the arguments passed to the function.
 *
 * The function should return 1 on success, or 0 on failure, in which case
 * the interpreter will halt.
 *
 * `w_init_stdlib` registers the functions of WTS' standard library.
 * See section Standard functions for the functions' details.
 */
typedef int (*W_function)(W_runtime *rt, int argc, W_value *argv);

int w_add_function(const char *name, W_function fun);

void w_init_stdlib(void);

/**
 * #### Getting function arguments
 *
 * * `const char *w_as_string_cvrt(W_runtime *rt, const W_value *val)`
 * * `const char *w_as_string(W_runtime *rt, W_value *val)`
 * * `w_int w_as_number(W_runtime *rt, W_value *val)`
 *
 * `w_as_string_cvrt` retrieves a value as a null terminated C-string. If the value is a number
 * it will convert the value to a string if it is a number.
 *
 * `w_as_string` will return the string value of a variable if it is a string type. If
 * the value is not a string, it will return "".
 *
 * > [!WARNING]
 * > These functions return a pointer to memory inside the interpreter's RAM. If the
 * > pointer isn't used immediately it is better to make a copy of the string, because
 * > the garbage collector might scramble it if it moves object around in memory (functions
 * > like `w_return_string` or `w_return_alloc` might trigger the garbage collector).
 *
 * `w_as_number` retrieves a value as a `w_int` number.
 */
const char *w_as_string_cvrt(W_runtime *rt, W_value *val);
const char *w_as_string(W_runtime *rt, const W_value *val);
w_int w_as_number(W_runtime *rt, const W_value *val);

/**
 * #### Checking types
 *
 * * `int w_is_string(W_value *val)`
 * * `int w_is_number(W_value *val)`
 * * `int w_is_array(W_value *val)`
 * * `int w_is_dict(W_value *val)`
 * * `int w_is_true(W_runtime *rt, const W_value *val)`
 *
 * `w_is_number` returns 1 if the value `val` is a string (`WV_DSTR` or `WV_CSTR`),
 * `w_is_number` returns 1 if `val` is a number (`WV_NUM`), `w_is_array` returns
 * 1 if it is an array (`WV_ARR`) and `w_is_dict` returns 1 if it is a dictionary.
 *
 * All of them return 0 if the value is not the specific type.
 *
 * `w_is_true` returns true if its `val` argument is _truthy_ according to
 * WTS' rules: the number 0, the empty string `""`, an empty array `[]` or
 * an empty dict `{}` are false; Any other values are true.
 */
int w_is_string(W_value *val);
int w_is_number(W_value *val);
int w_is_array(W_value *val);
int w_is_dict(W_value *val);

int w_is_true(W_runtime *rt, const W_value *val);

/**
 * #### Array API
 *
 * * `W_value *w_dim(W_runtime *rt, unsigned int len)`
 * * `w_uint w_array_len(W_runtime *rt, W_value *arrayv)`
 * * `W_value *w_array_get(W_runtime *rt, W_value *arrayv, w_uint elem)`
 * * `int w_array_set(W_runtime *rt, w_uint elem)`
 */
W_value *w_dim(W_runtime *rt, unsigned int len);
w_uint w_array_len(W_runtime *rt, W_value *arrayv);
W_value *w_array_get(W_runtime *rt, W_value *arrayv, w_uint elem);
int w_array_set(W_runtime *rt, w_uint elem);


/**
 * #### Dicts API
 *
 * * `W_value *w_dict(W_runtime *rt, unsigned int icapacity)`
 * * `W_value *w_dict_get(W_runtime *rt, const char *key)`
 * * `int w_dict_set(W_runtime *rt, const char *key)`
 */
W_value *w_dict(W_runtime *rt, unsigned int icapacity);
W_value *w_dict_get(W_runtime *rt, const char *key);
int w_dict_set(W_runtime *rt, const char *key);

/**
 * #### Setting the return value
 *
 * The return value of functions is stored in a variable at
 * position 0. The functions in this section can be used to
 * manipulate that variable.
 *
 * * `int w_return_val(W_runtime *rt, const W_value *val)`
 * * `int w_return_number(W_runtime *rt, w_int num)`
 * * `int w_return_stringl(W_runtime *rt, const char *str, unsigned int len)`
 * * `int w_return_string(W_runtime *rt, const char *str)`
 * * `char *w_return_alloc(W_runtime *rt, unsigned int len)`
 * * `W_value *w_get_return(W_runtime *rt)`
 *
 * `w_return_val` sets the return value of a function to a `W_value`.
 * `w_return_number` sets it to a number. `w_return_stringl` and
 * `w_return_string` sets it to a string value - the first form is for
 * when the length is known, the second will compute the length.
 *
 * `w_return_alloc` allocates `len` bytes for a string return
 * value, but doesn't fill it. It returns `NULL` on error.
 *
 * `w_get_return` returns a pointer to where the return value is stored
 * in the runtime
 */
int w_return_val(W_runtime *rt, const W_value *val);
int w_return_number(W_runtime *rt, w_int num);
int w_return_stringl(W_runtime *rt, const char *str, unsigned int len);
int w_return_string(W_runtime *rt, const char *str);
char *w_return_alloc(W_runtime *rt, unsigned int len);

W_value *w_get_return(W_runtime *rt);

/**
 * #### Handling errors
 *
 * Built-in functions can use these functions to handle errors:
 *
 * * `int w_error(const char *fmt, ...)`
 * * `w_uint w_current_line(W_runtime *rt)`
 *
 * `w_error` writes an error message through `w_error_fun`. It always returns 0.
 *
 * `w_current_line` finds the number of the last line executed in the runtime `rt`
 * from the line number information in the bytecode. It will return 0 if the bytecode
 * was compiled without debug information (see `w_debug_info` above).
 *
 * An error in a built-in function is typically handled by this pattern:
 * ```
 * if(error_occurred)
 *     return w_error("%u: some error message", w_current_line(rt));
 * ```
 */
int w_error(const char *fmt, ...);
w_uint w_current_line(W_runtime *rt);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif
