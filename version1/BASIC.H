#ifndef BASIC_H
#define BASIC_H

/* Number of bytes reserved for code */
#define MAX_CODE		4096

/* Number of bytes reserved for string literals.
Each string literal consumes length+2 bytes */
#define MAX_CONST		4096

/* Maximum number of bytes used for strings in runtime. */
#define MAX_STRING		4096

/* Maximum number of variables in the program */
#define MAX_VARIABLES	32

/* Total slots allocated for variables and arrays */
#define MAX_SPACE		256

/* Maximum number of data elements that can be 
handled in DATA statements.
Strings in DATA statements consume additional space 
in the const strings memory as well */
#define MAX_DATA		128

/* Maximum number of nested subroutine calls */
#define MAX_SUB			4

/* Maximum number of nested FOR loops */
#define MAX_FOR			4

/* There was a time when I used unsigned shorts for some stuff,
but in the end I decided that there wasn't going to be more than
35000 of anything in the interpreter, so using signed shorts 
simplified some things */
typedef signed short b_int16;

/* Types of variables that might be */
enum B_vtype {BT_INT, BT_STR, BT_NARR, BT_SARR, BT_UNKN};

struct B_variable {
	b_int16 name;
	enum B_vtype type;
	unsigned char size;
	b_int16 offset;
};

struct B_line_tracker {
	b_int16 pos;
	b_int16 offset;
};

/* Stores the code that has been compiled */
struct B_bytecode {
	
	/* Storage for code */
	unsigned char code[MAX_CODE];
	b_int16 ncode;

	/* Storage for string literals */
	char strings[MAX_CONST];
	b_int16 nstrings;

	/* Tracks the variables in a program */
	struct B_variable variables[MAX_VARIABLES];
	b_int16 nvars;
	
	/* Total space allocated for variables and arrays */
	b_int16 alloc;
	
	/* Tracks the DATA statements in the program */
	b_int16 data[MAX_DATA];
	b_int16 ndata;
};

struct B_runtime {
	
	const struct B_bytecode *bc;
	
	/* The current position in the program.
	(an index into B_bytecode::code[]) */
	b_int16 pos;
	
	/* Last line number encountered, for error reporting */
	struct B_line_tracker line;
	
	/* The symbol at `B_bytecode::code[pos]` */
	unsigned char sym;
	
	/* The previous value of `sym` */
	unsigned char last_sym;
	
	/* The operand that's associated with `last_sym` */
	union {
		b_int16 n;
		const char *s;
	} operand;
	
	/* "RAM" for variables: */
	b_int16 vram[MAX_SPACE];
	
	/* "RAM" for strings: */
	char sram[MAX_STRING];
	b_int16 stra;
	
	/* Stack for subroutines.
	The current `pos` is pushed by a GOSUB and popped by a RETURN */
	struct {
		b_int16 pos;
		struct B_line_tracker line;
	} substk[MAX_SUB];
	unsigned char sublvl;
		
	/* Stack for tracking FOR loops.
	On the FOR statement, a value is pushed onto the stack;
	On the NEXT statement, the program either goes back to the
	FOR statement, or pops the stack if it's done.
	*/
	struct {
		b_int16 var, end, step, sign; 
		b_int16 pos;
	} forstk[MAX_FOR];
	unsigned char forlvl;
	
	/* Postion in `B_bytecode::data[]`; incremented each `READ` */
	b_int16 rindex;
	
	/* some space to store error messages and so on */
	char temp[32];
	
	/* User data - a pointer to anything that may be useful 
	in the embedding program */
	void *udata;
};

/* Value that is either a string or an integer, for passing
arguments to external functions */
struct B_variant {
	enum B_vtype type;
	union {
		char *s;
		b_int16 n;
	} v;
};

/* Function that processes error messages.
The default one just writes the error to `stderr` */
extern void (*b_error_fun)(const char *);

/* Function used by PRINT to write output.
The default just wraps around fputs(s, stdout);
*/
extern void (*b_out_string)(struct B_runtime *rt, const char *s);

/* Function used by INPUT to read a line of text.
The default just wraps around fgets(s, l, stdin);
*/
extern char *(*b_in_string)(struct B_runtime *rt, char *s, int l);

/* Function to print formatted error messages through `b_error_fun` */
int b_error(const char *fmt, ...);

int b_compile_string(struct B_bytecode *bc, const char *str);

int b_compile_file(struct B_bytecode *bc, FILE *f);

int b_decompile(const struct B_bytecode *bc, FILE *f);

void b_show_info(const struct B_bytecode *bc, FILE *dest);

int b_save_bytecode(const struct B_bytecode *bc, const char *filename);

int b_load_bytecode(struct B_bytecode *bc, const char *filename);

void b_init_runtime(struct B_runtime *rt, const struct B_bytecode *bc);

int b_eval(struct B_runtime *rt);

int b_show_variables(struct B_runtime *rt, FILE *dest);

typedef int (*B_ext_function)(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc);

int b_register_ext_fun(const char *name, B_ext_function fun);

int b_register_std_funs( void );

int b_verify_args(struct B_runtime *rt, const char *fmt, b_int16 argc, struct B_variant argv[], const char *name);

/* TODO: This should be static, but I need to test it properly */
int gc_strings(struct B_runtime *rt);

#endif
