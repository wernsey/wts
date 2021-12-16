#ifndef BASIC_H
#define BASIC_H

/* Number of bytes reserved for code */
#define MAX_CODE		4096

/* Number of bytes reserved for string literals.
Each string literal consumes length+2 bytes */
#define MAX_CONST		4096

#define MAX_ROM  (MAX_CODE + MAX_CONST)

#define MAX_RAM		4096

typedef signed short b_int16;

typedef unsigned short b_ptr;

extern void (*b_error_fun)(const char *);

extern void (*b_out_string)(struct B_runtime *rt, const char *s);

extern char *(*b_in_string)(struct B_runtime *rt, char *s, int l);

int b_error(const char *fmt, ...);


/* TODO: Can be moved to basic.c */
typedef struct B_bytecode_header {	
	b_ptr code_offset;
	b_ptr meta_offset;
	b_ptr metasize;
} B_bytecode_header;

/* ditto */
typedef struct B_meta_header {
	b_ptr strings;
	b_ptr vars;
	b_ptr labels;
} B_meta_header;

/* Stores the code that has been compiled */
typedef struct B_bytecode {	
	unsigned char rom[MAX_ROM];
	b_ptr romsize;
} B_bytecode;

typedef struct B_runtime {
	
	const B_bytecode *bc;
	
	unsigned char ram[MAX_RAM];
	
} B_runtime;

int b_compile_string(B_bytecode *bc, const char *str);

int b_compile_file(B_bytecode *bc, FILE *file);

void b_show_info(B_bytecode *bc, FILE *dest);

int b_execute(const B_bytecode *bc, B_runtime *rt);

#endif