#include <stdio.h>
#include <stdarg.h>
#include <assert.h>

#include "basic.h"

/* Size of the buffer that will hold string constants and
identifiers during parsing */
#define LEXEME_SIZE	256

#define REAL_ADDR(area,ptr) ((void*)&area[ptr])

#define GET_OPERAND(code, addr) ((void *)&code[addr + 1])

static b_ptr next_instruction(unsigned char *code, b_ptr addr);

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

typedef enum {
	I_NOP,
	I_AT, 
	I_EOS,
	I_PUSHL_N, I_PUSHL_S, /* Push Literal */
	I_PUSHV_N, I_PUSHV_S, /* Push Variable */
	I_POPV_N, I_POPV_S,	  /* Pop Variable */
	I_PRINT, I_PUTS,
	I_GOTO, I_GOSUB, I_RET,
	I_END,
} Instruction;

/* Types of variables that might be in the program */
enum B_vtype {BT_INT, BT_STR, BT_NARR, BT_SARR, BT_UNKN};

typedef struct B_variable {
	b_ptr name;
	unsigned char type;
	unsigned char dim;
	b_ptr offset;
	b_ptr next;
} B_variable;

typedef struct B_string_head {
	unsigned char len;
	b_ptr next;
} B_string_head;

typedef struct B_label {	
	b_ptr at;
	b_ptr next;
} B_label;

typedef struct parser {
	
	struct input_reader *reader;
	
	b_ptr last_at;
	char linenumber[LEXEME_SIZE + 1];

	char lexemes[2][LEXEME_SIZE + 1];
	int clexeme;
	
	char *lexeme;
	b_int16 lpos;
	
	/* Storage for code */
	unsigned char code[MAX_CODE];
	b_ptr ncode;
	
	unsigned char last_code;
	
	/* Storage for string literals
	and other constant meta */
	char meta[MAX_CONST];
	b_ptr metasize;
	
	b_ptr strings;
	
	b_ptr vars;
	
	b_ptr labels;
	
	b_ptr vspace;
	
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

static const char *parser_line(Parser *parser) {
	if(parser->code[parser->last_at] == I_AT) {
		b_int16 num = *(b_int16 *)REAL_ADDR(parser->code, parser->last_at + 1);	
#ifdef __TURBOC__
		sprintf(parser->linenumber, "%d", num);
#else
#  error TODO: snprintf
#endif
	} else {
#ifdef __TURBOC__
		sprintf(parser->linenumber, "start");
#else
#  error TODO: snprintf
#endif
	}
	assert(strlen(parser->linenumber) < LEXEME_SIZE);
	return parser->linenumber;
}

#define EMIT_ERROR 0xFFFF

static b_ptr emit_code(Parser *parser, unsigned char code) {
	b_ptr addr = parser->ncode;
	if(parser->ncode >= MAX_CODE) {
		b_error("%s: insufficient code space", parser_line(parser));
		return EMIT_ERROR;
	}
	parser->code[parser->ncode++] = code;
	parser->last_code = code;
	return addr;
}

static b_ptr emit_number(Parser *parser, b_int16 number) {
	b_ptr addr = parser->ncode;
	if(parser->ncode + sizeof(number) > MAX_CODE) {
		b_error("%s: insufficient code space", parser_line(parser));
		return EMIT_ERROR;
	}
	*((b_int16 *)(parser->code + parser->ncode)) = number;
	parser->ncode += sizeof(number);
	return addr;
}

static b_ptr emit_pointer(Parser *parser, b_ptr ptr) {
	b_ptr addr = parser->ncode;
	if(parser->ncode + sizeof(ptr) > MAX_CODE) {
		b_error("%s: insufficient code space", parser_line(parser));
		return EMIT_ERROR;
	}
	*((b_ptr *)(parser->code + parser->ncode)) = ptr;
	parser->ncode += sizeof(ptr);
	return addr;
}

static b_ptr const_alloc(Parser *parser, b_ptr size) {
	b_ptr ptr = parser->metasize;
	if(ptr + size > MAX_CONST) 
		return b_error("out of const space");
	parser->metasize += size;
	return ptr;
}

static b_ptr emit_string(Parser *parser, const char *str, unsigned char len) {
	B_string_head *head;
	
	b_ptr addr = const_alloc(parser, sizeof(struct B_string_head) + len + 1), p;
	
	head = REAL_ADDR(parser->meta, addr);
	head->len = len;
	head->next = parser->strings;
	p = addr + sizeof(struct B_string_head);
	strncpy(REAL_ADDR(parser->meta, p), str, len);
	parser->meta[p + len] = '\0';
	
	parser->strings = addr;
	
	return addr;
}

static b_ptr intern_string(Parser *parser, const char *str, unsigned char len) {
	b_ptr a = parser->strings;
	while(a) {
		B_string_head *head = REAL_ADDR(parser->meta, a);
		char *dstr = REAL_ADDR(parser->meta, a + sizeof(struct B_string_head));
		if(len == head->len && !strcmp(str, dstr))
			return a;
		a = head->next;
	}
	return emit_string(parser, str, len);
}

#define EMIT_CODE(P, code) if(emit_code(P, code) == EMIT_ERROR) return 0
#define EMIT_NUMBER(P, number) if(emit_number(P, number) == EMIT_ERROR) return 0
#define EMIT_POINTER(P, ptr) if(emit_pointer(P, ptr) == EMIT_ERROR) return 0
#define EMIT_STRING(P, str, len) if(emit_string(P, str, len) == EMIT_ERROR) return 0
#define INTERN_STRING(P, str, len) if(intern_string(P, str, len) == EMIT_ERROR) return 0


static b_ptr get_variable(Parser *parser, const char *name) {
	b_ptr varptr = parser->vars;
	B_variable *var;
	while(varptr) {
		const char *vname;
		var = REAL_ADDR(parser->meta, varptr);
		vname = REAL_ADDR(parser->meta, var->name + sizeof(struct B_string_head));
		if(!strcmp(vname, name))
			return varptr;
		varptr = var->next;
	}
	
	varptr = const_alloc(parser, sizeof(struct B_variable));
	if(!varptr) return 0;
	var = REAL_ADDR(parser->meta, varptr);
	var->name = intern_string(parser, name, strlen(name));
	var->type = BT_UNKN;
	var->dim = 0;
	var->offset = 0;
	var->next = parser->vars;
	parser->vars = varptr;
}


static b_ptr set_label(Parser *parser, b_ptr at) {
	B_label *label;
	b_ptr label_ptr = const_alloc(parser, sizeof *label);
	if(!label_ptr) return 0;
	label = REAL_ADDR(parser->meta, label_ptr);
	label->at = at;
	label->next = parser->labels;
	parser->labels = label_ptr;
	return label_ptr;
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

/* Operators recognised by the lexer */
#define OPERATORS "+-*/()=<>,;:"

static int get_token(Parser *parser) {
	int c, i, k;

restart:
	do {
		c = get_char(parser);
		if(!c) return TT_EOF;
	} while(strchr(" \t\r", c));

	if(c == '\n')
		return TT_NEWLINE;
	else if(strchr(OPERATORS, c)) {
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
				b_error("%s: token too big", parser_line(parser));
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
		while(isalnum(c)) {
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("%s: token too big", parser_line(parser));
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = (c >= 'a' && c <= 'z') ? c & ~32 : c;
			c = get_char(parser);
		}
		if(c == '$') {
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("%s: token too big", parser_line(parser));
				return TT_ERROR;
			}
			parser->lexeme[parser->lpos++] = c;
		} else
			unget_char(parser);
		parser->lexeme[parser->lpos] = '\0';
		if(!strcmp(parser->lexeme, "REM")) {
			do {
				c = get_char(parser);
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
		c = get_char(parser);
		while(c != '"') {
			if(!c || c == '\n' || c == EOF) {
				b_error("%s: unterminated string constant", parser_line(parser));
				return TT_ERROR;
			}
			if(parser->lpos >= LEXEME_SIZE) {
				b_error("%s: token too big", parser_line(parser));
				return TT_ERROR;
			}
			if(c == '\\') {
				c = get_char(parser);
				if(!c || c == '\n' || c == EOF) {
					b_error("%s: unterminated string constant", parser_line(parser));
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
	b_error("%s: unexpected token %d '%c'", parser_line(parser), c, c);
	return TT_ERROR;
}

#define peek(P, s) ((P)->token == (s))

static int next_sym(Parser *parser) {
	parser->last_token = parser->token;
	parser->token = get_token(parser);
	
	parser->clexeme = (++parser->clexeme) & 0x1;
	parser->lexeme = parser->lexemes[parser->clexeme];
	
	return parser->token;
}

static const char *last_lexeme(Parser *parser) {
	return parser->lexemes[(parser->clexeme + 1) & 0x1];
}

static int accept(Parser *parser, unsigned char s) {
    if (parser->token == s) {
		next_sym(parser);
        return 1;
    }
    return 0;
}

static int expect(Parser *parser, unsigned char s) {
    if (accept(parser, s))
        return 1;
	if(parser->token == TT_ERROR) return 0;
	if(s > ' ')
		b_error("%s: %c expected", parser_line(parser), s);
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
			b_error("%s: '%s' expected", parser_line(parser), kw);
		else
			b_error("%s: unexpected symbol", parser_line(parser));
	}
    return 0;
}

static int parse_atom(Parser *parser) {
	if(accept(parser, TT_INT)) {
		EMIT_CODE(parser, I_PUSHL_N);
		EMIT_NUMBER(parser, atoi(parser->lexeme));
	} else if(accept(parser, TT_STR)) {
		b_ptr a = intern_string(parser, parser->lexeme, parser->lpos);
		if(a == EMIT_ERROR) return 0;
		EMIT_CODE(parser, I_PUSHL_S);
		EMIT_POINTER(parser, a);
	} else if(accept(parser, TT_ID) || accept(parser, TT_SID)) {
		B_variable *var;
		b_ptr a = get_variable(parser, parser->lexeme);
		if(!a) return 0;
		var = REAL_ADDR(parser->meta, a);
		if(var->type == BT_UNKN) {
			/* Newly created variable */
			if(parser->last_token == TT_ID) {
				var->type = BT_INT;
				var->offset = parser->vspace;
				parser->vspace += sizeof(b_int16);
			} else {
				var->type = BT_STR;
				var->offset = parser->vspace;
				parser->vspace += 257;
			}
		}
		if(var->type == BT_INT) {
			EMIT_CODE(parser, I_PUSHV_N);
		} else {
			EMIT_CODE(parser, I_PUSHV_S);		
		}
		EMIT_POINTER(parser, var->offset);
	} else
		return b_error("%s: expression expected", parser_line(parser));
	return 1;
}

static int parse_expr(Parser *parser) {
	return parse_atom(parser);
}

static int parse_line(Parser *parser) {	
	b_ptr a;
	
line_start:
	/* Gobble blank lines */
	while(accept(parser, TT_NEWLINE));
	
	if(accept(parser, TT_INT)) {
		if(parser->last_code != I_AT) {
			b_ptr at = parser->ncode;
			b_ptr label_ptr = set_label(parser, at);
			if(!label_ptr) return 0;
			EMIT_CODE(parser, I_AT);
			EMIT_NUMBER(parser, atoi(parser->lexeme));
			parser->last_at = at;
		} else {
			/* you had an empty line, so just replace the operand of the
			last AT instruction */
			b_int16 *op = REAL_ADDR(parser->code, parser->last_at + 1);			
			*op = atoi(parser->lexeme);
		}
	}
	
stmt_start:	
	do {
		if(accept(parser, TT_PRINT)) {
			while(!peek(parser, ':') && !peek(parser, TT_NEWLINE) && !peek(parser, TT_EOF)) {
				if(!parse_expr(parser)) return 0;
				EMIT_CODE(parser, I_PRINT);
				
				if(accept(parser, ',')) {
					a = intern_string(parser, " ", 1);
					if(a == EMIT_ERROR) return 0;
					EMIT_CODE(parser, I_PUTS);
					EMIT_POINTER(parser, a);
				} else if(accept(parser, ';')) {
					a = intern_string(parser, "\t", 1);
					if(a == EMIT_ERROR) return 0;
					EMIT_CODE(parser, I_PUTS);
					EMIT_POINTER(parser, a);
				}
			}
			a = intern_string(parser, "\n", 1);
			if(a == EMIT_ERROR) return 0;
			EMIT_CODE(parser, I_PUTS);
			EMIT_POINTER(parser, a);
			EMIT_CODE(parser, I_EOS);
		} else if(accept(parser, TT_LET)) {
			do {
				B_variable *var;
				if(!accept(parser, TT_ID) && !accept(parser, TT_SID))
					return b_error("%s: variable expected", parser_line(parser));
				a = get_variable(parser, parser->lexeme);
				if(!a) return 0;
				var = REAL_ADDR(parser->meta, a); 
				if(var->type == BT_UNKN) {
					/* Newly created variable */
					if(parser->last_token == TT_ID) {
						var->type = BT_INT;
						var->offset = parser->vspace;
						parser->vspace += sizeof(b_int16);
					} else {
						var->type = BT_STR;
						var->offset = parser->vspace;
						parser->vspace += 257;
					}
				}
				if(!expect(parser, '=')) return 0;
				if(!parse_expr(parser)) return 0;
				
				if(var->type == BT_INT) {
					EMIT_CODE(parser, I_POPV_N);
				} else {
					EMIT_CODE(parser, I_POPV_S);
				}
				
				EMIT_POINTER(parser, var->offset);
			} while(accept(parser, ','));
		} else if(accept(parser, TT_GOTO)) {
			if(accept(parser, TT_INT)) {
				EMIT_CODE(parser, I_GOTO);
				EMIT_NUMBER(parser, atoi(parser->lexeme));
			} else /* future versions may allow for text labels... */
				return b_error("%s: GOTO destination expected", parser_line(parser));
			
		} else if(accept(parser, TT_GOSUB)) {
			if(accept(parser, TT_INT)) {
				EMIT_CODE(parser, I_GOSUB);
				EMIT_NUMBER(parser, atoi(parser->lexeme));
			} else /* future versions may allow for text labels... */
				return b_error("%s: GOSUB destination expected", parser_line(parser));
			
		} else if(accept(parser, TT_RETURN)) {
			EMIT_CODE(parser, I_RET);
		} else if(accept(parser, TT_END)) {
			EMIT_CODE(parser, I_END);
		} else if(accept(parser, TT_NEWLINE)) {
			/* You'll get this on lines like `60 REM a comment` */
			goto line_start;
		} else
			return b_error("%s: statement expected", parser_line(parser));
	} while(accept(parser, ':'));
	
	if(!accept(parser, TT_NEWLINE) && !accept(parser, TT_EOF))
		return b_error("%s: newline expected", parser_line(parser));
	
	/*EMIT_CODE(parser, I_EOS); -- not all statements need an EOS... */
		
	return 1;
}

static b_ptr bc_c_alloc(B_bytecode *bc, b_ptr size) {
	b_ptr ptr = bc->romsize;
	if(ptr + size > MAX_ROM) 
		return b_error("out of ROM space");
	bc->romsize += size;
	return ptr;
}

static void init_parser(Parser *parser, struct input_reader *reader) {
	parser->last_at = 0;
	parser->linenumber[0] = '\0';
	
	parser->reader = reader;
	parser->clexeme = 0;
	parser->lexeme = parser->lexemes[parser->clexeme];
	
	parser->ncode = 0;
	memset(parser->code, 0, MAX_CODE);
	parser->last_code = I_NOP;
	
	parser->metasize = sizeof(struct B_meta_header);
	memset(parser->meta, 0, MAX_CONST);
	
	parser->strings = 0;
	parser->vars = 0;
	parser->labels = 0;
	parser->vspace = 0;
}

static int fix_gotos(B_bytecode *bc) {
	b_ptr p = 0;
	
	const B_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);		
	unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);
	b_ptr code_len = hdr->meta_offset - hdr->code_offset;
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	B_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);
	
	while(p < code_len) {
		unsigned char opcode = code[p]; 
		if(opcode == I_GOTO || opcode == I_GOSUB) {
			b_int16 *pnopr = GET_OPERAND(code, p);
			b_ptr a = metahdr->labels;
			while(a) {
				B_label *label = REAL_ADDR(meta, a);
				if(code[label->at] == I_AT) {
					b_int16 *numptr = REAL_ADDR(code, label->at + 1);
					if(*pnopr == *numptr) {
						*pnopr = label->at;
						goto next;
					}
				}
				a = label->next;
			}
			b_error("%s to undefined line %d", opcode == I_GOTO ? "GOTO" : "GOSUB", *pnopr);
			return 0;
			
		} /* TODO: at some point there's going to be string labels */
next:
		p = next_instruction(code, p);
	}
	return 1;
}

static int compile_pass(B_bytecode *bc, struct input_reader *reader) {
	int sym;
	
	b_ptr hdr_ptr;
	B_bytecode_header *hdr;
	B_meta_header *metahdr;
	
	Parser parser;
	init_parser(&parser, reader);
	
	/*
	assert(MAX_CODE < EMIT_ERROR);
	assert(MAX_CONST < EMIT_ERROR);
	*/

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
	hdr = REAL_ADDR(bc->rom, hdr_ptr); /*((void*)&bc->rom[hdr_ptr]); */
		
	hdr->code_offset = bc_c_alloc(bc, parser.ncode);
	if(!hdr->code_offset) return 0;
	memcpy(REAL_ADDR(bc->rom, hdr->code_offset), parser.code, parser.ncode);
	
	hdr->meta_offset = bc_c_alloc(bc, parser.metasize);
	if(!hdr->meta_offset) return 0;
	memcpy(REAL_ADDR(bc->rom, hdr->meta_offset), parser.meta, parser.metasize);
	hdr->metasize = parser.metasize;
	
	metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);
	
	metahdr->strings = parser.strings;
	metahdr->vars = parser.vars;
	metahdr->labels = parser.labels;
		
	return fix_gotos(bc);
}

static void init_bytecode(B_bytecode *bc) {
	bc->romsize = 0;
	memset(bc->rom, 0, MAX_ROM);
}

int b_compile_string(B_bytecode *bc, const char *str) {
	struct string_input_reader str_reader;
	struct input_reader *reader;
	init_bytecode(bc);
	reader = init_string_reader(&str_reader, str);
	return compile_pass(bc, reader);
}

int b_compile_file(B_bytecode *bc, FILE *file) {
	struct file_input_reader file_reader;
	struct input_reader *reader;
	init_bytecode(bc);
	reader = init_file_reader(&file_reader, file);
	return compile_pass(bc, reader);
}

static b_ptr next_instruction(unsigned char *code, b_ptr addr) {
	switch(code[addr]) {
		case I_AT      : 
		case I_PUSHL_N : 
		case I_PUSHL_S : 
		case I_PUSHV_N : 
		case I_PUSHV_S : 
		case I_POPV_N  : 
		case I_POPV_S  : 
		case I_PUTS    : 
		case I_GOTO    : 
		case I_GOSUB   : 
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

static void dump_bytecode(const B_bytecode *bc, FILE *dest) {
	b_ptr p = 0, popr, a;
	b_int16 nopr, code_len;
	const char *str;
	
	const B_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);		
	unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	B_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);
	
	code_len = hdr->meta_offset - hdr->code_offset;
	
	while(p < code_len) {
		switch(code[p]) {
			case I_NOP : fprintf(dest, "%04X NOP\n", p); break;
			case I_AT  : 
				nopr = *(b_int16*)GET_OPERAND(code, p);
				fprintf(dest, "%04X %-7s %d\n", p, "AT", nopr); 
				break;
			case I_EOS : fprintf(dest, "%04X EOS\n", p); break;
			case I_END : fprintf(dest, "%04X END\n", p); break;
			
			case I_PUSHL_N  : 
				nopr = *(b_int16*)GET_OPERAND(code, p);
				fprintf(dest, "%04X %-7s %d\n", p, "PUSHL.N", nopr); 
				break;
			case I_PUSHL_S : 
				popr = *(b_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%04X %-7s %04X ; \"", p, "PUSHL.S", popr); 
				out_string(meta + popr + sizeof(struct B_string_head), dest);
				fputs("\"\n", dest);				
				break;
			case I_PUSHV_N : 
			case I_PUSHV_S : 
				popr = *(b_ptr*)GET_OPERAND(code, p);
				
				fprintf(dest, "%04X %-7s %04X ; ", p, (code[p] == I_PUSHV_N) ? "PUSHV.N" : "PUSHV.S", popr);
				
				a = metahdr->vars;
				while(a) {
					B_variable *var = REAL_ADDR(meta, a);
					char *vname = REAL_ADDR(meta, var->name + sizeof(struct B_string_head));
					if(var->offset == popr)
						out_string(vname, dest);					
					a = var->next;
				}
				
				fputs("\n", dest);				
				break;
			case I_POPV_N : 
			case I_POPV_S : 
				popr = *(b_ptr*)GET_OPERAND(code, p);
				
				fprintf(dest, "%04X %-7s %04X ; ", p, (code[p] == I_POPV_N) ? "POPV.N" : "POPV.S", popr);
				
				a = metahdr->vars;
				while(a) {
					B_variable *var = REAL_ADDR(meta, a);
					char *vname = REAL_ADDR(meta, var->name + sizeof(struct B_string_head));
					if(var->offset == popr)
						out_string(vname, dest);					
					a = var->next;
				}
				
				fputs("\n", dest);				
				break;
				
			case I_PUTS : 
				popr = *(b_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%04X %-7s %04X ; \"", p, "PUTS", popr); 
				out_string(meta + popr + sizeof(struct B_string_head), dest);
				fputs("\"\n", dest);				
				break;
			case I_PRINT : fprintf(dest, "%04X PRINT\n", p); break;
			
			case I_GOTO  : 
				popr = *(b_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%04X %-7s %04X\n", p, "GOTO", popr); 
				break;
			case I_GOSUB  : 
				popr = *(b_ptr*)GET_OPERAND(code, p);
				fprintf(dest, "%04X %-7s %04X\n", p, "GOSUB", popr); 
				break;
			case I_RET : fprintf(dest, "%04X RET\n", p); break;
		}
		p = next_instruction(code, p);
	}
}

void b_show_info(B_bytecode *bc, FILE *dest) {
	b_int16 i, n;
	b_ptr a;
	
	const B_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);	
	unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);	
	const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	B_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);
		
	fprintf(dest, "Code size ......: %u bytes\n", hdr->meta_offset - hdr->code_offset);
	
	dump_bytecode(bc, dest);
	
	fprintf(dest, "Meta size ......: %u bytes\n", hdr->metasize);
	
	if(metahdr->strings) {
		b_ptr slen = 0, n = 0;
		fprintf(dest, "Strings ........:\n");
		a = metahdr->strings;
		while(a) {
			B_string_head *head = REAL_ADDR(meta, a);
			fprintf(dest, "  %04X: %-3d \"", a, head->len);
			slen += head->len;
			a += sizeof(struct B_string_head);
			out_string(meta + a, dest);
			fputs("\"\n", dest);
			a = head->next;
			n++;
		}
		fprintf(dest, "  * Total length ....: %u + %u + %u bytes \n", slen, n, n * sizeof(struct B_string_head));
	}
	
	if(metahdr->vars) {
		fprintf(dest, "Variables ......:\n");
		a = metahdr->vars;
		while(a) {
			B_variable *var = REAL_ADDR(meta, a);
			char *vname = REAL_ADDR(meta, var->name + sizeof(struct B_string_head));
			
			fprintf(dest, "  %04X: %-8s %d %04X\n", a, vname, var->type, var->offset);
			
			a = var->next;
		}
	}
	
	if(metahdr->labels) {
		fprintf(dest, "Labels .........:\n");
		a = metahdr->labels;
		while(a) {
			B_label *label = REAL_ADDR(meta, a);
			if(code[label->at] == I_AT) {
				b_int16 *numptr = REAL_ADDR(code, label->at + 1);
				fprintf(dest, "  %04X: %d => %04X\n", a, *numptr, label->at);
			} else {
				/* TODO: at some point there will be string labels, which
					will necessitate an AT$ instruction */
				b_error("label %04X doesn't point to an AT instruction", label->at);
			}
			a = label->next;
		}
	}
	
	/*
	if(bc->ndata > 0) {
		fprintf(dest, "Data ...........: %d\n", bc->ndata);
		for(i = 0; i < bc->ndata; i++) {
			a = bc->meta[i];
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
	*/
}

#define DECODE(what, type, code, addr) what = *((type*)&code[addr]); addr += sizeof(type)

typedef struct {
	enum {SE_NUM, SE_PTR, SE_STR} type;
	union {
		b_int16 n;
		b_ptr	p;
		char   *s;
	} v;
} stack_element;

#define MAX_STACK	16

int b_execute(const B_bytecode *bc, B_runtime *rt) {
	const B_bytecode_header *hdr;
	unsigned char *code;
	const char *meta;
	B_meta_header *metahdr;
	b_ptr p = 0, code_len, done = 0, data_ptr = MAX_RAM;
	
	b_int16 at = 0, nval;
	
	stack_element stack[MAX_STACK];
	b_ptr sp = 0;
	
	b_int16 nopr;	/* numeric operand */
	b_ptr popr;		/* pointer operand */
	
	if(!bc || !rt) {
		b_error("invalid call to b_execute()");
		return 0;
	}
	rt->bc = bc;
	
	hdr = REAL_ADDR(bc->rom, 0);	
	code = REAL_ADDR(bc->rom, hdr->code_offset);	
	meta = REAL_ADDR(bc->rom, hdr->meta_offset);
	metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);
	
	code_len = hdr->meta_offset - hdr->code_offset;
	
	memset(rt->ram, 0, MAX_RAM);
	
	(void)data_ptr; /* for now */
	(void)metahdr; /* for now */
	
	while(p < code_len && !done) {
		/*printf("-- %04X\n", p);*/
		switch(code[p++]) {
			case I_NOP : break;
			case I_AT  : 
				DECODE(at, b_int16, code, p);
				(void)at; /* shut up compiler warning for now */
				break;
			case I_EOS : data_ptr = MAX_RAM; break;
			case I_END : done = 1; break;
			
			case I_PUSHL_N  : 
				DECODE(nopr, b_int16, code, p);
				if(sp == MAX_STACK)
					return b_error("stack overflow");
				stack[sp].type = SE_NUM;
				stack[sp].v.n = nopr;
				sp++;
				break;
			case I_PUSHL_S : 
				DECODE(popr, b_ptr, code, p);
				if(sp == MAX_STACK)
					return b_error("stack overflow");
				stack[sp].type = SE_STR;
				stack[sp].v.s = (char *)meta + popr + sizeof(struct B_string_head);
				sp++;
				break;
			case I_PUSHV_N : 
				DECODE(popr, b_ptr, code, p);
				if(sp == MAX_STACK)
					return b_error("stack overflow");
				stack[sp].type = SE_NUM;
				stack[sp].v.n = *((b_int16*)&rt->ram[popr]);
				sp++;
				break;				
			case I_PUSHV_S : 
				DECODE(popr, b_ptr, code, p);
				if(sp == MAX_STACK)
					return b_error("stack overflow");
				stack[sp].type = SE_STR;
				stack[sp].v.s = (char *)&rt->ram[popr + 1];
				sp++;
				break;
			
			case I_POPV_N : 
				DECODE(popr, b_ptr, code, p);
				if(sp == 0)
					return b_error("stack underflow");
				sp--;
				if(stack[sp].type == SE_STR) {
					*((b_int16*)&rt->ram[popr]) = atoi(stack[sp].v.s);
				} else if(stack[sp].type == SE_NUM) {
					*((b_int16*)&rt->ram[popr]) = stack[sp].v.n;
				} else {
					return b_error("Unexpected thing on stack");
				}
				break;
			case I_POPV_S : 
				DECODE(popr, b_ptr, code, p);
				if(sp == 0)
					return b_error("stack underflow");
				sp--;
				if(stack[sp].type == SE_STR) {
					size_t len = strlen(stack[sp].v.s);
					unsigned char *cp = &rt->ram[popr];
					if(len > 256) 
						return b_error("string too long");
					*((unsigned char*)cp) = (unsigned char)len;
					memcpy(cp + 1, stack[sp].v.s, len);
				} else if(stack[sp].type == SE_NUM) {
					unsigned char *cp = &rt->ram[popr];
					sprintf(cp + 1, "%d", stack[sp].v.n);
					cp[0] = (unsigned char)strlen(cp + 1);
				} else {
					return b_error("Unexpected thing on stack");
				}
				break;				
			case I_PUTS : 
				DECODE(popr, b_ptr, code, p);
				b_out_string(rt, meta + popr + sizeof(struct B_string_head));
				break;
			case I_PRINT : 
				if(sp == 0)
					return b_error("stack underflow");
				sp--;
				if(stack[sp].type == SE_STR) {
					b_out_string(rt, stack[sp].v.s);
				} else if(stack[sp].type == SE_NUM) {
					char temp[32];
					sprintf(temp, "%d", stack[sp].v.n);
					b_out_string(rt, temp);
				} else {
					return b_error("Unexpected thing on stack");
				}
				break;
			
			case I_GOTO  : 
				DECODE(popr, b_ptr, code, p);
				p = popr;
				break;
			case I_GOSUB  : 
				return b_error("TODO: GOSUB instruction");
				break;
			case I_RET : 
				return b_error("TODO: RET instruction");
			break;
		}
	}
	
	return 1;
}
