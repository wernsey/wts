#ifndef BASIC_H
#define BASIC_H

/* Number of bytes reserved for code */
#define MAX_CODE		4096

/* Number of bytes reserved for string literals.
Each string literal consumes length+2 bytes */
#define MAX_CONST		4096

#define MAX_ROM  (MAX_CODE + MAX_CONST)

#define MAX_RAM		4096

typedef signed short   w_int;
typedef unsigned short w_uint;

typedef unsigned short w_ptr;

extern int w_debug_info;

extern void (*w_error_fun)(const char *);

int w_error(const char *fmt, ...);

/* Stores the code that has been compiled */
typedef struct W_bytecode {	
	unsigned char rom[MAX_ROM];
	w_uint romsize;
} W_bytecode;

typedef enum {WV_NUM, WV_STR, WV_PTR} W_type;

typedef struct W_value {
	W_type type;
	union {
		w_int n;
		w_ptr	p;
		w_ptr	sp;
	} v;
} W_value;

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

int w_compile_string(W_bytecode *bc, const char *str);

int w_compile_file(W_bytecode *bc, FILE *file);

void w_show_info(W_bytecode *bc, FILE *dest);

int w_save_bytecode(const W_bytecode *bc, const char *filename);

int w_load_bytecode(W_bytecode *bc, const char *filename);

int w_init_runtime(W_runtime *rt, W_bytecode *bc);

int w_execute(W_runtime *rt);

int w_gosub(W_runtime *rt, const char *sub);

w_uint w_current_line(W_runtime *rt);

int w_show_variables(W_runtime *rt, FILE *dest);

typedef int (*W_function)(W_runtime *rt, int argc, W_value *argv);

int w_add_function(const char *name, W_function fun);

void w_init_stdlib();

const char *w_val_as_string(W_runtime *rt, W_value *val);

w_int w_val_as_number(W_runtime *rt, W_value *val);

int w_return_number(W_runtime *rt, w_int num);

int w_return_stringl(W_runtime *rt, const char *str, size_t len);

int w_return_string(W_runtime *rt, const char *str);

#endif