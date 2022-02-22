/*

WTS - What The Script!?

*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <ctype.h>
#include <assert.h>

#include "wts.h"

/* I'll keep the code that helps me debug the GC
around for a while longer, given its complexity */
#define DEBUG_GC

/* Size of the buffer that will hold string constants and
identifiers during parsing */
#define LEXEME_SIZE	256

/* Version number written to the bytecode file */
#define FILE_VERSION 1

/* I like to have the parser object a local variable of the `compile_pass()` function
to keep things nicely reentrant, but some compilers don't like allocating such large
large objects on the stack, so define this to make it a static global variable. */
#define GLOBAL_PARSER

int w_debug_info = 1;

typedef struct W_bytecode_header {
	w_ptr code_offset;
	w_uint code_size;
	w_ptr meta_offset;
	w_uint meta_size;
} W_bytecode_header;

typedef struct W_meta_header {
	w_ptr strings;
	w_ptr vars;
	w_uint nvars;
	w_ptr labels;
	w_ptr lines;
} W_meta_header;

#define MAX_FUNCTIONS	32
/* This could be reentrant */
static struct function {
	const char *name;
	W_function fun;
} functions[MAX_FUNCTIONS];
static w_uint num_functions = 0;

int w_add_function(const char *name, W_function fun) {
	struct function *f;
	if(num_functions == MAX_FUNCTIONS)
		return 0;
	f = &functions[num_functions++];
	f->name = name;
	f->fun = fun;
	return 1;
}

#define REAL_ADDR(area,ptr) ((void*)&area[ptr])

#define GET_OPERAND(code, addr) ((void *)&code[addr + 1])

static w_ptr next_instruction(unsigned char *code, w_ptr addr);

static void default_error_fun(const char *e) {
	fprintf(stderr, "error: %s\n", e);
}

void (*w_error_fun)(const char *) = default_error_fun;

int w_error(const char *fmt, ...) {
    char buffer[256];
	va_list arg;
    va_start(arg, fmt);
    vsprintf(buffer, fmt, arg);
    va_end(arg);
	assert(strlen(buffer) < 256);
	w_error_fun(buffer);
	return 0;
}

/* Case insensitive strcmp() */
static int my_stricmp(const char *p, const char *q) {
	for(;*p && tolower(*p) == tolower(*q); p++, q++);
	return tolower(*p) - tolower(*q);
}

struct input_reader {
	int (*get_char)(struct input_reader *);
	void (*unget_char)(struct input_reader *);
};

struct string_input_reader {
	struct input_reader reader;
	const char *program;
	int pos;
};

struct file_input_reader {
	struct input_reader reader;
	FILE *file;
	int c;
};

enum TokenType {
	TT_ERROR = -1,
	TT_EOF = 0,

	TT_END, TT_NEWLINE,
    TT_INT, TT_STR,
    TT_ID, TT_FUNCTION,
    TT_GOTO, TT_GOSUB, TT_RETURN,
    TT_IF, TT_THEN, TT_ELSE,
    TT_FOR, TT_TO, TT_STEP, TT_NEXT,
    TT_AND, TT_OR, TT_NOT,
	TT_MOD,
    TT_NEQ, TT_LE, TT_GE,
};

static struct Keyword {
	const char *name;
	int token;
} keywords[] = {
	/* This list needs to stay sorted for the bsearch to work */
	{"AND", TT_AND},
	{"ELSE", TT_ELSE},
	{"END", TT_END},
	{"GOSUB", TT_GOSUB},
	{"GOTO", TT_GOTO},
	{"IF", TT_IF},
	{"MOD", TT_MOD},
	{"NEXT", TT_NEXT},
	{"NOT", TT_NOT},
	{"OR", TT_OR},
	{"RETURN", TT_RETURN},
	{"STEP", TT_STEP},
	{"THEN", TT_THEN},
	{"TO", TT_TO},
	{NULL, 0}
};

static int kw_cmp(const void *ap, const void *bp) {
	const struct Keyword *a = ap, *b = bp;
	return strcmp(a->name, b->name);
}

static int str_reader_get_char(struct input_reader *reader) {
	struct string_input_reader *sir = (struct string_input_reader*)reader;
	return sir->program[sir->pos++];
}

static void str_reader_unget_char(struct input_reader *reader) {
	struct string_input_reader *sir = (struct string_input_reader*)reader;
	if(sir->pos > 0)
		sir->pos--;
}

static struct input_reader *init_string_reader(struct string_input_reader *sir, const char *program) {
	assert(program);
	sir->reader.get_char = str_reader_get_char;
	sir->reader.unget_char = str_reader_unget_char;
	sir->program = program;
	sir->pos = 0;
	return (struct input_reader*)sir;
}

static int file_reader_get_char(struct input_reader *reader) {
	struct file_input_reader *fir = (struct file_input_reader*)reader;
	fir->c = fgetc(fir->file);
	if(fir->c == EOF)
		return '\0';
	return fir->c;
}

static void file_reader_unget_char(struct input_reader *reader) {
	struct file_input_reader *fir = (struct file_input_reader*)reader;
	ungetc(fir->c, fir->file);
}

static struct input_reader *init_file_reader(struct file_input_reader *fir, FILE *file) {
	assert(file);
	fir->reader.get_char = file_reader_get_char;
	fir->reader.unget_char = file_reader_unget_char;
	fir->file = file;
	fir->c = '\0';
	return (struct input_reader*)fir;
}

typedef enum {
	I_NOP, I_END,
	I_PUSHN, I_PUSHS, /* Push Literal */
	I_PUSHN_B, I_PUSHS_B, /* Push Literal, operand is a byte */
	I_PUSHV, /* Push Variable */
	I_PUSHV_B,
	I_POPV, /* Pop Variable */
	I_POPV_B,
	I_GOTO, I_GOSUB, I_RET,
	I_JMP, I_JZ,
	I_CALL,
	I_CALL_B,
	I_ADD, I_SUB, I_MUL, I_DIV, I_MOD, I_CAT,
	I_AND, I_OR, I_NOT,
	I_CMPEQ, I_CMPLT, I_CMPLE,
} Instruction;

typedef struct W_variable_meta {
	w_ptr name;
	w_ptr index;
	w_ptr next;
} W_variable_meta;

typedef struct W_string_head {
	unsigned char len;
	unsigned char pad; /* padding byte */
	w_ptr next;
} W_string_head;

typedef struct W_label {
	w_ptr name;
	w_ptr dest;
	w_ptr next;
} W_label;

typedef struct W_line_number {
	w_uint line;
	w_ptr dest;
	w_ptr next;
} W_line_number;

typedef struct parser {

	struct input_reader *reader;

	w_uint line, prev_line, emit_line;

	char lexemes[2][LEXEME_SIZE + 1];
	int clexeme;

	char *lexeme;
	w_int lpos;

	w_int fun_index, last_fun;

	/* Storage for code */
	unsigned char code[MAX_CODE];
	w_uint ncode;

	unsigned char last_code;

	/* Storage for string literals
	and other constant meta */
	char meta[MAX_CONST];
	w_uint meta_size;

	w_ptr strings;
	w_ptr vars;
	w_ptr labels;
	w_ptr lines;

	w_uint nvars;

	int token, last_token;

} Parser;

static int get_char(Parser *parser) {
	struct input_reader *reader = parser->reader;
	return reader->get_char(reader);
}

static void unget_char(Parser *parser) {
	struct input_reader *reader = parser->reader;
	reader->unget_char(reader);
}

static w_ptr const_alloc(Parser *parser, w_uint size) {
	w_ptr ptr = parser->meta_size;
	if(size & 0x01) size++;
	if(ptr + size > MAX_CONST)
		return w_error("out of const space");
	parser->meta_size += size;
	return ptr;
}

#define EMIT_ERROR 0xFFFF

static w_ptr emit_code(Parser *parser, unsigned char code) {
	w_ptr addr = parser->ncode;
	if(parser->ncode >= MAX_CODE) {
		w_error("%u: insufficient code space", parser->line);
		return EMIT_ERROR;
	}
	parser->code[parser->ncode++] = code;
	parser->last_code = code;
	if(w_debug_info && parser->prev_line != parser->emit_line) {
		W_line_number *line;
		w_ptr line_ptr = const_alloc(parser, sizeof *line);
		if(!line_ptr) return 0;
		line = REAL_ADDR(parser->meta, line_ptr);
		line->line = parser->prev_line;
		line->dest = addr;
		line->next = parser->lines;
		parser->lines = line_ptr;
		parser->emit_line = parser->prev_line;
	}
	return addr;
}

static w_ptr emit_number(Parser *parser, w_int number) {
	w_ptr addr = parser->ncode;
	if(parser->ncode + sizeof(number) > MAX_CODE) {
		w_error("%u: insufficient code space", parser->line);
		return EMIT_ERROR;
	}
	*((w_int *)(parser->code + parser->ncode)) = number;
	parser->ncode += sizeof(number);
	return addr;
}

static w_ptr emit_pointer(Parser *parser, w_ptr ptr) {
	w_ptr addr = parser->ncode;
	if(parser->ncode + sizeof(ptr) > MAX_CODE) {
		w_error("%u: insufficient code space", parser->line);
		return EMIT_ERROR;
	}
	*((w_ptr *)(parser->code + parser->ncode)) = ptr;
	parser->ncode += sizeof(ptr);
	return addr;
}

static w_ptr emit_string(Parser *parser, const char *str, unsigned char len) {
	W_string_head *head;

	w_ptr addr = const_alloc(parser, sizeof(struct W_string_head) + len + 1), p;
	if(!addr)
		return EMIT_ERROR;
	head = REAL_ADDR(parser->meta, addr);
	head->len = len;
	head->next = parser->strings;
	p = addr + sizeof(struct W_string_head);
	strncpy(REAL_ADDR(parser->meta, p), str, len);
	parser->meta[p + len] = '\0';

	parser->strings = addr;

	return addr;
}

static w_ptr intern_string(Parser *parser, const char *str, unsigned char len) {
	w_ptr a = parser->strings;
	while(a) {
		W_string_head *head = REAL_ADDR(parser->meta, a);
		char *dstr = REAL_ADDR(parser->meta, a + sizeof(struct W_string_head));
		if(len == head->len && !strcmp(str, dstr))
			return a;
		a = head->next;
	}
	return emit_string(parser, str, len);
}

#define EMIT_CODE(P, code) do{if(emit_code(P, code) == EMIT_ERROR) return 0;}while(0)
#define EMIT_NUMBER(P, number) do{if(emit_number(P, number) == EMIT_ERROR) return 0;}while(0)
#define EMIT_POINTER(P, ptr) do{if(emit_pointer(P, ptr) == EMIT_ERROR) return 0;}while(0)
#define EMIT_STRING(P, str, len) do{if(emit_string(P, str, len) == EMIT_ERROR) return 0;}while(0)
#define INTERN_STRING(P, str, len) do{if(intern_string(P, str, len) == EMIT_ERROR) return 0;}while(0)

static w_ptr get_variable(Parser *parser, const char *name) {
	w_ptr varptr = parser->vars;
	W_variable_meta *var;
	while(varptr) {
		const char *vname;
		var = REAL_ADDR(parser->meta, varptr);
		vname = REAL_ADDR(parser->meta, var->name + sizeof(struct W_string_head));
		if(!strcmp(vname, name))
			return varptr;
		varptr = var->next;
	}

	varptr = const_alloc(parser, sizeof(struct W_variable_meta));
	if(!varptr) return 0;
	var = REAL_ADDR(parser->meta, varptr);
	var->name = intern_string(parser, name, strlen(name));
	if(var->name == EMIT_ERROR) return 0;

	var->index = parser->nvars;
	parser->nvars++;

	var->next = parser->vars;
	parser->vars = varptr;

	return varptr;
}

static w_ptr set_label(Parser *parser, w_ptr name, w_ptr dest) {
	W_label *label;
	w_ptr label_ptr = const_alloc(parser, sizeof *label);
	if(!label_ptr) return 0;
	label = REAL_ADDR(parser->meta, label_ptr);
	label->name = name;
	label->dest = dest;
	label->next = parser->labels;
	parser->labels = label_ptr;
	return label_ptr;
}

/* Operators recognised by the lexer */
#define OPERATORS "+-*/&()=<>,;:"

static int get_token(Parser *parser) {
	int c, i, k;

	do {
		c = get_char(parser);
		if(!c) return TT_EOF;
	} while(strchr(" \t\r", c));

	if(c == '\n') {
		parser->line++;
		return TT_NEWLINE;
	} else if(c == '#') {
		do {
			c = get_char(parser);
		} while(c && c != '\n');
		if(!c) return TT_EOF;
		parser->line++;
		return TT_NEWLINE;
	} else if(strchr(OPERATORS, c)) {
		if(c == '<') {
			k = get_char(parser);
			if(k == '>')
				return TT_NEQ;
			else if(k == '=')
				return TT_LE;
			else
				unget_char(parser);
		} else if(c == '>') {
			k = get_char(parser);
			if(k == '=')
				return TT_GE;
			else
				unget_char(parser);
		}
		return c;
	} else if(isdigit(c)) {
		parser->lpos = 0;
		while(isdigit(c)) {
			if(parser->lpos >= LEXEME_SIZE) {
				w_error("%u: token too big", parser->line);
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = c;
			c = get_char(parser);
		}
		unget_char(parser);
		parser->lexeme[parser->lpos] = '\0';
		return TT_INT;
	} else if(isalpha(c)) {
		struct Keyword key, *kw;
		parser->lpos = 0;
		while(isalnum(c) || c == '$') {
			if(parser->lpos >= LEXEME_SIZE) {
				w_error("%u: token too big", parser->line);
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = (c >= 'a' && c <= 'z') ? c & ~32 : c;
			c = get_char(parser);
		}
		unget_char(parser);
		parser->lexeme[parser->lpos] = '\0';
		key.name = parser->lexeme;

		/*void *bsearch(const void *_key, const void *_base, size_t _nmemb, size_t _size,
								int (*_compar)(const void *, const void *));*/

		kw = bsearch(&key, keywords, sizeof(keywords)/sizeof(keywords[0]) - 1, sizeof(struct Keyword), &kw_cmp);
		if(kw)
			return kw->token;
		for(i = 0; i < num_functions; i++) {
			if(!my_stricmp(parser->lexeme, functions[i].name)) {
				parser->fun_index = i;
				return TT_FUNCTION;
			}
		}
		return TT_ID;
	} else if(c == '"' || c == '\'') {
		int term = c;
		parser->lpos = 0;
		c = get_char(parser);
		while(c != term) {
			if(!c || c == '\n' || c == EOF) {
				w_error("%u: unterminated string constant", parser->line);
				return TT_ERROR;
			}
			if(parser->lpos >= LEXEME_SIZE) {
				w_error("%u: token too big", parser->line);
				return TT_ERROR;
			}
			if(c == '\\') {
				c = get_char(parser);
				if(!c || c == '\n' || c == EOF) {
					w_error("%u: unterminated string constant", parser->line);
				return TT_ERROR;
				}
				switch(c) {
					case 'n' : parser->lexeme[parser->lpos++] = '\n'; break;
					case 'r' : parser->lexeme[parser->lpos++] = '\r'; break;
					case 't' : parser->lexeme[parser->lpos++] = '\t'; break;
					default : parser->lexeme[parser->lpos++] = c; break;
				}
			} else {
				parser->lexeme[parser->lpos++] = c;
			}
			c = get_char(parser);
		}
		parser->lexeme[parser->lpos] = '\0';
		return TT_STR;
	}
	w_error("%u: unexpected token %d '%c'", parser->line, c, c);
	return TT_ERROR;
}

#define peek(P, s) ((P)->token == (s))

static int next_sym(Parser *parser) {
	parser->last_token = parser->token;
	parser->prev_line = parser->line;
	parser->last_fun = parser->fun_index;

	parser->token = get_token(parser);

	parser->clexeme = (parser->clexeme + 1) & 0x1;
	parser->lexeme = parser->lexemes[parser->clexeme];

	return parser->token;
}

static int accept(Parser *parser, unsigned char s) {
    if (parser->token == s) {
		if(next_sym(parser) == TT_ERROR) return 0;
        return 1;
    }
    return 0;
}

static int expect(Parser *parser, unsigned char s) {
    if (accept(parser, s))
		return 1;

	if(parser->token == TT_ERROR) return 0;
	if(s > ' ')
		w_error("%u: %c expected", parser->line, s);
	else if(s == TT_ID)
		w_error("%u: identifier expected", parser->line);
	else if(s == TT_NEWLINE)
		w_error("%u: newline expected", parser->line);
	else {
		int i;
		const char *kw = NULL;
		for(i = 0; keywords[i].name; i++) {
			if(keywords[i].token == s) {
				kw = keywords[i].name;
				break;
			}
		}
		if(kw)
			w_error("%u: '%s' expected", parser->line, kw);
		else
			w_error("%u: unexpected symbol", parser->line);
	}
    return 0;
}

static int parse_expr(Parser *parser);

static int parse_atom(Parser *parser) {
	if(accept(parser, TT_INT)) {
		int value = atoi(parser->lexeme);
		if(value < 256 && value >= 0) {
			EMIT_CODE(parser, I_PUSHN_B);
			EMIT_CODE(parser, (unsigned char)value);
		} else {
			EMIT_CODE(parser, I_PUSHN);
			EMIT_NUMBER(parser, value);
		}
	} else if(accept(parser, TT_STR)) {
		w_ptr a = intern_string(parser, parser->lexeme, parser->lpos);
		if(a == EMIT_ERROR) return 0;
		if(a < 256) {
			EMIT_CODE(parser, I_PUSHS_B);
			EMIT_CODE(parser, a);
		} else {
			EMIT_CODE(parser, I_PUSHS);
			EMIT_POINTER(parser, a);
		}
	} else if(accept(parser, TT_ID)) {
		W_variable_meta *var;
		w_ptr a = get_variable(parser, parser->lexeme);
		if(!a) return 0;
		var = REAL_ADDR(parser->meta, a);
		if(var->index < 256) {
			EMIT_CODE(parser, I_PUSHV_B);
			EMIT_CODE(parser, var->index);
		} else {
			EMIT_CODE(parser, I_PUSHV);
			EMIT_POINTER(parser, var->index);
		}
		if(accept(parser, '(')) {
			char *name = REAL_ADDR(parser->meta, var->name + sizeof(struct W_string_head));
			return w_error("%u: call to undefined function `%s`", parser->line, name);
		}
	} else if(accept(parser, '(')) {
		if(!parse_expr(parser)) return 0;
		return expect(parser, ')');
	} else if(accept(parser, TT_FUNCTION)) {
		w_uint nargs = 0, fi = parser->last_fun;
		if(!expect(parser, '(')) return 0;
		if(!accept(parser, ')')) {
			while(1) {
				if(!parse_expr(parser)) return 0;
				nargs++;
				if(nargs > 32) return w_error("%u: too many arguments", parser->line);
				if(!accept(parser, ',')) break;
			}
			if(!expect(parser, ')')) return 0;
		}
		assert(nargs < 256);
		EMIT_CODE(parser, I_PUSHN_B);
		EMIT_CODE(parser, nargs);

		if(fi < 256) {
			EMIT_CODE(parser, I_CALL_B);
			EMIT_CODE(parser, fi);
		} else {
			EMIT_CODE(parser, I_CALL);
			EMIT_POINTER(parser, fi);
		}
		EMIT_CODE(parser, I_PUSHV_B);
		EMIT_CODE(parser, 0);
	} else
		return w_error("%u: expression expected", parser->line);
	return 1;
}

static int parse_unary(Parser *parser) {
	if(accept(parser, '-')) {
		EMIT_CODE(parser, I_PUSHN_B);
		EMIT_CODE(parser, 0);
		if(!parse_atom(parser)) return 0;
		EMIT_CODE(parser, I_SUB);
		return 1;
	} else if(accept(parser, '+')) { /* do nothing */ }
	return parse_atom(parser);
}

static int parse_factor(Parser *parser) {
	if(!parse_unary(parser)) return 0;
	while(accept(parser, '*') || accept(parser, '/') || accept(parser, TT_MOD)) {
		int op = parser->last_token;
		if(!parse_unary(parser)) return 0;
		if(op == '*') EMIT_CODE(parser, I_MUL);
		if(op == '/') EMIT_CODE(parser, I_DIV);
		if(op == TT_MOD) EMIT_CODE(parser, I_MOD);
	}
	return 1;
}

static int parse_term(Parser *parser) {
	if(!parse_factor(parser)) return 0;
	while(accept(parser, '+') || accept(parser, '-')) {
		int op = parser->last_token;
		if(!parse_factor(parser)) return 0;
		if(op == '+') EMIT_CODE(parser, I_ADD);
		if(op == '-') EMIT_CODE(parser, I_SUB);
	}
	return 1;
}

static int parse_cat(Parser *parser) {
	if(!parse_term(parser)) return 0;
	while(accept(parser, '&')) {
		if(!parse_term(parser)) return 0;
		EMIT_CODE(parser, I_CAT);
	}
	return 1;
}

static int parse_cond(Parser *parser) {
	if(!parse_cat(parser)) return 0;
	while(accept(parser, '=') || accept(parser, '<') || accept(parser, '>') ||
		accept(parser, TT_NEQ) || accept(parser, TT_LE) || accept(parser, TT_GE)) {
		int op = parser->last_token;
		if(!parse_cat(parser)) return 0;
		if(op == '=')
			EMIT_CODE(parser, I_CMPEQ);
		else if(op == '<')
			EMIT_CODE(parser, I_CMPLT);
		else if(op == TT_LE)
			EMIT_CODE(parser, I_CMPLE);
		else {
			if(op == TT_NEQ)
				EMIT_CODE(parser, I_CMPEQ);
			else if(op == '>')
				EMIT_CODE(parser, I_CMPLE);
			else if(op == TT_GE)
				EMIT_CODE(parser, I_CMPLT);
			EMIT_CODE(parser, I_NOT);
		}
	}
	return 1;
}

static int parse_not(Parser *parser) {
	if(accept(parser, TT_NOT)) {
		if(!parse_cond(parser)) return 0;
		EMIT_CODE(parser, I_NOT);
		return 1;
	}
	return parse_cond(parser);
}

static int parse_and(Parser *parser) {
	if(!parse_not(parser)) return 0;
	while(accept(parser, TT_AND)) {
		if(!parse_not(parser)) return 0;
		EMIT_CODE(parser, I_AND);
	}
	return 1;
}

static int parse_or(Parser *parser) {
	if(!parse_and(parser)) return 0;
	while(accept(parser, TT_OR)) {
		if(!parse_and(parser)) return 0;
		EMIT_CODE(parser, I_OR);
	}
	return 1;
}

static int parse_expr(Parser *parser) {
	return parse_or(parser);
}

static int parse_stmt(Parser *parser, w_ptr name) {
	w_ptr a, a2;
	if(name || accept(parser, TT_ID)) {
		W_variable_meta *var;

		if(!name) {
			name = intern_string(parser, parser->lexeme, parser->lpos);
			if(name == EMIT_ERROR) return 0;
		}

		a = get_variable(parser, parser->lexeme);
		if(!a) return 0;

		var = REAL_ADDR(parser->meta, a);

		if(!accept(parser, '=')) {
			char *name = REAL_ADDR(parser->meta, var->name + sizeof(struct W_string_head));
			return w_error("%u: '=' expected, or call to undefined function `%s`", parser->line, name);
		}
		if(!parse_expr(parser)) return 0;
		if(var->index < 256) {
			EMIT_CODE(parser, I_POPV_B);
			EMIT_CODE(parser, var->index);
		} else {
			EMIT_CODE(parser, I_POPV);
			EMIT_POINTER(parser, var->index);
		}
	} else if(accept(parser, TT_FUNCTION)) {
		w_uint nargs = 0, fi = parser->last_fun;
		if(!peek(parser, TT_NEWLINE) && !peek(parser, TT_EOF)) {
			/* You don't need parens around the args in
			statement level function calls */
			int has_parens = 0;
			if(accept(parser, '(')) {
				has_parens = 1;
				if(accept(parser, ')'))
					goto noargs;
			}
			while(1) {
				if(!parse_expr(parser)) return 0;
				nargs++;
				if(nargs > 32) return w_error("%u: too many arguments", parser->line);
				if(!accept(parser, ',')) break;
			}
			if(has_parens && !expect(parser, ')'))
				return 0;
		}
		assert(nargs < 256);
noargs:
		EMIT_CODE(parser, I_PUSHN_B);
		EMIT_CODE(parser, (unsigned char)nargs);
		if(fi < 256) {
			EMIT_CODE(parser, I_CALL_B);
			EMIT_CODE(parser, fi);
		} else {
			EMIT_CODE(parser, I_CALL);
			EMIT_POINTER(parser, fi);
		}
	} else if(accept(parser, TT_GOTO) || accept(parser, TT_GOSUB)) {
		unsigned char opcode = parser->last_token == TT_GOTO ? I_GOTO : I_GOSUB;
		if(!expect(parser, TT_ID)) return 0;
		name = intern_string(parser, parser->lexeme, parser->lpos);
		if(name == EMIT_ERROR) return 0;
		EMIT_CODE(parser, opcode);
		EMIT_POINTER(parser, name);
	} else if(accept(parser, TT_RETURN)) {
		EMIT_CODE(parser, I_RET);
	} else if(accept(parser, TT_END)) {
		EMIT_CODE(parser, I_END);
	} else if(accept(parser, TT_IF)) {

		if(!parse_expr(parser)) return 0;
		EMIT_CODE(parser, I_JZ);
		a = parser->ncode;
		EMIT_POINTER(parser, 0);
		if(!expect(parser, TT_THEN)) return 0;
		if(!parse_stmt(parser, 0)) return 0;

		if(accept(parser, TT_ELSE)) {
			EMIT_CODE(parser, I_JMP);
			a2 = parser->ncode;
			EMIT_POINTER(parser, 0);
			*((w_ptr *)(parser->code + a)) = parser->ncode;
			if(!parse_stmt(parser, 0)) return 0;
			*((w_ptr *)(parser->code + a2)) = parser->ncode;
		} else {
			*((w_ptr *)(parser->code + a)) = parser->ncode;
		}

	} else
		return w_error("%u: statement expected", parser->line);
	return 1;
}

static int parse_line(Parser *parser) {
	w_ptr name;

	/* Gobble blank lines */
stmt_start:
	while(accept(parser, TT_NEWLINE));

	if(peek(parser, TT_EOF)) {
		return 1;
	} else if(accept(parser, TT_ID)) {
		name = intern_string(parser, parser->lexeme, parser->lpos);
		if(name == EMIT_ERROR) return 0;
		if(accept(parser, ':')) {
			set_label(parser, name, parser->ncode);
			goto stmt_start;
		} else {
			if(!parse_stmt(parser, name)) return 0;
		}
	} else {
		if(!parse_stmt(parser, 0)) return 0;
	}

	if(!peek(parser, TT_EOF) && !expect(parser, TT_NEWLINE)) return 0;

	return 1;
}

static w_ptr bc_c_alloc(W_bytecode *bc, w_ptr size) {
	w_ptr ptr = bc->romsize;
	if(size & 0x01) size++;
	if(ptr + size > MAX_ROM)
		return w_error("out of ROM space");
	bc->romsize += size;
	return ptr;
}

static w_uint find_line_meta(const char *meta, w_ptr pc);

static int fix_gotos(W_bytecode *bc) {
	w_ptr p = 0, a;

	const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
	unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	while(p < hdr->code_size) {
		unsigned char opcode = code[p];
		if(opcode == I_GOTO || opcode == I_GOSUB) {
			w_ptr namep = *(w_ptr*)GET_OPERAND(code, p);
			char *name = REAL_ADDR(meta, namep + sizeof(struct W_string_head));
			a = metahdr->labels;
			while(a) {
				W_label *label = REAL_ADDR(meta, a);
				char *lname = REAL_ADDR(meta, label->name + sizeof(struct W_string_head));
				if(!strcmp(name, lname)) {
					*(w_ptr*)GET_OPERAND(code, p) = label->dest;
					goto next;
				}
				a = label->next;
			}
			w_error("%u: %s to undefined label %s", find_line_meta(meta, p), opcode == I_GOTO ? "GOTO" : "GOSUB", name);
			return 0;
		}
next:
		p = next_instruction(code, p);
	}
	return 1;
}

static void init_parser(Parser *parser, struct input_reader *reader) {
	parser->line = 1;
	parser->prev_line = 1;
	parser->emit_line = 0;

	parser->reader = reader;
	parser->clexeme = 0;
	parser->lexeme = parser->lexemes[parser->clexeme];

	parser->ncode = 0;
	memset(parser->code, 0, MAX_CODE);
	parser->last_code = I_NOP;

	parser->meta_size = sizeof(struct W_meta_header);
	memset(parser->meta, 0, MAX_CONST);

	parser->strings = 0;
	parser->vars = 0;
	parser->labels = 0;
	parser->lines = 0;
	parser->nvars = 1; /* The var at index 0 is for the return value of functions */
}

#if defined(GLOBAL_PARSER)
static Parser parser;
#endif

static int compile_pass(W_bytecode *bc, struct input_reader *reader) {
	int sym;

	w_ptr hdr_ptr;
	W_bytecode_header *hdr;
	W_meta_header *metahdr;

#if !defined(GLOBAL_PARSER)
	Parser parser;
#endif
	init_parser(&parser, reader);

	sym = next_sym(&parser);
	if(sym == TT_ERROR)
		return 0;

	while(!peek(&parser, TT_EOF)) {
		if(!parse_line(&parser))
			return 0;
	}

	emit_code(&parser, I_END);

	hdr_ptr = bc_c_alloc(bc, sizeof *hdr);
	assert(hdr_ptr == 0);
	hdr = REAL_ADDR(bc->rom, hdr_ptr);

	hdr->code_offset = bc_c_alloc(bc, parser.ncode);
	if(!hdr->code_offset) return 0;
	memcpy(REAL_ADDR(bc->rom, hdr->code_offset), parser.code, parser.ncode);
	hdr->code_size = parser.ncode;

	hdr->meta_offset = bc_c_alloc(bc, parser.meta_size);
	if(!hdr->meta_offset) return 0;
	memcpy(REAL_ADDR(bc->rom, hdr->meta_offset), parser.meta, parser.meta_size);
	hdr->meta_size = parser.meta_size;

	metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	metahdr->strings = parser.strings;
	metahdr->vars = parser.vars;
	metahdr->nvars = parser.nvars;
	metahdr->labels = parser.labels;
	metahdr->lines = parser.lines;

	return fix_gotos(bc);
}

static void init_bytecode(W_bytecode *bc) {
	bc->romsize = 0;
	memset(bc->rom, 0, MAX_ROM);
}

int w_compile_string(W_bytecode *bc, const char *str) {
	struct string_input_reader str_reader;
	struct input_reader *reader;
	init_bytecode(bc);
	reader = init_string_reader(&str_reader, str);
	return compile_pass(bc, reader);
}

int w_compile_file(W_bytecode *bc, FILE *file) {
	struct file_input_reader file_reader;
	struct input_reader *reader;
	init_bytecode(bc);
	reader = init_file_reader(&file_reader, file);
	return compile_pass(bc, reader);
}

static w_ptr next_instruction(unsigned char *code, w_ptr addr) {
	switch(code[addr]) {
		case I_PUSHN_B :
		case I_PUSHS_B :
		case I_PUSHV_B :
		case I_POPV_B :
		case I_CALL_B :
			return addr+2;
		case I_PUSHN   :
		case I_PUSHS   :
		case I_PUSHV   :
		case I_POPV    :
		case I_GOTO    :
		case I_GOSUB   :
		case I_JMP	   :
		case I_JZ      :
		case I_CALL	   :
			return addr+3;
		default: return addr+1;
	}
}

static void out_string(const char *s, FILE *f) {
	while(*s) {
		switch(*s) {
			case '\n': fputs("\\n", f); break;
			case '\r': fputs("\\r", f); break;
			case '\t': fputs("\\t", f); break;
			case '\\': fputs("\\\\", f); break;
			case '"': fputs("\\\"", f); break;
			default: fputc(*s, f); break;
		}
		s++;
	}
}

static void dump_bytecode(const W_bytecode *bc, FILE *dest) {
	w_ptr p = 0, popr, a;

	unsigned int saved = 0;

	const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
	unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	while(p < hdr->code_size) {
		fprintf(dest, "  %04X ", p);
		switch(code[p]) {
			case I_NOP : fprintf(dest, "NOP\n"); break;

			case I_END : fprintf(dest, "END\n"); break;

			case I_PUSHN  :
			case I_PUSHN_B :
				if(code[p] == I_PUSHN) {
					w_int nopr = *(w_ptr*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %-4d\n", "PUSHN", nopr);
				} else {
					w_int nopr = *(unsigned char*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %-4d\n", "PUSHN.B", nopr);
					saved++;
				}
				break;
			case I_PUSHS :
			case I_PUSHS_B :
				if(code[p] == I_PUSHS) {
					popr = *(w_ptr*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %04X ; \"", "PUSHS", popr);
				} else {
					popr = *(unsigned char*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %02X   ; \"", "PUSHS.B", popr);
					saved++;
				}
				out_string(meta + popr + sizeof(struct W_string_head), dest);
				fputs("\"\n", dest);
				break;
			case I_PUSHV :
			case I_PUSHV_B :
				if(code[p] == I_PUSHV) {
					popr = *(w_ptr*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %-4d ; ", "PUSHV", popr);
				} else {
					popr = *(unsigned char*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %-4d ; ", "PUSHV.B", popr);
					saved++;
				}

				if(popr) {
					a = metahdr->vars;
					while(a) {
						W_variable_meta *var = REAL_ADDR(meta, a);
						char *vname = REAL_ADDR(meta, var->name + sizeof(struct W_string_head));
						if(var->index == popr)
							out_string(vname, dest);
						a = var->next;
					}
					fputs("\n", dest);
				} else
					fputs("return value\n", dest);

				break;
			case I_POPV :
			case I_POPV_B :
				if(code[p] == I_POPV) {
					popr = *(w_ptr*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %-4d ; ", "POPV", popr);
				} else {
					popr = *(unsigned char*)GET_OPERAND(code, p);
					fprintf(dest, "%-8s %-4d ; ", "POPV.B", popr);
					saved++;
				}

				a = metahdr->vars;
				while(a) {
					W_variable_meta *var = REAL_ADDR(meta, a);
					if(var->index == popr) {
						char *vname = REAL_ADDR(meta, var->name + sizeof(struct W_string_head));
						out_string(vname, dest);
						break;
					}
					a = var->next;
				}

				fputs("\n", dest);
				break;

			case I_JMP  :
				popr = *(w_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%-8s %04X\n", "JMP", popr);
				break;
			case I_GOTO  :
				popr = *(w_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%-8s %04X ; ", "GOTO", popr);
				a = metahdr->labels;
				while(a) {
					W_label *label = REAL_ADDR(meta, a);
					if(label->dest == popr) {
						char *vname = REAL_ADDR(meta, label->name + sizeof(struct W_string_head));
						out_string(vname, dest);
						break;
					}
					a = label->next;
				}
				fputs("\n", dest);
				break;
			case I_GOSUB  :
				popr = *(w_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%-8s %04X ; ", "GOSUB", popr);
				a = metahdr->labels;
				while(a) {
					W_label *label = REAL_ADDR(meta, a);
					if(label->dest == popr) {
						char *vname = REAL_ADDR(meta, label->name + sizeof(struct W_string_head));
						out_string(vname, dest);
						break;
					}
					a = label->next;
				}
				fputs("\n", dest);
				break;
			case I_RET : fprintf(dest, "RET\n"); break;
			case I_JZ  :
				popr = *(w_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%-8s %04X\n", "JZ", popr);
				break;
			case I_CALL  :
				popr = *(w_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%-8s %04X ; %s\n", "CALL", popr, functions[popr].name);
				break;
			case I_CALL_B  :
				popr = *(unsigned char*)GET_OPERAND(code, p);
				fprintf(dest, "%-8s %02X   ; %s\n", "CALL.B", popr, functions[popr].name);
					saved++;
				break;
			case I_ADD :   fprintf(dest, "%-8s\n", "ADD"); break;
			case I_SUB :   fprintf(dest, "%-8s\n", "SUB"); break;
			case I_MUL :   fprintf(dest, "%-8s\n", "MUL"); break;
			case I_DIV :   fprintf(dest, "%-8s\n", "DIV"); break;
			case I_MOD :   fprintf(dest, "%-8s\n", "MOD"); break;
			case I_CAT :   fprintf(dest, "%-8s\n", "CAT"); break;
			case I_AND :   fprintf(dest, "%-8s\n", "AND"); break;
			case I_OR  :   fprintf(dest, "%-8s\n", "OR"); break;
			case I_NOT :   fprintf(dest, "%-8s\n", "NOT"); break;
			case I_CMPEQ : fprintf(dest, "%-8s\n", "CMPEQ"); break;
			case I_CMPLT : fprintf(dest, "%-8s\n", "CMPLT"); break;
			case I_CMPLE : fprintf(dest, "%-8s\n", "CMPLE"); break;
		}
		p = next_instruction(code, p);
	}

	printf(" * %u bytes saved!\n", saved);
}

void w_show_info(W_bytecode *bc, FILE *dest) {
	w_ptr a;

	const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	fprintf(dest, "Header Data ....:\n");

	fprintf(dest, " * Code Offset .: %u\n", hdr->code_offset);
	fprintf(dest, " * Code Size ...: %u bytes\n", hdr->code_size);
	fprintf(dest, " * Meta Offset .: %u\n", hdr->meta_offset);
	fprintf(dest, " * Meta Size ...: %u bytes\n", hdr->meta_size);

	fprintf(dest, "Code space .....: %u bytes\n", hdr->meta_offset - hdr->code_offset);

	dump_bytecode(bc, dest);

	fprintf(dest, "Meta Data ......: %u bytes\n", hdr->meta_size);

	fprintf(dest, " * Strings .....: %u\n", metahdr->strings);
	fprintf(dest, " * Vars ........: %u (%u)\n", metahdr->vars, metahdr->nvars);
	fprintf(dest, " * Labels ......: %u\n", metahdr->labels);
	fprintf(dest, " * Lines .......: %u\n", metahdr->lines);

	if(metahdr->strings) {
		w_ptr slen = 0, n = 0;
		fprintf(dest, "Strings ........:\n");
		a = metahdr->strings;
		while(a) {
			W_string_head *head = REAL_ADDR(meta, a);
			fprintf(dest, "  %04X: %-3d \"", a, head->len);
			slen += head->len;
			a += sizeof(struct W_string_head);
			out_string(meta + a, dest);
			fputs("\"\n", dest);
			a = head->next;
			n++;
		}
		fprintf(dest, "  * Total length ....: %u + %u + %u bytes \n", slen, n, n * (unsigned short)sizeof(struct W_string_head));
	}

	if(metahdr->vars) {
		fprintf(dest, "Variables ......: %u\n", metahdr->nvars);
		a = metahdr->vars;
		while(a) {
			W_variable_meta *var = REAL_ADDR(meta, a);
			char *vname = REAL_ADDR(meta, var->name + sizeof(struct W_string_head));
			fprintf(dest, "  %04X: %-16s @ %d\n", a, vname, var->index);
			a = var->next;
		}
	}

	if(metahdr->labels) {
		fprintf(dest, "Labels .........:\n");
		a = metahdr->labels;
		while(a) {
			W_label *label = REAL_ADDR(meta, a);
			char *vname = REAL_ADDR(meta, label->name);
			fprintf(dest, "  %04X: %-16s => %04X\n", a, vname + sizeof(struct W_string_head), label->dest);
			a = label->next;
		}
	}

	if(metahdr->lines) {
		fprintf(dest, "Lines ..........:\n");
		a = metahdr->lines;
		while(a) {
			W_line_number *line = REAL_ADDR(meta, a);
			fprintf(dest, "  %04X: Line %u at %04X\n", a, line->line, line->dest);
			a = line->next;
		}
	}

}

typedef struct io_header {
	char sig[3];
	unsigned char version;
	w_uint bom;
	w_uint chksum;
	w_uint romsize;
} io_header;

/* The purpose of the checksum is to make sure that the interpreter that's
going to run the bytecode has the same functions as the one that was used
to compile it (If they differ you're going to have some hurt).
https://en.wikipedia.org/wiki/Fletcher%27s_checksum#Straightforward */
static w_uint get_checksum() {
	w_uint sum1 = 0, sum2 = 0;
	int i, j;
	for(i = 0; i < num_functions; i++) {
		for(j = 0; functions[i].name[j]; j++) {
			sum1 = (sum1 + functions[i].name[j]) % 255;
			sum2 = (sum2 + sum1) % 255;
		}
	}
	return (sum2 << 8) | sum1;
}

int w_save_bytecode(const W_bytecode *bc, const char *filename) {
	struct io_header hdr;
	FILE *f;
	int rv = 0;

	f = fopen(filename, "wb");
	if(!f) {
		w_error("w_save_bytecode: unable to open file %s", filename);
		return 0;
	}

	strcpy(hdr.sig, "BC");
	hdr.version = FILE_VERSION;
	hdr.bom = 0xFEFF;
	hdr.chksum = get_checksum();
	hdr.romsize = bc->romsize;

	if(fwrite(&hdr, sizeof hdr, 1, f) != 1) {
		w_error("w_save_bytecode: unable to write header");
		goto error;
	}

	if(fwrite(bc->rom, 1, hdr.romsize, f) != hdr.romsize) {
		w_error("w_save_bytecode: unable to write ROM");
		goto error;
	}
	rv = 1;

error:
	fclose(f);
	return rv;
}

/* For fixing endianess issues */
static w_uint fix_uint(w_uint in) {
	return ((in >> 8) & 0xFF) + ((in & 0xFF) << 8);
}

static void fix_bytecode(const W_bytecode *bc) {
	w_ptr p = 0, popr, a;

	const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
	unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);

	while(p < hdr->code_size) {
		printf("@ %04X  %02X", p, code[p]);
		switch(code[p]) {
			case I_PUSHN   :
			case I_PUSHS   :
			case I_PUSHV   :
			case I_POPV    :
			case I_GOTO    :
			case I_GOSUB   :
			case I_JMP	   :
			case I_JZ      :
			case I_CALL	   : {
				w_uint *op = (w_uint *)&code[p + 1];
				printf(" -> %04X\n", *op);
			} break;
			default: break;
		}
		printf("\n");
		p = next_instruction(code, p);
	}
}

static void fix_endianess(W_bytecode *bc) {
	FILE *dest = stdout;
	w_ptr a;
	W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
	char *meta;
	W_meta_header *metahdr;

	hdr->code_offset = fix_uint(hdr->code_offset);
	hdr->code_size = fix_uint(hdr->code_size);
	hdr->meta_offset = fix_uint(hdr->meta_offset);
	hdr->meta_size = fix_uint(hdr->meta_size);

	fprintf(dest, "Sizeofs:\n");
	fprintf(dest, " * W_variable_meta ..: %u\n", sizeof(struct W_variable_meta));
	fprintf(dest, " * W_string_head ....: %u\n", sizeof(struct W_string_head));
	fprintf(dest, " * W_label ..........: %u\n", sizeof(struct W_label));
	fprintf(dest, " * W_line_number ....: %u\n", sizeof(struct W_line_number));

	fprintf(dest, "hdr->code_offset @ %u\n", hdr->code_offset);
	fprintf(dest, "hdr->code_size   = %u\n", hdr->code_size);
	fprintf(dest, "hdr->meta_offset @ %u\n", hdr->meta_offset);
	fprintf(dest, "hdr->meta_size   = %u\n", hdr->meta_size);

	meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	fprintf(dest, "Code size ......: %u bytes\n", hdr->meta_offset - hdr->code_offset);

	metahdr->strings = fix_uint(metahdr->strings);
	metahdr->vars = fix_uint(metahdr->vars);
	metahdr->nvars = fix_uint(metahdr->nvars);
	metahdr->labels = fix_uint(metahdr->labels);
	metahdr->lines = fix_uint(metahdr->lines);

	fprintf(dest, "Meta size ......: %u bytes\n", hdr->meta_size);

	fprintf(dest, "Strings @ %u\n", metahdr->strings);
	fprintf(dest, "Vars    @ %u (%u)\n", metahdr->vars, metahdr->nvars);
	fprintf(dest, "Labels  @ %u\n", metahdr->labels);
	fprintf(dest, "Lines   @ %u\n", metahdr->lines);

	if(metahdr->strings) {
		w_ptr slen = 0, n = 0;
		fprintf(dest, "Strings ........:\n");
		a = metahdr->strings;
		while(a) {
			W_string_head *head = REAL_ADDR(meta, a);
			head->next = fix_uint(head->next);

			fprintf(dest, "  %04X: %-3d %04X \"", a, head->len, head->next);
			slen += head->len;
			a += sizeof(struct W_string_head);
			out_string(meta + a, dest);
			fputs("\"\n", dest);

			a = head->next;

			n++;
		}
		fprintf(dest, "  * Total length ....: %u + %u + %u bytes \n", slen, n, n * (unsigned short)sizeof(struct W_string_head));
	}

	if(metahdr->vars) {
		fprintf(dest, "Variables ......: %u\n", metahdr->nvars);
		a = metahdr->vars;
		while(a) {
			char *vname;
			W_variable_meta *var = REAL_ADDR(meta, a);
			var->name = fix_uint(var->name);
			var->index = fix_uint(var->index);
			var->next = fix_uint(var->next);
			vname = REAL_ADDR(meta, var->name + sizeof(struct W_string_head));
			fprintf(dest, "  %04X: %-16s @ %d\n", a, vname, var->index);
			a = var->next;
		}
	}

	if(metahdr->labels) {
		fprintf(dest, "Labels .........:\n");
		a = metahdr->labels;
		while(a) {
			char *vname;
			W_label *label = REAL_ADDR(meta, a);
			label->name = fix_uint(label->name);
			label->dest = fix_uint(label->dest);
			label->next = fix_uint(label->next);
			vname = REAL_ADDR(meta, label->name);
			fprintf(dest, "  %04X: %-16s => %04X\n", a, vname + sizeof(struct W_string_head), label->dest);
			a = label->next;
		}
	}

	if(metahdr->lines) {
		fprintf(dest, "Lines ..........:\n");
		a = metahdr->lines;
		while(a) {
			W_line_number *line = REAL_ADDR(meta, a);
			line->line = fix_uint(line->line);
			line->dest = fix_uint(line->dest);
			line->next = fix_uint(line->next);

			fprintf(dest, "  %04X: Line %u at %04X\n", a, line->line, line->dest);
			a = line->next;
		}
	}

	fix_bytecode(bc);
}

int w_load_bytecode(W_bytecode *bc, const char *filename) {
	io_header hdr;
	FILE *f;
	int rv = 0, swapped = 0;

	init_bytecode(bc);

	f = fopen(filename, "rb");
	if(!f) {
		w_error("w_load_bytecode: unable to open file %s", filename);
		return 0;
	}

	if(fread(&hdr, sizeof hdr, 1, f) != 1) {
		w_error("w_load_bytecode: unable to read header");
		goto error;
	}

	if(strcmp(hdr.sig, "BC")) {
		w_error("w_load_bytecode: invalid file");
		goto error;
	}
	if(hdr.bom != 0xFEFF) {
		if(hdr.bom == 0xFFFE) {
			swapped = 1;
		} else {
			w_error("w_load_bytecode: endianess issue: 0x%04X", hdr.bom);
			goto error;
		}
	}

	if(swapped) {
		hdr.chksum = fix_uint(hdr.chksum);
		hdr.romsize = fix_uint(hdr.romsize);
		printf("*** fixed endianess in header: Chksum: %02X; ROM size: %d\n", hdr.chksum, hdr.romsize);
	}

	if(hdr.chksum != get_checksum()) {
		w_error("w_load_bytecode: checksum issue");
		goto error;
	}
	bc->romsize = hdr.romsize;

	if(fread(bc->rom, 1, hdr.romsize, f) != hdr.romsize) {
		w_error("w_load_bytecode: unable to read ROM");
		goto error;
	}

	if(swapped) {
		fprintf(stderr, "FIXME: fix the endianness in the loaded bytecode\n");
		fix_endianess(bc);
		goto error;
	}

	rv = 1;

error:
	fclose(f);
	return rv;
}

#define MAX_STACK	16

typedef struct HeapObj {
	w_uint size;
	w_ptr mark;
} HeapObj;

#define ALIGN(x)  (((x) + 1) & 0xFFFE)

static w_ptr rt_alloc(W_runtime *rt, w_uint size) {
	w_uint tsize = ALIGN(sizeof(struct HeapObj) + size);
	/* Of course, the above makes the assumption that rt->ram[] is aligned */
	HeapObj *obj;
	w_ptr addr = rt->bump;
	if(rt->bump + tsize > MAX_RAM) {
		/* TODO: GC of all the strings in the dynamic memory */
		return w_error("out of runtime memory");
	}
	rt->bump += tsize;
	obj = REAL_ADDR(rt->ram, addr);
	obj->size = tsize;
	obj->mark = 0;
	return addr;
}

static w_uint find_line_meta(const char *meta, w_ptr pc) {
	w_ptr a, last = 0xFFFF;
	W_meta_header *metahdr = (W_meta_header *)meta;
	if(!metahdr->lines)
		return 0;

	a = metahdr->lines;
	while(a) {
		W_line_number *line = REAL_ADDR(meta, a);
		if(pc < last && pc >= line->dest)
			return line->line;
		last = line->dest;
		a = line->next;
	}

	return 0;
}

static w_uint find_line(W_runtime *rt, w_ptr pc) {
	return find_line_meta(rt->meta, pc);
}

w_uint w_current_line(W_runtime *rt) {
	return find_line_meta(rt->meta, rt->pc);
}

#define CHAR_PTR(x) REAL_ADDR(rt->ram, x + sizeof(struct HeapObj))

int w_init_runtime(W_runtime *rt, W_bytecode *bc) {
	const W_bytecode_header *hdr;
	W_meta_header *metahdr;

	if(!bc || !rt) {
		w_error("w_init_runtime: bad arguments");
		return 0;
	}
	rt->bc = bc;
	rt->pc = 0;

	hdr = REAL_ADDR(bc->rom, 0);
	rt->code = REAL_ADDR(bc->rom, hdr->code_offset);
	rt->meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	rt->ncode = hdr->code_size;

	memset(rt->ram, 0, MAX_RAM);

	/* Bear in mind that the GC relies on the stack being just behind the variables */
	rt->nvars = metahdr->nvars;
	rt->variables = REAL_ADDR(rt->ram, 0);
	rt->stack = &rt->variables[rt->nvars];

	rt->heap = ALIGN((rt->nvars + MAX_STACK) * sizeof(struct W_value));
	rt->bump = rt->heap;

	return 1;
}

#define DECODE(what, type, code, addr) do{ what = *((type*)&code[addr]); addr += sizeof(type); } while(0)

static int run(W_runtime *rt, w_ptr pc) {

	W_value *var;
	W_value *stack = rt->stack;

	unsigned char *code = rt->code;

	w_ptr done = 0;

	assert(rt->ncode > 0);

	while(pc < rt->ncode && !done) {

		w_int nopr;			/* numeric operand */
		w_ptr popr;			/* pointer operand */
		unsigned char bopr; /* byte operand */

		unsigned char opcode;

		rt->pc = pc;
		opcode = code[pc++];

		switch(opcode) {
			case I_NOP : break;
			case I_END : done = 1; break;

			case I_PUSHN_B  :
				DECODE(bopr, unsigned char, code, pc);
				if(rt->sp == MAX_STACK)
					return w_error("%u: stack overflow @1", find_line(rt, pc));
				stack[rt->sp].type = WV_NUM;
				stack[rt->sp].v.n = bopr;
				rt->sp++;
				break;

			case I_PUSHN  :
				DECODE(nopr, w_int, code, pc);
				if(rt->sp == MAX_STACK)
					return w_error("%u: stack overflow @2", find_line(rt, pc));
				stack[rt->sp].type = WV_NUM;
				stack[rt->sp].v.n = nopr;
				rt->sp++;
				break;

			case I_PUSHS_B :
			case I_PUSHS : {
				char *str;
				W_string_head *str_head;

				if(opcode == I_PUSHS_B)
					DECODE(popr, unsigned char, code, pc);
				else
					DECODE(popr, w_ptr, code, pc);
				str_head = REAL_ADDR(rt->meta, popr);
				str = (char *)str_head + sizeof(struct W_string_head);

				if(rt->sp == MAX_STACK)
					return w_error("%u: stack overflow @3", find_line(rt, pc));
				rt->stack[rt->sp].type = WV_STR;

				rt->stack[rt->sp].v.sp = rt_alloc(rt, str_head->len + 1);
				if(!rt->stack[rt->sp].v.sp) return 0;

				strcpy(CHAR_PTR(rt->stack[rt->sp].v.sp), str);

				rt->sp++;
			} break;

			case I_PUSHV_B:
			case I_PUSHV :
				if(opcode == I_PUSHV_B)
					DECODE(popr, unsigned char, code, pc);
				else
					DECODE(popr, w_ptr, code, pc);
				if(rt->sp == MAX_STACK)
					return w_error("%u: stack overflow @4", find_line(rt, pc));
				var = &rt->variables[popr];
				stack[rt->sp].type = var->type;
				stack[rt->sp].v = var->v;
				rt->sp++;
				break;
			case I_POPV_B :
			case I_POPV :
				if(opcode == I_POPV_B)
					DECODE(popr, unsigned char, code, pc);
				else
					DECODE(popr, w_ptr, code, pc);
				if(rt->sp == 0)
					return w_error("%u: stack underflow @1", find_line(rt, pc));
				rt->sp--;
				var = &rt->variables[popr];
				var->type = stack[rt->sp].type;
				var->v = stack[rt->sp].v;
				break;

			case I_JMP  :
			case I_GOTO  :
				DECODE(popr, w_ptr, code, pc);
				pc = popr;
				break;
			case I_GOSUB  :
				DECODE(popr, w_ptr, code, pc);
				stack[rt->sp].type = WV_PTR;
				stack[rt->sp].v.p = pc;
				rt->sp++;
				pc = popr;
				break;
			case I_RET :
				if(rt->sp == 0 || stack[--rt->sp].type != WV_PTR)
					return w_error("%u: bad return", find_line(rt, pc));
				pc = stack[rt->sp].v.p;
				break;
			case I_JZ :
				DECODE(popr, w_ptr, code, pc);
				if(rt->sp == 0)
					return w_error("%u: stack underflow @2", find_line(rt, pc));
				rt->sp--;
				if(!w_val_as_number(rt, &stack[rt->sp]))
					pc = popr;
				break;
			case I_CALL_B  :
			case I_CALL  : {

				w_uint argc;
				W_value *argv;
				w_ptr restore_sp;
				W_function function;

				if(opcode == I_CALL_B) {
					DECODE(popr, unsigned char, code, pc);
				} else {
					DECODE(popr, w_ptr, code, pc);
				}
				assert(rt->sp > 0 && stack[rt->sp - 1].type == WV_NUM);

				argc = stack[--rt->sp].v.n;
				assert(argc <= rt->sp);
				argv = &stack[rt->sp - argc];

				assert(popr < num_functions);
				function = functions[popr].fun;

				restore_sp = rt->sp - argc;

				/* Return 0 by default */
				w_return_number(rt, 0);

				if(!function(rt, argc, argv)) return 0;

				rt->sp = restore_sp;

			} break;

			case I_ADD :
			case I_SUB :
			case I_MUL :
			case I_DIV :
			case I_MOD :
			case I_AND :
			case I_OR :
			{
				w_int a, b, c;

				b = w_val_as_number(rt, &stack[--rt->sp]);
				a = w_val_as_number(rt, &stack[--rt->sp]);
				switch(opcode) {
					case I_ADD : c = a + b; break;
					case I_SUB : c = a - b; break;
					case I_MUL : c = a * b; break;
					case I_DIV :
						if(!b)
							return w_error("%u: divide by zero", find_line(rt, pc));
						c = a / b;
						break;
					case I_MOD :
						if(!b)
							return w_error("%u: mod by zero", find_line(rt, pc));
						c = a % b;
						break;
					case I_AND : c = a && b; break;
					case I_OR : c = a || b; break;
				}
				stack[rt->sp].type = WV_NUM;
				stack[rt->sp].v.n = c;
				rt->sp++;
			} break;
			case I_NOT :
			{
				w_int a;
				a = !w_val_as_number(rt, &stack[--rt->sp]);
				stack[rt->sp].type = WV_NUM;
				stack[rt->sp].v.n = a;
				rt->sp++;
			} break;
			case I_CAT :
			{
				const char *a, *b;
				char c[256];
				size_t alen, blen, len;

				b = w_val_as_string(rt, &stack[--rt->sp]);
				a = w_val_as_string(rt, &stack[--rt->sp]);

				alen = strlen(a);
				blen = strlen(b);
				len = alen + blen;

				if(len >= sizeof(c))
					return w_error("%u: result of concatenation too long", find_line(rt, pc));

				strncpy(c, a, alen);
				strncpy(c + alen, b, blen);
				c[len] = '\0';
				assert(strlen(c) == len);

				stack[rt->sp].type = WV_STR;
				stack[rt->sp].v.sp = rt_alloc(rt, len + 1);
				if(!stack[rt->sp].v.sp) return 0;
				strcpy(CHAR_PTR(rt->stack[rt->sp].v.sp), c);

				rt->sp++;
			} break;

			case I_CMPEQ :
			case I_CMPLT :
			case I_CMPLE :
			{
				w_int c;
				assert(rt->sp >= 2);
				if(stack[rt->sp - 2].type == WV_NUM) {
					w_int b = w_val_as_number(rt, &stack[--rt->sp]);
					w_int a = w_val_as_number(rt, &stack[--rt->sp]);
					switch(opcode) {
						case I_CMPEQ : c = a == b; break;
						case I_CMPLT : c = a < b; break;
						case I_CMPLE : c = a <= b; break;
					}
				} else {
					const char *b = w_val_as_string(rt, &stack[--rt->sp]);
					const char *a = w_val_as_string(rt, &stack[--rt->sp]);
					switch(opcode) {
						case I_CMPEQ : c = !strcmp(a,b); break;
						case I_CMPLT : c = strcmp(a,b) < 0; break;
						case I_CMPLE : c = strcmp(a,b) <= 0; break;
					}
				}
				stack[rt->sp].type = WV_NUM;
				stack[rt->sp].v.n = c;
				rt->sp++;
			} break;

			default:
				return w_error("%u: unknown instruction %02X", find_line(rt, pc), opcode);
		}
	}
	return 1;
}

int w_execute(W_runtime *rt) {
	rt->sp = 0;
	return run(rt, 0);
}

int w_gosub(W_runtime *rt, const char *sub) {
	w_ptr dest = 0xFFFF, a;
	W_meta_header *metahdr = (W_meta_header *)rt->meta;
	assert(rt->ncode > 0 && rt->code[rt->ncode-1] == I_END);

	a = metahdr->labels;
	while(a) {
		W_label *label = REAL_ADDR(rt->meta, a);
		char *vname = (char *)REAL_ADDR(rt->meta, label->name) + sizeof(struct W_string_head);

		if(!my_stricmp(vname, sub)) {
			dest = label->dest;
			break;
		}
		a = label->next;
	}

	if(dest == 0xFFFF)
		return -1; /* not found */

	/* Push the address of the last instruction in the bytecode (which
	will be an I_END) onto the stack, so that if a RETURN is encountered
	it will just end gracefully. */
	rt->stack[0].type = WV_PTR;
	rt->stack[0].v.n = rt->ncode-1;
	rt->sp = 1;

	return run(rt, dest);
}

int w_show_variables(W_runtime *rt, FILE *dest) {
	w_ptr a;

	const W_bytecode *bc = rt->bc;
	const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	const W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

	a = metahdr->vars;
	while(a) {
		W_variable_meta *var = REAL_ADDR(meta, a);
		char *vname = REAL_ADDR(meta, var->name + sizeof(struct W_string_head));
		W_value *val = &rt->variables[var->index];

		if(val->type == WV_NUM) {
			fprintf(dest, "%-16s = %d\n", vname, w_val_as_number(rt, val));
		} else if(val->type == WV_STR) {
			fprintf(dest, "%-16s = \"", vname);
			out_string(w_val_as_string(rt, val), dest);
			fputs("\"\n", dest);
		}

		a = var->next;
	}
	return 1;
}

const char *w_val_as_string(W_runtime *rt, W_value *val) {
	if(val->type == WV_NUM) {
		char buffer[32];
		size_t len;
#if defined(__TURBOC__) || defined(AZTEC_C)
		len = sprintf(buffer, "%d", val->v.n);
#else
		len = snprintf(buffer, sizeof buffer, "%d", val->v.n);
#endif
		val->type = WV_STR;
		val->v.sp = rt_alloc(rt, len + 1);
		strncpy(CHAR_PTR(val->v.sp), buffer, len);
	}
	assert(val->type == WV_STR);
	return CHAR_PTR(val->v.sp);
}

w_int w_val_as_number(W_runtime *rt, W_value *val) {
	if(val->type == WV_STR) {
		val->type = WV_NUM;
		val->v.n = atoi(CHAR_PTR(val->v.sp));
	}
	assert(val->type == WV_NUM);
	return val->v.n;
}

int w_return_number(W_runtime *rt, w_int num) {
	rt->variables[0].type = WV_NUM;
	rt->variables[0].v.n = num;
	return 1;
}

int w_return_stringl(W_runtime *rt, const char *str, size_t len) {
	rt->variables[0].type = WV_STR;
	rt->variables[0].v.sp = rt_alloc(rt, len + 1);
	if(!rt->variables[0].v.sp) return 0;

	strcpy(REAL_ADDR(rt->ram, rt->variables[0].v.sp + sizeof(struct HeapObj)), str);

	return 1;
}

int w_return_string(W_runtime *rt, const char *str) {
	return w_return_stringl(rt, str, strlen(str));
}

static int bif_error(W_runtime *rt, int argc, W_value *argv) {
	if(argc)
		return w_error("%u: %s", w_current_line(rt), w_val_as_string(rt, &argv[0]));
	return w_error("%u: ?", w_current_line(rt));
}

static int bif_print(W_runtime *rt, int argc, W_value *argv) {
	int i;
	for(i = 0; i < argc; i++) {
		if(argv[i].type == WV_NUM) {
			printf("%d", w_val_as_number(rt, &argv[i]));
		} else if(argv[i].type == WV_STR) {
			fputs(w_val_as_string(rt, &argv[i]), stdout);
		}
	}
	fputs("\n", stdout);
	return 1;
}

static int bif_input(W_runtime *rt, int argc, W_value *argv) {
	char buffer[256];
	size_t len;
	const char *prompt = "INPUT> ";
	if(argc > 0)
		prompt = w_val_as_string(rt, &argv[0]);
	fputs(prompt, stdout);
	if(!fgets(buffer, sizeof buffer, stdin))
		return w_error("%u: unable to read input: %s", w_current_line(rt), strerror(errno));

	len = strlen(buffer);
	while(strchr("\r\n", buffer[len-1]))
		buffer[--len] = '\0';

	return w_return_stringl(rt, buffer, len);
	/*return w_return_string(rt, buffer);*/
}

#ifdef DEBUG_GC
static void gc_debug_strings(W_runtime *rt) {
	w_ptr addr = rt->heap;
	while(addr < rt->bump) {
		HeapObj *obj = REAL_ADDR(rt->ram, addr);

		char *str = REAL_ADDR(rt->ram, addr + sizeof(struct HeapObj));
		printf("@ %04X [%04X]: \"%s\"\n", addr, obj->mark, str);

		addr += obj->size;
	}
}
#else
#  define gc_debug_strings(x)
#endif

/*
Mark-compact garbage collector.

References:
https://en.wikipedia.org/wiki/Mark-compact_algorithm#LISP2_algorithm
https://github.com/munificent/lisp2-gc

My implementation is simpler in that, since there are only strings in
the heap, there's no need to chase pointers within the heap objects.
*/
static unsigned int garbage_collect(W_runtime *rt) {
	w_ptr addr, bump, i, count, initial;
	HeapObj *obj, *dest;

	/* I rely on rt->heap to be non-zero so that
	0 values can be used for unreachable objects */
	assert(rt->heap);

	initial = rt->bump;
	count = rt->nvars + rt->sp;

#ifdef DEBUG_GC
	printf("Garbage collecting... (%u + %u = %u)\n", rt->nvars, rt->sp, count);

	/* Step 0: Mark all the reachable strings... */
	printf("Step 0...\n");
#endif
	for(i = 0; i < count; i++) {
		if(rt->variables[i].type == WV_STR) {
			obj = REAL_ADDR(rt->ram, rt->variables[i].v.sp);
			obj->mark = 0xFFFF;
		}
	}
	gc_debug_strings(rt);

	/* Step 1: Compute the forwarding pointer */
#ifdef DEBUG_GC
	printf("Step 1...\n");
#endif
	addr = rt->heap;
	bump = rt->heap;
	while(addr < rt->bump) {
		obj = REAL_ADDR(rt->ram, addr);
		if(obj->mark) {
			obj->mark = bump;
			bump += obj->size;
		}
		addr += obj->size;
	}
	gc_debug_strings(rt);

	/* Step 2: Update the pointers */
#ifdef DEBUG_GC
	printf("Step 2...\n");
#endif
	for(i = 0; i < count; i++) {
		if(rt->variables[i].type == WV_STR) {
			obj = REAL_ADDR(rt->ram, rt->variables[i].v.sp);
			assert(obj->mark);
#ifdef DEBUG_GC
			printf("Updating: %04X => %04X\n", rt->variables[i].v.sp, obj->mark);
#endif
			rt->variables[i].v.sp = obj->mark;
		}
	}

	/* Step 3: Move the objects */
#ifdef DEBUG_GC
	printf("Step 3...\n");
#endif
	addr = rt->heap;
	while(addr < rt->bump) {
		obj = REAL_ADDR(rt->ram, addr);
		if(obj->mark) {
#ifdef DEBUG_GC
			printf("Moving: %04X => %04X\n", addr, obj->mark);
#endif
			dest = REAL_ADDR(rt->ram, obj->mark);

			obj->mark = 0;
			memmove(dest, obj, obj->size);
		}
		addr += obj->size;
	}

	rt->bump = bump;

#ifdef DEBUG_GC
	printf("New bump: %04X\n", rt->bump);
	gc_debug_strings(rt);
	printf("Garbage collecting done. %u bytes reclaimed\n", initial - rt->bump);
#endif
	return initial - rt->bump;
}

static int bif_gc(W_runtime *rt, int argc, W_value *argv) {
	(void)argc;
	(void)argv;
	garbage_collect(rt);
	return 1;
}

static int bif_min(W_runtime *rt, int argc, W_value *argv) {
	int i;
	w_int min = 0x7FFF, n;
	for(i = 0; i < argc; i++) {
		n = w_val_as_number(rt, &argv[i]);
		if(n < min)
			min = n;
	}
	return w_return_number(rt, min);
}

static int bif_max(W_runtime *rt, int argc, W_value *argv) {
	int i;
	w_int max = 0xFFFF, n;
	for(i = 0; i < argc; i++) {
		n = w_val_as_number(rt, &argv[i]);
		if(n > max)
			max = n;
	}
	return w_return_number(rt, max);
}

static int bif_asc(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	if(argc < 1)
		return w_return_number(rt, 0);
	s = w_val_as_string(rt, &argv[0]);
	return w_return_number(rt, s[0]);
}

static int bif_chr(W_runtime *rt, int argc, W_value *argv) {
	char s[2] = {0,0};
	if(argc < 1)
		return w_return_string(rt, "");
	s[0] = w_val_as_number(rt, &argv[0]);
	return w_return_string(rt, s);
}

static int bif_len(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	if(argc < 1)
		return w_return_number(rt, 0);
	s = w_val_as_string(rt, &argv[0]);
	return w_return_number(rt, strlen(s));
}

static int bif_ucase(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	char o[256];
	int i;
	if(argc < 1)
		return w_return_string(rt, "");
	s = w_val_as_string(rt, &argv[0]);
	for(i = 0; s[i] && i < 255; i++)
		o[i] = toupper(s[i]);
	o[i]='\0';
	return w_return_string(rt, o);
}

static int bif_lcase(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	char o[256];
	int i;
	if(argc < 1)
		return w_return_string(rt, "");
	s = w_val_as_string(rt, &argv[0]);
	for(i = 0; s[i] && i < 255; i++)
		o[i] = tolower(s[i]);
	o[i]='\0';
	return w_return_string(rt, o);
}

static int bif_left(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	char o[256];
	int i, n;
	if(argc < 2)
		return w_error("%u: bad parameters to LEFT()", w_current_line(rt));
	s = w_val_as_string(rt, &argv[0]);
	n = w_val_as_number(rt, &argv[1]);
	if(n < 0)
		return w_error("%u: bad parameters to LEFT()", w_current_line(rt));
	if(n > 256) n = 256;
	for(i = 0; s[i] && i < n; i++)
		o[i] = s[i];
	o[i]='\0';
	return w_return_string(rt, o);
}

static int bif_right(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	w_int n;
	size_t len;
	if(argc < 2)
		return w_error("%u: bad parameters to RIGHT()", w_current_line(rt));
	s = w_val_as_string(rt, &argv[0]);
	n = w_val_as_number(rt, &argv[1]);
	if(n < 0)
		return w_error("%u: bad parameters to RIGHT()", w_current_line(rt));
	len = strlen(s);
	if(n < len)
		s = s + len - n;
	return w_return_string(rt, s);
}

static int bif_mid(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	w_int m,n;
	char o[256];
	int i = 0;
	if(argc < 3)
		return w_error("%u: bad parameters to MID()", w_current_line(rt));
	s = w_val_as_string(rt, &argv[0]);
	m = w_val_as_number(rt, &argv[1]) - 1;
	n = w_val_as_number(rt, &argv[2]);
	if(n < 0 || m < 0)
		return w_error("%u: bad parameters to MID()", w_current_line(rt));
	while(m < n && s[m] && i < 255)
		o[i++] = s[m++];
	o[i] = '\0';
	return w_return_string(rt, o);
}

static int bif_trim(W_runtime *rt, int argc, W_value *argv) {
	const char *s;
	char o[256];
	int i = 0;
	if(argc < 1)
		w_return_string(rt, "");
	s = w_val_as_string(rt, &argv[0]);

	while(s[0] && strchr(" \t\r\n",s[0])) s++;

	for(i = 0; s[i] && i < 255; i++)
		o[i] = s[i];
	o[i]='\0';
	while(i > 0 && strchr(" \t\r\n",o[i - 1])) o[--i] = '\0';
	return w_return_string(rt, o);
}

static int bif_instr(W_runtime *rt, int argc, W_value *argv) {
	const char *s, *f;
	if(argc < 2)
		w_return_number(rt, 0);
	s = w_val_as_string(rt, &argv[0]);
	f = w_val_as_string(rt, &argv[1]);
	f = (const char *)strstr(s, f);
	if(f)
		return w_return_number(rt, (f - s) + 1);
	return w_return_number(rt, 0);
}

void w_init_stdlib() {
	w_add_function("ERROR", bif_error);
	w_add_function("PRINT", bif_print);
	w_add_function("INPUT", bif_input);
	w_add_function("GC", bif_gc);
	w_add_function("MIN", bif_min);
	w_add_function("MAX", bif_max);
	w_add_function("ASC", bif_asc);
	w_add_function("CHR", bif_chr);
	w_add_function("LEN", bif_len);
	w_add_function("UCASE", bif_ucase);
	w_add_function("LCASE", bif_lcase);
	w_add_function("LEFT", bif_left);
	w_add_function("RIGHT", bif_right);
	w_add_function("MID", bif_mid);
	w_add_function("TRIM", bif_trim);
	w_add_function("INSTR", bif_instr);
}
