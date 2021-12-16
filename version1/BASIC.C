/*
BH-BASIC

A simple BASIC interpreter in 2021.

Where different BASICs do different things, I followed the
conventions of Commodore BASIC.
Here's a wiki: https://www.c64-wiki.com/wiki/BASIC
I also consulted the GW-Basic manual here:
http://www.antonis.de/qbebooks/gwbasman/

TODO:
- Still need string concat after refactoring expressions...
- These functions:
	- MAX(A,B), MIN(A,B)
	- IIF(A,B,C)
- Some BASICs has ELSE to go with IF...THEN
*/
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>

#include "basic.h"

/*
It avoids heap allocated memory, and so a couple of hard limits need to be set.
*/

/* Maximum number of lines in the program.
(It controls the size of the buffer that tracks line numbers) */
#define MAX_LINES	256

/* Size of the buffer that will hold string constants and
identifiers during parsing */
#define LEXEME_SIZE	256

/* Maximum number of functions the interpreter can handle */
#define MAX_FUNS	32

/* Maximum number of arguments functions could take.
(Each additional string argument requires an additional 256 bytes
on the stack when processing the function call) */
#define MAX_ARGS	8

/* Define this to make line numbers compulsory.
You don't technically need a line number for each line, but it makes
error reporting a bit more difficult.
 */
#ifndef STRICT_LINE_NUMS
#  define STRICT_LINE_NUMS 0
#endif

/* Version number written to the bytecode file */
#define FILE_VERSION 1

/* Operators recognised by the lexer */
#define OPERATORS "+-*/()=<>,;:"

/* Intern string literals whose length is less than this. */
#define INTERN_LENGTH 5

#ifdef __TURBOC__
typedef unsigned short uint16_t;
#endif

static struct ext_fun_item {
	char name[16];
	B_ext_function fun;
	enum B_vtype type;
} ext_funs[MAX_FUNS];
static int nfuns = 0;

static void default_error_fun(const char *e) {
	fprintf(stderr, "error: %s\n", e);
}

void (*b_error_fun)(const char *) = default_error_fun;

static void default_out_string(struct B_runtime *rt, const char *s) {
	(void)rt;
	fputs(s, stdout);
}

void (*b_out_string)(struct B_runtime *rt, const char *s) = default_out_string;

static char *default_in_string(struct B_runtime *rt, char *s, int l) {
	(void)rt;
	return fgets(s, l, stdin);
}

char *(*b_in_string)(struct B_runtime *rt, char *s, int l) = default_in_string;

int b_error(const char *fmt, ...) {
    char buffer[256];
	va_list arg;
    va_start(arg, fmt);
    vsprintf(buffer, fmt, arg);
    va_end(arg);
	assert(strlen(buffer) < 256);
	b_error_fun(buffer);
	return 0;
}

struct line_pos {
	b_int16 num;
	b_int16 pos;
	b_int16 len;
};

struct label_pos {
	char *name;
	b_int16 pos;
};

struct parser {
	b_int16 last_line;
	char lexeme[LEXEME_SIZE + 1];
	b_int16 lpos;
	struct line_pos line_addresses[MAX_LINES];
	b_int16 num_lines;
	struct label_pos line_labels[MAX_LINES];
	b_int16 num_labels;
	unsigned char last_code;
};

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

	TT_END = 'e', TT_NEWLINE = 'n',
    TT_INT = '#', TT_STR = '$',
    TT_ID = 'i', TT_SID = 's', TT_LABEL = '@',
    TT_NFUN = 'f', TT_SFUN = 'h',
	TT_NARR = 'a', TT_SARR = 'z',
    TT_PRINT = 'P', TT_INPUT = 'N',
    TT_GOTO = 'G', TT_GOSUB = 'U', TT_RETURN = 'R', TT_ON = 'O',
    TT_IF = 'I', TT_THEN = 'T',
    TT_FOR = 'F', TT_TO = 'O', TT_STEP = 'S', TT_NEXT = 'X',
    TT_AND = '&', TT_OR = '|', TT_NOT = '!',
    TT_LET = 'L', TT_DIM = 'M',
    TT_DATA = 'D', TT_READ = 'E', TT_RESTORE = 'r',
	TT_MOD = '%',
    TT_NEQ = '~', TT_LE = 'l', TT_GE = 'g',
};

static struct Keyword {
	const char *name;
	int token;
} keywords[] = {
	/* This list needs to stay sorted for the bsearch to work */
	{"AND", TT_AND},
	{"DATA", TT_DATA},
	{"DIM", TT_DIM},
	{"END", TT_END},
	{"FOR", TT_FOR},
	{"GOSUB", TT_GOSUB},
	{"GOTO", TT_GOTO},
	{"IF", TT_IF},
	{"INPUT", TT_INPUT},
	{"LET", TT_LET},
	{"MOD", TT_MOD},
	{"NEXT", TT_NEXT},
	{"NOT", TT_NOT},
	{"ON", TT_ON},
	{"OR", TT_OR},
	{"PRINT", TT_PRINT},
	{"READ", TT_READ},
	{"RESTORE", TT_RESTORE},
	{"RETURN", TT_RETURN},
	{"STEP", TT_STEP},
	{"THEN", TT_THEN},
	{"TO", TT_TO},
	{NULL, 0}
};

static int kw_cmp(const void *ap, const void *bp) {
	struct Keyword *a = ap, *b = bp;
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

static int get_char(struct input_reader *reader) {
	return reader->get_char(reader);
}

static void unget_char(struct input_reader *reader) {
	reader->unget_char(reader);
}

static int emit_code(struct B_bytecode *bc, struct parser *parser, unsigned char code) {
	b_int16 addr = bc->ncode;
	if(bc->ncode >= MAX_CODE) {
		b_error("<%u>: insufficient code space", parser->last_line);
		return -1;
	}
	bc->code[bc->ncode++] = code;
	parser->last_code = code;
	return addr;
}

static int emit_number(struct B_bytecode *bc, struct parser *parser, b_int16 number) {
	b_int16 addr = bc->ncode;
	if(bc->ncode + sizeof(number) > MAX_CODE) {
		b_error("<%u>: insufficient code space", parser->last_line);
		return -1;
	}
	*((b_int16 *)(bc->code + bc->ncode)) = number;
	bc->ncode += sizeof(number);
	return addr;
}

static b_int16 emit_string(struct B_bytecode *bc, struct parser *parser, const char *str, unsigned char len) {
	b_int16 addr = bc->nstrings;
	if(bc->nstrings + len + 2 >= MAX_CONST) {
		b_error("<%u>: insufficient constant space", parser->last_line);
		return -1;
	}
	bc->strings[bc->nstrings++] = (char)len;
	strncpy(bc->strings + bc->nstrings, str, len);
	bc->nstrings += len;
	bc->strings[bc->nstrings++] = '\0';
	return addr;
}

static b_int16 intern_string(struct B_bytecode *bc, struct parser *parser, const char *str, unsigned char len) {
	b_int16 a;
	for(a = 0; a < bc->nstrings; ) {
		unsigned char slen = *((unsigned char *)bc->strings + a);
		if(len == slen && !strcmp(bc->strings + a + 1, str))
			return a;
		a += slen + 2;
	}
	return emit_string(bc, parser, str, len);
}

static b_int16 get_variable(struct B_bytecode *bc, struct parser *parser, const char *name) {
	b_int16 i, n;
	for(i = 0; i < bc->nvars; i++) {
		const char *vname = &bc->strings[bc->variables[i].name + 1];
		if(!strcmp(vname, name))
			return i;
	}
	if(i >= MAX_VARIABLES) {
		b_error("too many variables in program (max:%d)", MAX_VARIABLES);
		return -1;
	} else if(bc->alloc >= MAX_SPACE) {
		b_error("too much space used by program (max:%d)", MAX_SPACE);
		return -1;
	}
	i = bc->nvars++;
	n = intern_string(bc, parser, name, strlen(name));
	if(n < 0)
		return -1;
	bc->variables[i].name = n;
	bc->variables[i].type = BT_UNKN;
	bc->variables[i].offset = bc->alloc;	
	bc->alloc++;
	
	return i;
}

#ifdef __TURBOC__
static int isdigit( char c ) {
	return c >= '0' && c <= '9';
}
static int isalpha( char c ) {
	c |= 32;
	return c >= 'a' && c <= 'z';
}
static int isalnum( char c ) {
	return isalpha(c) || isdigit(c);
}
#endif

static int get_token(struct parser *parser, struct input_reader *reader) {
	int c, i, k;

restart:
	do {
		c = get_char(reader);
		if(!c) return TT_EOF;
	} while(strchr(" \t\r", c));

	if(c == '\n')
		return TT_NEWLINE;
	else if(strchr(OPERATORS, c)) {
		if(c == '<') {
			k = get_char(reader);
			if(k == '>')
				return TT_NEQ;
			else if(k == '=')
				return TT_LE;
			else
				unget_char(reader);
		} else if(c == '>') {
			k = get_char(reader);
			if(k == '=')
				return TT_GE;
			else
				unget_char(reader);
		}
		return c;
	} else if(isdigit(c)) {
		parser->lpos = 0;
		while(isdigit(c)) {
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("<%u>: token too big", parser->last_line);
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = c;
			c = get_char(reader);
		}
		unget_char(reader);
		parser->lexeme[parser->lpos] = '\0';
		return TT_INT;
	} else if(isalpha(c)) {
		struct Keyword key, *kw;
		parser->lpos = 0;
		while(isalnum(c)) {
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("<%u>: token too big", parser->last_line);
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = (c >= 'a' && c <= 'z') ? c & ~32 : c;
			c = get_char(reader);
		}
		if(c == '$') {
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("<%u>: token too big", parser->last_line);
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = c;
		} else
			unget_char(reader);
		parser->lexeme[parser->lpos] = '\0';
		if(!strcmp(parser->lexeme, "REM")) {
			do {
				c = get_char(reader);
			} while(c && c != '\n');
			if(!c) return TT_EOF;
			return TT_NEWLINE;
		}
		key.name = parser->lexeme;
		kw = bsearch(&key, keywords, sizeof(keywords)/sizeof(keywords[0]) - 1, sizeof(struct Keyword), kw_cmp);
		if(kw)
			return kw->token;
		if(c == '$')
			return TT_SID;
		return TT_ID;
	} else if(c == '"') {
		parser->lpos = 0;
		c = get_char(reader);
		while(c != '"') {
			if(!c || c == '\n' || c == EOF) {
				b_error("<%u>: unterminated string constant", parser->last_line);
				return TT_ERROR;
			}
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("<%u>: token too big", parser->last_line);
				return TT_ERROR;
			}
			if(c == '\\') {
				c = get_char(reader);
				if(!c || c == '\n' || c == EOF) {
					b_error("<%u>: unterminated string constant", parser->last_line);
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
			c = get_char(reader);
		}
		parser->lexeme[parser->lpos] = '\0';
		return TT_STR;
	}
	b_error("<%u>: unexpected token %d '%c'", parser->last_line, c, c);
	return TT_ERROR;
}

static b_int16 advance_pointer(const struct B_bytecode *bc, b_int16 pos) {
	unsigned char t = bc->code[pos];
	switch(t) {
		case TT_ID :
		case TT_SID :
		case TT_LABEL :
		case TT_NFUN :
		case TT_SFUN :
		case TT_NARR :
		case TT_SARR :
		case TT_INT :
		case TT_STR : return pos + 1 + sizeof(b_int16);
		default: return pos + 1;
	}
}

static int line_cmp(const void *ap, const void *bp) {
	struct line_pos *a = ap, *b = bp;
	return a->num - b->num;
}

static struct label_pos *find_label(struct parser *parser, const char *name) {
	int i;
	for(i = 0; i < parser->num_labels; i++) {
		if(!strcmp(parser->line_labels[i].name, name))
			return &parser->line_labels[i];
	}
	return NULL;
}

static const char *get_line_num(struct B_line_tracker *line, const struct B_bytecode *bc, char *buffer) {
	if(line->pos < 0) {
		if(line->offset > 0)
			sprintf(buffer, "start+%d",  line->offset);
		else
			return "start";
	} else if(bc->code[line->pos] == TT_INT) {
		b_int16 linenum = *(b_int16 *)(bc->code + line->pos + 1);
		if(line->offset)
			sprintf(buffer, "%d+%d", linenum, line->offset);
		else
			sprintf(buffer, "%d", linenum);
	} else if(bc->code[line->pos] == TT_LABEL) {
		b_int16 number = *(b_int16 *)(bc->code + line->pos + 1);
		char *str = &bc->strings[number + 1];
		if(line->offset)
			sprintf(buffer, "%s+%d", str, line->offset);
		else
			sprintf(buffer, "%s", str);
	} else
		sprintf(buffer, "*%d+%d", line->pos, line->offset);
	return buffer;
}

/* Pass 1 tokenizes the input. It also tracks line numbers, labels and variable
	names encountered along the way.
   Pass 2 is not really a pass; it just sorts the tokenized lines
   Pass 3 resolves the variables, labels and line numbers as well as DIMs and DATAs
 */
static int compile_pass_2(struct B_bytecode *bc, struct parser *parser);
static int compile_pass_3(struct B_bytecode *bc, struct parser *parser);

static int compile_pass_1(struct B_bytecode *bc, struct input_reader *reader) {
	int t;
	b_int16 addr;
	b_int16 value;
	int line_start = 1;
	struct line_pos *lp;

	int label_state = 1;
	b_int16 label_addr;

	struct parser parser;
	parser.last_line = 1;
	parser.num_lines = 0;
	parser.num_labels = 0;

	do {
		t = get_token(&parser, reader);
		if(t == TT_ERROR)
			return 0;

		/* Using labels instead of line numbers is a relatively late addition,
		and requires this funny state machine to look for an identifier at
		the start of the line followed by a colon. */
		switch(label_state) {
			case 1 :
					if(t == TT_ID) {
						label_addr = bc->ncode;
						label_state = 2;
					} else
						label_state = 0;
					break;
			case 2 : if(t == ':') {
						struct label_pos *lp;
						b_int16 name;

						if(parser.num_labels >= MAX_LINES)
							return b_error("<%u>: too many labels", parser.last_line);
						lp = &parser.line_labels[parser.num_labels++];

						name = intern_string(bc, &parser, parser.lexeme, parser.lpos);

						lp->name = &bc->strings[name + 1];
						lp->pos = label_addr;

						/* possible if the label is the same as a function name: */
						if(bc->code[label_addr] != TT_ID)
							return b_error("<%u>: bad label", parser.last_line);

						bc->code[label_addr] = TT_LABEL;
						*((b_int16*)&bc->code[label_addr+1]) = name;

						continue;

					} else
						label_state = 0;
			default :
				if(t == TT_NEWLINE)
					label_state = 1;
				else
					label_state = 0;
		}

		switch(t) {
		case TT_INT:
			value = atoi(parser.lexeme);
			if((addr = emit_code(bc, &parser, TT_INT)) < 0) return 0;
			if(emit_number(bc, &parser, value) < 0) return 0;
			if(line_start) {
				if(parser.num_lines >= MAX_LINES)
					return b_error("<%u>: too many lines", parser.last_line);
				if(parser.num_lines > 0) {
					lp = &parser.line_addresses[parser.num_lines - 1];
					lp->len = addr - lp->pos;
				}
				lp = &parser.line_addresses[parser.num_lines++];
				lp->num = (b_int16)value;
				lp->pos = addr;
			}
			break;

		case TT_ID:
		case TT_SID:

			for(addr = 0; addr < nfuns; addr++) {
				if(!strcmp(ext_funs[addr].name, parser.lexeme))
					break;
			}
			if(addr < nfuns) {
				if(t == TT_ID) {
					if(emit_code(bc, &parser, TT_NFUN) < 0) return 0;
				} else {
					if(emit_code(bc, &parser, TT_SFUN) < 0) return 0;
				}
				if(emit_number(bc, &parser, addr) < 0) return 0;
			} else {
				addr = intern_string(bc, &parser, parser.lexeme, parser.lpos);
				if(emit_code(bc, &parser, t) < 0) return 0;
				if(emit_number(bc, &parser, addr) < 0) return 0;
			}
			break;
		case TT_STR:
			if(parser.lpos <= INTERN_LENGTH) 				
				addr = intern_string(bc, &parser, parser.lexeme, parser.lpos);
			else
				addr = emit_string(bc, &parser, parser.lexeme, parser.lpos);
			if(addr < 0) return 0;
			if(emit_code(bc, &parser, TT_STR) < 0) return 0;
			if(emit_number(bc, &parser, (b_int16)addr) < 0) return 0;
			break;
		default:
			if(t == TT_NEWLINE) {
				parser.last_line++;
				if(!line_start && emit_code(bc, &parser, t) < 0) return 0;
				line_start = 1;
			} else if (t == TT_EOF) {
				if(parser.last_code != TT_NEWLINE && emit_code(bc, &parser, TT_NEWLINE) < 0) 	return 0;
			} else {
				if(emit_code(bc, &parser, t) < 0) return 0;
			}
			break;
		}
		if(t != TT_NEWLINE)
			line_start = 0;

	} while(t != TT_EOF);
	
	if(parser.num_lines > 0) {
		lp = &parser.line_addresses[parser.num_lines - 1];
		lp->len = bc->ncode - lp->pos;
	}
	
	return compile_pass_2(bc, &parser);
}

static int compile_pass_2(struct B_bytecode *bc, struct parser *parser) {
	if(parser->num_lines) {	
		struct line_pos key, *lp;
		b_int16 eff_pos;
		unsigned char code[MAX_CODE];
		int i, first = parser->line_addresses[0].pos;
		
		qsort(parser->line_addresses, parser->num_lines, sizeof(struct line_pos), line_cmp);
		
		eff_pos = first;
		if(first > 0)
			memcpy(code, bc->code, first);
		for(i = 0; i < parser->num_lines; i++) {
			lp = &parser->line_addresses[i];
			memcpy(code + eff_pos, bc->code + lp->pos, lp->len);
			lp->pos = eff_pos;
			eff_pos += lp->len;
		}
		memcpy(bc->code, code, bc->ncode);
	}
	return compile_pass_3(bc, parser);
}

static int compile_pass_3(struct B_bytecode *bc, struct parser *parser) {
	struct line_pos key, *dest;
	b_int16 pos, next, i;
	b_int16 *op, addr;
	b_int16 start = 1;
	const char *name;
	struct B_line_tracker line = {-1,0};
	char temp[32];
	struct label_pos *label;

	for(pos = 0; pos < bc->ncode; ) {
		unsigned char t = bc->code[pos];
		
		if(t == TT_ID || t == TT_SID) {
			op = (b_int16 *)(bc->code + pos + 1);
			name = &bc->strings[*op + 1];
			if((addr = get_variable(bc, parser, name)) < 0) return 0;
			if(bc->variables[addr].type == BT_UNKN) {
				if(t == TT_ID)
					bc->variables[addr].type = BT_INT;
				else
					bc->variables[addr].type = BT_STR;
			} else if(bc->variables[addr].type == BT_NARR) {
				bc->code[pos] = TT_NARR;
			} else if(bc->variables[addr].type == BT_SARR) {
				bc->code[pos] = TT_SARR;
			}			
			if(bc->code[pos] == TT_NARR || bc->code[pos] == TT_SARR)
				*op = addr;
			else
				*op = bc->variables[addr].offset;
		} else if(t == TT_GOTO || t == TT_GOSUB) {
			unsigned char g = t;
another_dest:
			pos = advance_pointer(bc, pos);
			t = bc->code[pos];
			if(t == TT_INT) {
				op = (b_int16 *)(bc->code + pos + 1);
				key.num = *op;
				dest = bsearch(&key, parser->line_addresses, parser->num_lines, sizeof(struct line_pos), line_cmp);
				if(!dest)
					return b_error("%s: undefined line %d for %s", get_line_num(&line, bc, temp), key.num, t == TT_GOTO ? "GOTO" : "GOSUB");

				*op = dest->pos;
			} else if(t == TT_ID) {
				op = (b_int16 *)(bc->code + pos + 1);
				name = &bc->strings[*op + 1];

				label = find_label(parser, name);
				if(!label)
					return b_error("%s: jump to undefined label %s", get_line_num(&line, bc, temp), name);

				bc->code[pos] = TT_INT;
				*op = label->pos;
			} else
				return b_error("%s: line number or label expected after %s", get_line_num(&line, bc, temp), g == TT_GOTO ? "GOTO" : "GOSUB");

			next = advance_pointer(bc, pos);
			if(bc->code[next] == ',') {
				pos = next;
				goto another_dest;
			}

		} else if(t == TT_THEN) {
			if(bc->code[pos + 1] == TT_INT) {
				pos = advance_pointer(bc, pos);

				op = (b_int16 *)(bc->code + pos + 1);
				key.num = *op;
				dest = bsearch(&key, parser->line_addresses, parser->num_lines, sizeof(struct line_pos), line_cmp);
				if(!dest)
					return b_error("%s: undefined line %d for THEN", get_line_num(&line, bc, temp), key.num);
				*((b_int16 *)op) = dest->pos;
				
			} else if(bc->code[pos + 1] == TT_ID) {		
				pos = advance_pointer(bc, pos);
				
				op = (b_int16 *)(bc->code + pos + 1);
				name = &bc->strings[*op + 1];

				label = find_label(parser, name);
				if(label) {
					bc->code[pos] = TT_INT;
					*op = label->pos;
				}
			}
		} else if(t == TT_DATA) {
			do {
				pos = advance_pointer(bc, pos);
				t = bc->code[pos];
				if(t == '-' || t == TT_INT || t == TT_STR) {
					if(bc->ndata >= MAX_DATA)
						return b_error("%s: too much data (max:%d)", get_line_num(&line, bc, temp), MAX_DATA);
					
					bc->data[bc->ndata++] = pos;
					if(t == '-') {
						pos++;
						if(bc->code[pos] != TT_INT)
							return b_error("%s: number expected after '-'", get_line_num(&line, bc, temp));
					}
				} else {
					return b_error("%s: bad data", get_line_num(&line, bc, temp));
				}
				pos = advance_pointer(bc, pos);
				t = bc->code[pos];
			} while(t == ',');
		} else if(t == TT_DIM) {
			do {
				pos = advance_pointer(bc, pos);
				t = bc->code[pos];
				if(t != TT_ID && t != TT_SID)
					return b_error("%s: identifier expected", get_line_num(&line, bc, temp));
				
				op = (b_int16 *)(bc->code + pos + 1);
				name = &bc->strings[*op + 1];
				if((addr = get_variable(bc, parser, name)) < 0) return 0;				
				if(bc->variables[addr].type != BT_UNKN) 
					return b_error("%s: %s is already used as a variable", get_line_num(&line, bc, temp), name);
				
				if(t == TT_ID)
					bc->variables[addr].type = BT_NARR;
				else
					bc->variables[addr].type = BT_SARR;
				*op = bc->variables[addr].offset;
				
				pos = advance_pointer(bc, pos);
				if(bc->code[pos] != '(')
					return b_error("%s: '(' expected", get_line_num(&line, bc, temp));
				
				pos = advance_pointer(bc, pos);
				if(bc->code[pos] != TT_INT)
					return b_error("%s: array size expected", get_line_num(&line, bc, temp));
				op = (b_int16 *)(bc->code + pos + 1);
				bc->variables[addr].size = *op;
				bc->alloc += *op;
				if(bc->alloc >= MAX_SPACE)	
					return b_error("%s: too much space allocated by program (max:%d)", get_line_num(&line, bc, temp), MAX_SPACE);
				
				pos = advance_pointer(bc, pos);
				if(bc->code[pos] != ')')
					return b_error("%s: ')' expected", get_line_num(&line, bc, temp));
				
				pos = advance_pointer(bc, pos);
				t = bc->code[pos];
			} while(t == ',');
		}

		if(t == TT_NEWLINE) {
			start = 1;
			line.offset++;
		} else {
			if(start && (t == TT_INT || t == TT_LABEL)) {
				line.pos = pos;
				line.offset = 0;
			}
			start = 0;
		}

		pos = advance_pointer(bc, pos);
	}
	return 1;
}

static void init_bytecode(struct B_bytecode *bc) {
	/*assert(sizeof(b_int16) == 2);*/
	bc->alloc = 0;
	bc->ncode = 0;
	bc->ndata = 0;
	bc->nstrings = 0;
	bc->nvars = 0;
	memset(bc->code, 0, MAX_CODE);
	memset(bc->strings, 0, MAX_CONST);
	memset(bc->variables, 0, MAX_VARIABLES * sizeof(struct B_variable));
}

int b_compile_string(struct B_bytecode *bc, const char *str) {
	struct string_input_reader str_reader;
	struct input_reader *reader;
	init_bytecode(bc);
	reader = init_string_reader(&str_reader, str);
	return compile_pass_1(bc, reader);
}

int b_compile_file(struct B_bytecode *bc, FILE *file) {
	struct file_input_reader file_reader;
	struct input_reader *reader;
	init_bytecode(bc);
	reader = init_file_reader(&file_reader, file);
	return compile_pass_1(bc, reader);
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

int b_decompile(const struct B_bytecode *bc, FILE *f) {
	b_int16 pos = 0, addr, next;
	b_int16 number, i;
	const char *str;

	while(pos < bc->ncode) {
		char c;
		unsigned char t = bc->code[pos++], s;
		switch(t) {
			case TT_ID :
			case TT_SID :
				number = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				
				for(i = 0; i < bc->nvars; i++) {
					if(bc->variables[i].offset == number) {
						number = i;
						break;
					}
				}
				assert(i < bc->nvars);
				number = bc->variables[number].name;
				
				fprintf(f, "%s ", &bc->strings[number + 1]);
				break;
			case TT_NARR :
			case TT_SARR :
				number = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				assert(number < bc->nvars);
				number = bc->variables[number].name;				
				fprintf(f, "%s ", &bc->strings[number + 1]);
				break;
			
			case TT_INT :
				number = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				fprintf(f, "%d ", number);
				break;
			case TT_STR :
				number = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				str = &bc->strings[number + 1];
				fputs("\"", f);
				out_string(str, f);
				fputs("\" ", f);
				break;
			case TT_LABEL :
				number = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				str = &bc->strings[number + 1];
				fprintf(f, "%s: ", str);
				break;
			case TT_NFUN :
			case TT_SFUN :
				number = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				fprintf(f, "%s ", ext_funs[number].name);
				break;
			case TT_NEWLINE : fprintf(f, "\n"); break;
			case TT_GOTO :
			case TT_GOSUB : {
				if(t == TT_GOTO)
					fputs("GOTO ", f);
				else
					fputs("GOSUB ", f);
next_dest:
				assert(bc->code[pos] == TT_INT); /* Should have been caught earlier */
				pos++;

				addr = *((b_int16 *)(bc->code + pos));
				pos += sizeof(number);
				if(bc->code[addr] == TT_INT) {
					number = *((b_int16 *)(bc->code + addr + 1));
					fprintf(f, "%d ", number);
				} else if(bc->code[addr] == TT_LABEL) {
					number = *((b_int16 *)(bc->code + addr + 1));
					fprintf(f, "%s ", &bc->strings[number + 1]);
				} else {
					/* Error that should've been caught earlier	*/
					return b_error("bad mojo @ %d", __LINE__);
				}

				if(bc->code[pos] == ',') {
					pos++;
					fputs(", ", f);
					goto next_dest;
				}

			} break;
			case TT_THEN :
				fputs("THEN ", f);
				if(bc->code[pos] == TT_INT) {
					/* IF ... THEN <line-number|label> */
					pos++;
					addr = *((b_int16 *)(bc->code + pos));
					pos += sizeof(number);
					number = *((b_int16 *)(bc->code + addr + 1));
					if(bc->code[addr] == TT_INT)
						fprintf(f, "%d ", number);
					else if(bc->code[addr] == TT_LABEL)
						fprintf(f, "%s ", &bc->strings[number + 1]);
				}
			break;
			case TT_NEQ : fputs("<> ", f); break;
			case TT_LE : fputs("<= ", f); break;
			case TT_GE : fputs(">= ", f); break;
			default :
					str = NULL;
					for(i = 0; keywords[i].name; i++)
						if(keywords[i].token == t) {
							str = keywords[i].name;
							break;
						}
					if(str)
						fprintf(f, "%s ", str);
					else
						fprintf(f, "%c ", t);
				break;
		}
	}
	return 1;
}

void b_show_info(const struct B_bytecode *bc, FILE *dest) {
	b_int16 i, n;
	b_int16 a;
	fprintf(dest, "Code size ......: %d bytes\n", bc->ncode);
	if(bc->nvars > 0) {
		fprintf(dest, "Variables ......: %d\n", bc->nvars);
		for(i = 0; i < bc->nvars; i++) {
			a = bc->variables[i].name;
			if(bc->variables[i].type == BT_NARR || bc->variables[i].type == BT_SARR)
				fprintf(dest, "  %04X %s(%d)\n", bc->variables[i].offset, &bc->strings[a + 1], bc->variables[i].size);
			else
				fprintf(dest, "  %04X %s\n", bc->variables[i].offset, &bc->strings[a + 1]);			
		}
	}

	if(bc->nstrings > 0) {
		fprintf(dest, "Strings ........: %d bytes\n", bc->nstrings);
		for(a = 0; a < bc->nstrings; ) {
			unsigned char len = *((unsigned char *)bc->strings + a);
			fprintf(dest, "  %04X %3d \"", a, bc->strings[a]);
			a++;
			out_string(bc->strings + a, dest);
			fputs("\"\n", dest);
			a += len + 1;
		}
	}
	if(bc->ndata > 0) {
		fprintf(dest, "Data ...........: %d\n", bc->ndata);
		for(i = 0; i < bc->ndata; i++) {
			a = bc->data[i];
			if(bc->code[a] == TT_INT) {
				n = *((b_int16 *)(bc->code + a + 1));
				fprintf(dest, "  %04X %d\n", i, n);
			} else if(bc->code[a] == '-') {
				a++;
				n = *((b_int16 *)(bc->code + a + 1));
				fprintf(dest, "  %04X -%d\n", i, n);
			} else if(bc->code[a] == TT_STR) {
				const char *str;
				n = *((b_int16 *)(bc->code + a + 1));
				str = &bc->strings[n + 1];
				fprintf(dest, "  %04X \"", i, n);
				out_string(str, dest);
				fputs("\"\n", dest);
			}
		}
	}
}

static int fix_identifier(const char *in, char *out, int outlen) {
	int len;
	if(!isalpha(in[0]))
		return b_error("name must start with alpha");
	for(len = 0; in[len]; len++) {
		if(len >= outlen) {
			b_error("name '%s' too long", in);
			return -1;
		}
		if(in[len] == '$') {
			out[len++] = '$';
			if(in[len] != '\0')
				return b_error("'$' must end name");
			break;
		} else {
			if(!isalnum(in[len]))
				return b_error("invalid character '%c' in name '%s'", in[len], in);
			out[len] = in[len] & ~32;
		}
	}
	out[len] = '\0';
	return len;
}

int b_register_ext_fun(const char *name, B_ext_function fun) {
	if(nfuns >= MAX_FUNS)
		return b_error("too many external functions (max:%d)", MAX_FUNS);
	if(!fix_identifier(name, ext_funs[nfuns].name, sizeof(ext_funs[nfuns].name)))
		return 0;
	ext_funs[nfuns].fun = fun;
	ext_funs[nfuns].type = strchr(name, '$') ? BT_STR : BT_INT;
	nfuns++;
	return 1;
}

struct io_header {
	char sig[3];
	unsigned char version;
	uint16_t bom;
	uint16_t chksum;
	b_int16 code_size;
	b_int16 strings_size;
	b_int16 nvars;
	b_int16 ndata;
};

/* The purpose of the checksum is to make sure that the interpreter that's
going to run the bytecode has the same functions as the one that was used
to compile it (If they differ you're going to have some hurt).
https://en.wikipedia.org/wiki/Fletcher%27s_checksum#Straightforward
I should maybe make sure the other parameters of the interpreter, such
as those MAX_CODE, MAX_CONST, etc definitions, are intact as well... */
static uint16_t get_checksum() {
	uint16_t sum1 = 0, sum2 = 0;
	int i, j;
	for(i = 0; i < nfuns; i++) {
		for(j = 0; ext_funs[i].name[j]; j++) {
			sum1 = (sum1 + ext_funs[i].name[j]) % 255;
			sum2 = (sum2 + sum1) % 255;
		}
	}
	return (sum2 << 8) | sum1;
}

int b_save_bytecode(const struct B_bytecode *bc, const char *filename) {
	struct io_header hdr;
	FILE *f;
	int rv = 0;

	f = fopen(filename, "wb");
	if(!f)
		return 0;

	strcpy(hdr.sig, "BC");
	hdr.version = FILE_VERSION;
	hdr.bom = 0xFEFF;
	hdr.chksum = get_checksum();
	hdr.code_size = bc->ncode;
	hdr.strings_size = bc->nstrings;
	hdr.nvars = bc->nvars;
	hdr.ndata = bc->ndata;

	if(fwrite(&hdr, sizeof hdr, 1, f) != 1)
		goto error;
	if(fwrite(bc->code, 1, hdr.code_size, f) != hdr.code_size)
		goto error;
	if(fwrite(bc->strings, 1, hdr.strings_size, f) != hdr.strings_size)
		goto error;
	if(fwrite(bc->variables, sizeof(struct B_variable), hdr.nvars, f) != hdr.nvars)
		goto error;
	if(fwrite(bc->data, sizeof(bc->data[0]), hdr.ndata, f) != hdr.ndata)
		goto error;
	rv = 1;

error:
	fclose(f);
	return rv;
}

int b_load_bytecode(struct B_bytecode *bc, const char *filename) {
	struct io_header hdr;
	FILE *f;
	int rv = 0;
	
	init_bytecode(bc);

	f = fopen(filename, "rb");
	if(!f)
		return 0;

	if(fread(&hdr, sizeof hdr, 1, f) != 1)
		goto error;

	if(strcmp(hdr.sig, "BC"))
		goto error;
	if(hdr.bom != 0xFEFF) {
		b_error("endianess issue");
		goto error;
	}
	/* TODO: if(hdr.chksum != get_checksum())... */
	bc->ncode = hdr.code_size;
	bc->nstrings = hdr.strings_size;
	bc->nvars = hdr.nvars;
	bc->ndata = hdr.ndata;

	if(fread(bc->code, 1, hdr.code_size, f) != hdr.code_size)
		goto error;
	if(fread(bc->strings, 1, hdr.strings_size, f) != hdr.strings_size)
		goto error;
	if(fread(bc->variables, sizeof(struct B_variable), hdr.nvars, f) != hdr.nvars)
		goto error;
	if(fread(bc->data, sizeof(bc->data[0]), hdr.ndata, f) != hdr.ndata)
		goto error;
	rv = 1;
	
error:
	fclose(f);
	return rv;
}

void b_init_runtime(struct B_runtime *rt, const struct B_bytecode *bc) {
	rt->bc = bc;
	rt->pos = 0;
	rt->sym = 0;
	rt->last_sym = 0;
	memset(rt->vram, 0, sizeof rt->vram);
	memset(rt->sram, 0, sizeof rt->sram);
	rt->stra = 1; /* The first byte of sram is reserved */
	rt->sublvl = 0;
	rt->forlvl = 0;
	rt->rindex = 0;
}

int b_show_variables(struct B_runtime *rt, FILE *dest) {
	int i, j;
	b_int16 a, p;
	const struct B_bytecode *bc = rt->bc;
	for(i = 0; i < bc->nvars; i++) {
		a = bc->variables[i].name;
		fprintf(dest, "%d: %s = ", i, &bc->strings[a + 1]);
		if(bc->variables[i].type == BT_INT) {
			p = bc->variables[i].offset;
			fprintf(dest, "%d\n", rt->vram[p]);
		} else if(bc->variables[i].type == BT_STR) {
			p = bc->variables[i].offset;
			a = rt->vram[p];
			fputs("\"", dest);
			out_string(rt->sram + a + 1, dest);
			fputs("\"\n", dest);
		} else if(bc->variables[i].type == BT_NARR) {
			p = bc->variables[i].offset;
			fputs("[\n", stdout);
			for(j = 0; j <= bc->variables[i].size; j++) {
				fprintf(dest, "  (%d) : %d\n", j, rt->vram[p+j]);
			}
			fputs("  ]\n", stdout);
		} else if(bc->variables[i].type == BT_SARR) {
			p = bc->variables[i].offset;
			fputs("[\n", stdout);
			for(j = 0; j <= bc->variables[i].size; j++) {
				a = rt->vram[p + j];
				if(a) {
					fprintf(dest, "  (%d) : \"", j);
					out_string(rt->sram + a + 1, dest);
					fprintf(dest, "\"\n");
				} else
					fprintf(dest, "  (%d) : null\n", j);
			}
			fputs("  ]\n", stdout);
		}
	}
	return 1;
}

struct gc_tracker {
	b_int16 vindex;
	b_int16 sindex;
};

static int gct_cmp(const void *ap, const void *bp) {
	struct gc_tracker *a = ap, *b = bp;
	return a->sindex - b->sindex;
}

/* Simple compacting garbage collector for the string variables */
int gc_strings(struct B_runtime *rt) {
	const struct B_bytecode *bc = rt->bc;
	struct gc_tracker tracker[MAX_SPACE]; /* ouch :( */
	b_int16 i, a = 1, ns = 0, offs;
	
	/* printf("** collecting\n"); */

	/* Step 1: Identify all the string variables and the locations they point to */
	for(i = 0; i < bc->nvars; i++) {
		if(bc->variables[i].type == BT_STR) {
			offs = bc->variables[i].offset;
			if(rt->vram[offs]) {
				tracker[ns].vindex = offs;
				tracker[ns].sindex = rt->vram[offs];
				ns++;
			}
		} else if(bc->variables[i].type == BT_SARR) {		
			for(offs = bc->variables[i].offset; offs <= bc->variables[i].offset + bc->variables[i].size; offs++) {
				if(rt->vram[offs]) {
					tracker[ns].vindex = offs;
					tracker[ns].sindex = rt->vram[offs];
					ns++;
				}
			}
		}
		assert(ns < MAX_SPACE);
	}

	/* Step 2: Sort them by their location; compacting won't work without it */
	qsort(tracker, ns, sizeof(struct gc_tracker), gct_cmp);

	/* Step 3: Compact them */
	for(i = 0; i < ns; i++) {
		unsigned len = (unsigned char)rt->sram[tracker[i].sindex] + 2;
		memmove(rt->sram + a, rt->sram + tracker[i].sindex, len);
		rt->vram[tracker[i].vindex] = a;
		a += len;
	}
	rt->stra = a;

	return 1;
}

static b_int16 save_string(struct B_runtime *rt, const char *str, b_int16 len) {
	b_int16 a = rt->stra;
	if(rt->stra + len + 2 > MAX_STRING) {
		if(!gc_strings(rt)) return 0;
		if(rt->stra + len + 2 > MAX_STRING) return 0; /* GC didn't help :( */
		a = rt->stra;
	}
	assert(len < 256);
	(unsigned char)rt->sram[rt->stra++] = (unsigned char)len;
	memcpy(rt->sram + rt->stra, str, len);
	rt->stra += len;
	rt->sram[rt->stra++] = '\0';
	return a;
}

static unsigned char next_sym(struct B_runtime *rt) {
	rt->last_sym = rt->sym;
	rt->pos = advance_pointer(rt->bc, rt->pos);
	rt->sym = rt->bc->code[rt->pos];
	return rt->sym;
}

#define peek(R, s) ((R)->sym == (s))

static int accept(struct B_runtime *rt, unsigned char s) {
    if (rt->sym == s) {
		unsigned char *opp = rt->bc->code + rt->pos + 1;
		b_int16 index;
		switch(s) {
			case TT_INT:
			case TT_ID:
			case TT_SID:
			case TT_NARR:
			case TT_SARR:
			case TT_NFUN:
			case TT_SFUN:
				rt->operand.n = *((b_int16 *)opp);
			break;
			case TT_STR:
				index = *((b_int16 *)opp);
				rt->operand.s = &rt->bc->strings[index];
			break;
		}
		next_sym(rt);
        return 1;
    }
    return 0;
}

static const char *rt_line_num(struct B_runtime *rt) {
	return get_line_num(&rt->line, rt->bc, rt->temp);
}

static int expect(struct B_runtime *rt, unsigned char s) {
    if (accept(rt, s))
        return 1;
	if(s > ' ')
		b_error("%s: %c expected", rt_line_num(rt), s);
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
			b_error("%s: '%s' expected", rt_line_num(rt), kw);
		else
			b_error("%s: unexpected symbol", rt_line_num(rt));
	}
    return 0;
}

typedef enum {
	EX_ERROR = 0,
	EX_NUMBER,
	EX_STRING
} ExprType;

typedef struct {
	ExprType type;
	b_int16 n;
	char s[256];
} Accumulator;

static b_int16 force_number(Accumulator *A) {
	if(A->type == EX_STRING) {
		A->type = EX_NUMBER;
		A->n = atoi(A->s);
	}
	return A->n;
}

static const char *force_string(Accumulator *A) {
	if(A->type == EX_NUMBER) {
		A->type = EX_STRING;
		sprintf(A->s, "%d", A->n);
		A->n = strlen(A->s);
	}
	return A->s;
}

static ExprType eval_expr(struct B_runtime *rt, Accumulator *A);

static b_int16 value_index(struct B_runtime *rt) {
	b_int16 index, acc;
	Accumulator A;
	if(accept(rt, TT_ID) || accept(rt, TT_SID)) {
		index = rt->operand.n;
		assert(index >= 0 && index < MAX_SPACE);
		return index;
	} else if(accept(rt, TT_NARR) || accept(rt, TT_SARR)) {
		const struct B_bytecode *bc = rt->bc;
		index = rt->operand.n;
		if(!expect(rt, '(')) return -2;
		if(!eval_expr(rt, &A)) return -2;
		acc = force_number(&A);
		if(acc > bc->variables[index].size || acc < 0) {
			b_int16 a = bc->variables[index].name;
			char *name = &bc->strings[a + 1];
			b_error("%s: index (%d) out of range %s(%d)", rt_line_num(rt), acc, name, bc->variables[index].size);
			return -2;
		}
		index = bc->variables[index].offset + acc;
		if(!expect(rt, ')')) return -2;
		assert(index >= 0 && index < MAX_SPACE);
		return index;
	}
	return -1;
}

static ExprType call_function(struct B_runtime *rt, struct ext_fun_item *exfun, Accumulator *A, int is_stmt) {

	/* Space for storing the aruments before the call.
	I did consider making them part of the B_runtime to save some
	space on the stack, but in the end decided against it */
	int argc = 0, i;
	Accumulator argv[MAX_ARGS], retval;
	struct B_variant argvv[MAX_ARGS];

	int expect_paren, has_args;

	/* The parenthesis around the arguments are optional at the
	statement level, but required at the expression level */
	if(is_stmt) {
		if(accept(rt, '('))
			expect_paren = 1;
		else
			expect_paren = 0;
	} else {
		if(!expect(rt, '(')) return EX_ERROR;
		expect_paren = 1;
	}

	if(expect_paren)
		has_args = !(accept(rt, ')'));
	else
		has_args = !(peek(rt, ':') || peek(rt, TT_NEWLINE));

	if(has_args) {
		do {
			if(argc >= MAX_ARGS)
				return b_error("%s: too many args to function", rt_line_num(rt));
			if(!eval_expr(rt, &argv[argc++])) return EX_ERROR;
		} while(accept(rt, ','));
		if(expect_paren) {
			if(!expect(rt, ')')) return EX_ERROR;
		}
	}

	A->s[0] = '\0';
	A->n = 0;
	
	/* TODO: This whole argv/argvv thing is messy and should be reworked */
	for(i = 0; i < argc; i++) {
		if(argv[i].type == EX_NUMBER) {
			argvv[i].type = BT_INT;
			argvv[i].v.n = argv[i].n;
		} else {
			assert(argv[i].type == EX_STRING);
			argvv[i].type = BT_STR;
			argvv[i].v.s = argv[i].s;
		}
	}
	
	if(!(exfun->fun)(rt, argc, argvv, A->s, &A->n)) return EX_ERROR;
	
	if(exfun->type == BT_STR) { 
		A->type = EX_STRING;
		if(!A->n)
			A->n = strlen(A->s);
	} else {
		A->type = EX_NUMBER;
	}	
	return A->type;
}

static ExprType eval_atom(struct B_runtime *rt, Accumulator *A) {
	A->type = EX_NUMBER;
	if(accept(rt, TT_INT))
		A->n = rt->operand.n;
	else if(peek(rt, TT_ID) || peek(rt, TT_NARR)) {
		b_int16 index = value_index(rt);
		if(index < 0) return EX_ERROR;
		A->n = rt->vram[index];
	} else if(accept(rt, TT_NFUN) || accept(rt, TT_SFUN)) {
		struct ext_fun_item *exfun = &ext_funs[rt->operand.n];
		if(!call_function(rt, exfun, A, 0)) return EX_ERROR;
	} else if(accept(rt, '(')) {
		if(!eval_expr(rt, A)) return EX_ERROR;
		if(!expect(rt, ')')) return EX_ERROR;
	} else if(accept(rt, TT_STR)) {
		A->n = (unsigned char)rt->operand.s[0];
		strcpy(A->s, rt->operand.s + 1);
		A->type = EX_STRING;
	} else if(peek(rt, TT_SID) || peek(rt, TT_SARR)) {
		b_int16 index = value_index(rt), ptr;
		if(index < 0) return EX_ERROR;
		ptr = rt->vram[index];
		if(!ptr)
			return b_error("%s: uninitialized string", rt_line_num(rt));
		assert(ptr < MAX_STRING);
		A->n = (unsigned char)rt->sram[ptr];
		strncpy(A->s, rt->sram + ptr + 1, A->n);
		A->s[A->n] = '\0';
		A->type = EX_STRING;
	} else
		return b_error("%s: invalid expression", rt_line_num(rt));
	return A->type;
}

static ExprType eval_unary(struct B_runtime *rt, Accumulator *A) {
	if(accept(rt, '+') || accept(rt, '-')) {
		unsigned char sym = rt->last_sym;
		if(!eval_atom(rt, A)) return 0;
		force_number(A);
		if(sym == '-')
			A->n = -A->n;
		assert(A->type == EX_NUMBER);
		return A->type;
	}
	return eval_atom(rt, A);
}

static ExprType eval_factor(struct B_runtime *rt, Accumulator *A) {
	if(!eval_unary(rt, A)) return 0;
	if(peek(rt, '*') || peek(rt, '/') || peek(rt, TT_MOD)) {
		force_number(A);
		while(accept(rt, '*') || accept(rt, '/') || accept(rt, TT_MOD)) {
			Accumulator B;
			unsigned char sym = rt->last_sym;
			if(!eval_unary(rt, &B)) return 0;
			force_number(&B);
			switch(sym) {
				case '*': A->n *= B.n; break;
				case '/':
					if(B.n == 0)
						return b_error("%s: divide by zero", rt_line_num(rt));
					A->n /= B.n;
					break;
				case TT_MOD:
					if(B.n == 0)
						return b_error("%s: divide by zero", rt_line_num(rt));
					A->n %= B.n;
					break;
			}
		}
		A->type = EX_NUMBER;
	}
	return A->type;
}

static ExprType eval_term(struct B_runtime *rt, Accumulator *A) {
	if(!eval_factor(rt, A)) return 0;
	if(peek(rt, '+') || peek(rt, '-')) {
		force_number(A);
		while(accept(rt, '+') || accept(rt, '-')) {
			Accumulator B;
			unsigned char sym = rt->last_sym;
			if(!eval_factor(rt, &B)) return 0;
			force_number(&B);
			switch(sym) {
				case '+': A->n += B.n; break;
				case '-': A->n -= B.n; break;
			}
		}
		A->type = EX_NUMBER;
	}
	return A->type;
}

static ExprType eval_cond(struct B_runtime *rt, Accumulator *A) {
	if(!eval_term(rt, A)) return 0;
	if(accept(rt, '=') || accept(rt, '>') || accept(rt, '<')
		 || accept(rt, TT_NEQ) || accept(rt, TT_LE) || accept(rt, TT_GE)) {
		unsigned char sym = rt->last_sym;
		Accumulator B;
		if(!eval_term(rt, &B)) return 0;
		if(A->type == EX_NUMBER) {	
			force_number(&B);			
			switch(sym) {
				case '=': A->n = A->n == B.n; break;
				case '>': A->n = A->n > B.n; break;
				case '<': A->n = A->n < B.n; break;
				case TT_NEQ : A->n = A->n != B.n; break;
				case TT_LE  : A->n = A->n <= B.n; break;
				case TT_GE  : A->n = A->n >= B.n; break;
			}			
		} else {
			force_string(&B);
			switch(sym) {
				case '=': A->n = !strcmp(A->s, B.s); break;
				case '>': A->n = strcmp(A->s, B.s) > 0; break;
				case '<': A->n = strcmp(A->s, B.s) < 0; break;
				case TT_NEQ : A->n = strcmp(A->s, B.s) != 0; break;
				case TT_LE  : A->n = strcmp(A->s, B.s) <= 0; break;
				case TT_GE  : A->n = strcmp(A->s, B.s) >= 0; break;
			}
			A->type = EX_NUMBER;
		}
	}
	return A->type;
}

static ExprType eval_not(struct B_runtime *rt, Accumulator *A) {
	if(accept(rt, TT_NOT)) {
		if(!eval_cond(rt, A)) return 0;
		force_number(A);		
		A->n = !A->n;
		assert(A->type == EX_NUMBER);
		return A->type;
	} else
		return eval_cond(rt, A);
}

static ExprType eval_and(struct B_runtime *rt, Accumulator *A) {
	if(!eval_not(rt, A)) return 0;
	if(peek(rt, TT_AND)) {
		force_number(A);
		while(accept(rt, TT_AND)) {
			Accumulator B;
			if(!eval_not(rt, &B)) return 0;
			force_number(&B);		
			A->n = A->n && B.n;
		}
		assert(A->type == EX_NUMBER);
		return A->type;
	}
	return A->type;
}

static ExprType eval_expr(struct B_runtime *rt, Accumulator *A) {
	if(!eval_and(rt, A)) return 0;
	if(peek(rt, TT_OR)) {
		force_number(A);
		while(accept(rt, TT_OR)) {
			Accumulator B;
			if(!eval_and(rt, &B)) return 0;
			force_number(&B);
			A->n = A->n || B.n;
		}
		assert(A->type == EX_NUMBER);
		return A->type;
	}
	return A->type;
}

static void change_location(struct B_runtime *rt, b_int16 new_pos) {
	rt->pos = new_pos;
	rt->sym = rt->bc->code[rt->pos];
}

static int execute(struct B_runtime *rt) {
	b_int16 index, t_pos;
	Accumulator A;

	const struct B_bytecode *bc = rt->bc;

	while(rt->pos < bc->ncode) {
line_start:
		/* Gobble extra newlines */
		while(accept(rt, TT_NEWLINE))
			rt->line.offset++;
		t_pos = rt->pos;
		if(accept(rt, TT_INT) || accept(rt, TT_LABEL)) {
			rt->line.pos = t_pos;
			rt->line.offset = 0;
		}
#if STRICT_LINE_NUMS
		else return b_error("%s: line number expected", rt_line_num(rt));
#endif

stmt_start:
		do {
			if(accept(rt, TT_PRINT)) {
				while(!peek(rt, ':') && !peek(rt, TT_NEWLINE)) {
					
					if(!eval_expr(rt, &A)) return 0;
					b_out_string(rt, force_string(&A));
					
					if(accept(rt, ','))
						b_out_string(rt, " ");
					else if(accept(rt, ';'))
						b_out_string(rt, "\t");
				}
				b_out_string(rt, "\n");
			} else if(accept(rt, TT_INPUT)) {
				char *p, *q;
				b_int16 start = rt->pos;
redo_from_start:
				if(accept(rt, TT_STR)) {
					printf("%s ", rt->operand.s + 1);
					if(!accept(rt, ',') && !expect(rt, ';')) return 0;
				} else {
					printf("? ");
				}
				p = A.s;
				if(!b_in_string(rt, A.s, sizeof(A.s)))
					return b_error("%s: unable to read line", rt_line_num(rt));
				while(p[0] && strchr(" \t\r\n", p[0])) p++;
				q = p;
				do {
					unsigned char sym = rt->sym;
					if(!p[0]) {
						b_error("Redo from start");
						change_location(rt, start);
						goto redo_from_start;
					}
					while(q[0] && !strchr(" \t\r\n", q[0])) q++;
					if(q[0]) {
						q[0] = '\0';
						q++;
						while(q[0] && strchr(" \t\r\n", q[0])) q++;
					}
					
					index = value_index(rt);
					if(index < 0) {
						if(index == -1)
							b_error("%s: Variable expected", rt_line_num(rt));
						return 0;
					}
					if(sym == TT_ID || sym == TT_NARR) {
						rt->vram[index] = atoi(p);
					} else if (sym == TT_SID || sym == TT_SARR) {
						if(q - p > 255)
							return b_error("%s: input string too long", rt_line_num(rt));
						rt->vram[index] = save_string(rt, p, q - p);
						if(!rt->vram[index])
							return b_error("%s: out of string memory", rt_line_num(rt));
					} else 
						return b_error("bad mojo @ %d", __LINE__);
					p = q;
				} while(accept(rt, ','));

			} else if(accept(rt, TT_IF)) {
				if(!eval_expr(rt, &A)) return 0;
				if(!force_number(&A)) {
					while(rt->sym != TT_NEWLINE)
						next_sym(rt);
				} else {
					if(accept(rt, TT_GOTO)) {
						if(!accept(rt, TT_INT))
							return b_error("%s: destination line expected", rt_line_num(rt));
						change_location(rt, rt->operand.n);
						goto line_start;
					}
					if(!expect(rt, TT_THEN)) return 0;
					if(accept(rt, TT_INT)) {
						/* IF ... THEN <line-number> */
						change_location(rt, rt->operand.n);
						goto line_start;
					}
					goto stmt_start;
				}
			} else if(accept(rt, TT_LET)
				|| peek(rt, TT_ID)|| peek(rt, TT_SID)|| peek(rt, TT_NARR) || peek(rt, TT_SARR)) {
				do {
					unsigned char sym = rt->sym;
					index = value_index(rt);
					if(index < 0) {
						if(index == -1)
							b_error("%s: Variable expected", rt_line_num(rt));
						return 0;
					}
					if(!expect(rt, '=')) return 0;
					
					if(!eval_expr(rt, &A)) return 0;
						
					if(sym == TT_ID || sym == TT_NARR) {
						rt->vram[index] = force_number(&A);
					} else if (sym == TT_SID || sym == TT_SARR) {
						force_string(&A);
						assert(A.n == strlen(A.s) && A.n <= 256);
						rt->vram[index] = save_string(rt, A.s, A.n);
						if(!rt->vram[index])
							return b_error("%s: out of string memory", rt_line_num(rt));
					} else 
						return b_error("bad mojo @ %d", __LINE__);
				} while(accept(rt, ','));
			} else if(accept(rt, TT_GOTO)) {
				if(!accept(rt, TT_INT))
					return b_error("%s: destination expected", rt_line_num(rt));

				change_location(rt, rt->operand.n);
				goto line_start;
			} else if(accept(rt, TT_GOSUB)) {
				if(!accept(rt, TT_INT))
					return b_error("%s: destination expected", rt_line_num(rt));

				if(rt->sublvl >= MAX_SUB)
					return b_error("%s: too many nested subroutine calls", rt_line_num(rt));

				rt->substk[rt->sublvl].pos = rt->pos;
				rt->substk[rt->sublvl].line.pos = rt->line.pos;
				rt->substk[rt->sublvl].line.offset = rt->line.offset;
				rt->sublvl++;
				change_location(rt, rt->operand.n);
				goto line_start;
			} else if(accept(rt, TT_ON)) {

				int dest = -1, count = 1, gosub;
				if(!eval_expr(rt, &A)) return 0;
				force_number(&A);
				if(accept(rt, TT_GOTO))
					gosub = 0;
				else if(accept(rt, TT_GOSUB))
					gosub = 1;
				else
					return b_error("%s: GOTO or GOSUB expected in ON", rt_line_num(rt));

				do {
					if(!accept(rt, TT_INT))
						return b_error("%s: destination expected", rt_line_num(rt));

					if(count == A.n)
						dest = rt->operand.n;
					count++;
				} while (accept(rt, ','));

				if(dest >= 0) {
					if(gosub) {
						rt->substk[rt->sublvl].pos = rt->pos;
						rt->substk[rt->sublvl].line.pos = rt->line.pos;
						rt->substk[rt->sublvl].line.offset = rt->line.offset;
						rt->sublvl++;
					}
					change_location(rt, dest);
					goto line_start;
				}

			} else if(accept(rt, TT_RETURN)) {
				if(rt->sublvl == 0)
					return b_error("%s: bad return", rt_line_num(rt));

				--rt->sublvl;
				rt->line.pos = rt->substk[rt->sublvl].line.pos;
				rt->line.offset = rt->substk[rt->sublvl].line.offset;
				change_location(rt, rt->substk[rt->sublvl].pos);
				/* What came after the gosub that got us here? */
				if(accept(rt, TT_NEWLINE))
					goto line_start;
				else if(accept(rt, ':'))
					goto stmt_start;
				else
					return b_error("%s: bad token after GOSUB", rt_line_num(rt));

			} else if(accept(rt, TT_FOR)) {
				b_int16 var, start, end, step;
				if(!accept(rt, TT_ID))
					return b_error("%s: loop variable expected", rt_line_num(rt));

				var = rt->operand.n;
				if(!expect(rt, '=')) return 0;
				if(!eval_unary(rt, &A)) return 0;
				start = force_number(&A);
				if(!expect(rt, TT_TO)) return 0;
				if(!eval_unary(rt, &A)) return 0;
				end = force_number(&A);	
				if(accept(rt, TT_STEP)) {
					if(!eval_unary(rt, &A)) return 0;
					step = force_number(&A);	
				} else
					step = 1;

				if(rt->forlvl >= MAX_FOR)
					return b_error("%s: too many nested for loops", rt_line_num(rt));

				rt->vram[var] = start;
				rt->forstk[rt->forlvl].var = var;
				rt->forstk[rt->forlvl].sign = start < end ? 1 : -1;
				rt->forstk[rt->forlvl].end = end;
				rt->forstk[rt->forlvl].pos = rt->pos;
				rt->forstk[rt->forlvl].step = step;
				rt->forlvl++;
			} else if(accept(rt, TT_NEXT)) {
				b_int16 var, lvl = rt->forlvl - 1, next;
				if(rt->forlvl < 0)
					return b_error("%s: misplaced next", rt_line_num(rt));

				if(accept(rt, TT_ID)) {
					var = rt->operand.n;
					while(rt->forstk[lvl].var != var) {
						if(lvl == 0)
							return b_error("%s: unrelated next", rt_line_num(rt));
						lvl--;
					}
				} else {
					var = rt->forstk[lvl].var;
				}
				next = rt->vram[var] + rt->forstk[lvl].step;
				if((rt->forstk[lvl].sign > 0 && next <= rt->forstk[lvl].end)
					|| (rt->forstk[lvl].sign < 0 && next >= rt->forstk[lvl].end)) {
					rt->vram[var] = next;
					change_location(rt, rt->forstk[lvl].pos);
					if(lvl < rt->forlvl - 1) {
						rt->forlvl = lvl + 1;
					}
					/* What came after the FOR that got us here? */
					if(accept(rt, TT_NEWLINE)) {
						goto line_start;
					} else if(accept(rt, ':')) {
						goto stmt_start;
					} else
						/* This shouldn't happen, because it would've been caught
						when the FOR was originally processed. */
						return b_error("bad mojo @ %d", __LINE__);

				} else {
					/* loop is done */
					rt->forlvl--;
				}
			} else if(accept(rt, TT_DATA)) {
				/* DATA's already processed; Ignore the rest of the statement */
				while(rt->sym != TT_NEWLINE && rt->sym != ':')
					next_sym(rt);
			} else if(accept(rt, TT_READ)) {
				do {
					unsigned char sym = rt->sym;
					b_int16 a;
					b_int16 n;
					if(rt->rindex >= bc->ndata)
						return b_error("%s: read too much data", rt_line_num(rt));
					a = bc->data[rt->rindex++];
					
					index = value_index(rt);
					if(index < 0) {
						if(index == -1)
							b_error("%s: Variable expected", rt_line_num(rt));
						return 0;
					}
					
					if(sym == TT_ID || sym == TT_NARR) {
						if(bc->code[a] != TT_INT && bc->code[a] != '-')
							return b_error("%s: numeric data expected", rt_line_num(rt));
						if(bc->code[a] == TT_INT) {
							n = *((b_int16 *)(bc->code + a + 1));
						} else if(bc->code[a] == '-') {
							a++;
							assert(bc->code[a] == TT_INT); /* would've been caught already */
							n = -*((b_int16 *)(bc->code + a + 1));
						}
						rt->vram[index] = n;
					} else if (sym == TT_SID || sym == TT_SARR) {
						const char *str;
						unsigned char len;
						if(bc->code[a] != TT_STR)
							return b_error("%s: string data expected", rt_line_num(rt));

						n = *((b_int16 *)(bc->code + a + 1));

						len = (unsigned char)bc->strings[n];
						str = &bc->strings[n + 1];

						rt->vram[index] = save_string(rt, str, len);
						if(!rt->vram[index])
							return b_error("%s: out of string memory", rt_line_num(rt));
					} else 
						return b_error("bad mojo @ %d", __LINE__);
					
				} while(accept(rt, ','));
			} else if(accept(rt, TT_RESTORE)) {
				rt->rindex = 0;
			} else if(accept(rt, TT_NFUN) || accept(rt, TT_SFUN)) {
				/* FIXME
				struct ext_fun_item *exfun = &ext_funs[rt->operand.n];
				if(!call_function(rt, exfun, &acc, sacc, 1)) return 0;
				*/
			} else if(accept(rt, TT_DIM)) {
				/* DIM statements are handled in the compile_pass_3 step */
				while(rt->sym != TT_NEWLINE)
					next_sym(rt);
			} else if(accept(rt, TT_END)) {
				return 1;
			} else if(accept(rt, TT_NEWLINE)) {
				/* You'll get this on lines like `60 REM a comment` */
				goto line_start;
			} else
				return b_error("%s: statement expected", rt_line_num(rt));

		} while(accept(rt, ':'));
		
		if(accept(rt, TT_NEWLINE))
			rt->line.offset++;
		else
			return b_error("%s: newline expected", rt_line_num(rt));
	}
	return 1;
}

int b_eval(struct B_runtime *rt) {
	rt->line.pos = -1; 
	rt->line.offset = 0;
	change_location(rt, 0);
	return execute(rt);
}

/*=============================================================================*/

int b_verify_args(struct B_runtime *rt, const char *fmt, b_int16 argc, struct B_variant argv[], const char *name) {
	int i,j;
	for(i = 0, j = 0; fmt[i]; i++) {
		if(j >= argc)
			return b_error("%s: too few arguments to %s(%s)", rt_line_num(rt), name, fmt);

		if(isalpha(fmt[i])) {
			if(argv[j].type != BT_INT)
			return b_error("%s: parameter %d of %s(%s) must be numeric", rt_line_num(rt), j + 1, name, fmt);
			j++;
		} else if(fmt[i] == '$') {
			if(argv[j].type != BT_STR)
				return b_error("%s: parameter %d of %s(%s) must be a string", rt_line_num(rt), j + 1, name, fmt);
			j++;
		} else if(fmt[i] == '?') {
			j++;
		} else if(strchr(" ,", fmt[i])) {
			continue;
		} else {
			/* Should never happen :( */
			return b_error("%c is invalid in b_verify_args in %s", fmt[i], name);
		}
	}
	return 1;
}

static int ext_abs(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)sacc;
	if(!b_verify_args(rt, "n", argc, argv, "ABS")) return 0;
	if(argv[0].v.n < 0)
		*acc = -argv[0].v.n;
	else
		*acc = argv[0].v.n;
	return 1;
}

static int ext_len(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)sacc;
	if(!b_verify_args(rt, "$", argc, argv, "LEN")) return 0;
	*acc = strlen(argv[0].v.s);
	return 1;
}

static int ext_leftS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	b_int16 len;
	if(!b_verify_args(rt, "$, n", argc, argv, "LEFT$")) return 0;
	len = strlen(argv[0].v.s);
	if(argv[1].v.n < len) {
		len = argv[1].v.n;
	}
	strncpy(sacc, argv[0].v.s, len);
	sacc[len] = '\0';
	*acc = len;
	return 1;
}

static int ext_rightS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	b_int16 len, n, p;
	if(!b_verify_args(rt, "$, n", argc, argv, "RIGHT$")) return 0;
	len = strlen(argv[0].v.s);
	n = argv[1].v.n;
	if(n < len)
		p = len - n;
	else {
		p = 0;
		n = len;
	}

	strncpy(sacc, argv[0].v.s + p, n);
	sacc[n] = '\0';
	*acc = n;
	return 1;
}

static int ext_midS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	b_int16 len, n, p;
	if(!b_verify_args(rt, "$, n, m", argc, argv, "MID$")) return 0;
	len = strlen(argv[0].v.s);

	p = argv[1].v.n - 1;
	n = argv[2].v.n;

	if(p + n >= len)
		n = len - p;

	if(n < 0)
		n = 0;
	else
		strncpy(sacc, argv[0].v.s + p, n);

	sacc[n] = '\0';
	*acc = n;
	return 1;
}

static int ext_instr(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	const char *f;
	(void)sacc;
	if(!b_verify_args(rt, "$, $", argc, argv, "INSTR")) return 0;
	f = (const char *)strstr(argv[0].v.s, argv[1].v.s);
	if(f)
		*acc = (f - argv[0].v.s) + 1;
	else
		*acc = 0;
	return 1;
}

static int ext_strS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)acc;
	if(!b_verify_args(rt, "n", argc, argv, "STR$")) return 0;
	sprintf(sacc, "%d", argv[0].v.n);
	return 1;
}

static int ext_val(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)sacc;
	if(!b_verify_args(rt, "$", argc, argv, "VAL")) return 0;
	*acc = atoi(argv[0].v.s);
	return 1;
}

static int ext_chrS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	if(!b_verify_args(rt, "n", argc, argv, "CHR$")) return 0;
	sacc[0] = argv[0].v.n;
	sacc[1] = '\0';
	*acc = 1;
	return 1;
}

static int ext_asc(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)sacc;
	if(!b_verify_args(rt, "$", argc, argv, "ASC")) return 0;
	*acc = argv[0].v.s[0];
	return 1;
}

static int ext_trimS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	char *p;
	int len;
	if(!b_verify_args(rt, "$", argc, argv, "TRIM$")) return 0;
	p = argv[0].v.s;
	while(p[0] && strchr(" \t\r\n", p[0])) p++;
	len = strlen(p);
	while(len > 0 && strchr(" \t\r\n", p[len-1])) len--;
	strncpy(sacc, p, len);
	sacc[len] = '\0';
	*acc = len;
	return 1;
}

static int ext_ucaseS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	char *p, *q = sacc;
	if(!b_verify_args(rt, "$", argc, argv, "UCASE$")) return 0;
	for(p = argv[0].v.s; p[0]; p++) {
		if(p[0] >= 'a' && p[0] <= 'z')
			*(q++) = p[0] & ~32;
		else
			*(q++) = p[0];
	}
	*q = '\0';
	*acc = p - argv[0].v.s;
	return 1;
}

static int ext_lcaseS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	char *p, *q = sacc;
	if(!b_verify_args(rt, "$", argc, argv, "LCASE$")) return 0;
	for(p = argv[0].v.s; p[0]; p++) {
		if(p[0] >= 'A' && p[0] <= 'Z')
			*(q++) = p[0] | 32;
		else
			*(q++) = p[0];
	}
	*q = '\0';
	*acc = p - argv[0].v.s;
	return 1;
}

int b_register_std_funs( void ) {
	if(!b_register_ext_fun("ABS", ext_abs)) return 0;
	if(!b_register_ext_fun("LEN", ext_len)) return 0;
	if(!b_register_ext_fun("INSTR", ext_instr)) return 0;
	if(!b_register_ext_fun("LEFT$", ext_leftS)) return 0;
	if(!b_register_ext_fun("RIGHT$", ext_rightS)) return 0;
	if(!b_register_ext_fun("MID$", ext_midS)) return 0;
	if(!b_register_ext_fun("STR$", ext_strS)) return 0;
	if(!b_register_ext_fun("VAL", ext_val)) return 0;
	if(!b_register_ext_fun("CHR$", ext_chrS)) return 0;
	if(!b_register_ext_fun("ASC", ext_asc)) return 0;
	if(!b_register_ext_fun("TRIM$", ext_trimS)) return 0;
	if(!b_register_ext_fun("UCASE$", ext_ucaseS)) return 0;
	if(!b_register_ext_fun("LCASE$", ext_lcaseS)) return 0;
	return 1;
}
