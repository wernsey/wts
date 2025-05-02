/*

WTS - What The Script!?

*/

/**
 * # TODOs and Ideas
 *
 *  * 32-bit version
 *     [x] Get the code working with 32-bit `w_int` and `w_ptr` types
 *         * It is controlled through `WTS_32BIT`
 *         * The high-nibble of the `version` byte in the bytecode file's header tells you.
 *         * The `fix_endianess()` function is broken for the 32-bit build, but I've decided
 *           against fixing it for the time being (the original 16-bit version was meant to
 *           be portable across a variety of 16-bit retro machines, but I don't have that
 *           requirement for the 32-bit version).
 *  [ ] Short-circuiting on the `AND` and `OR` operations...
 *      * `A AND B` should be equivalent to `A ? B : 0`
 *      * `A OR B` should be equivalent to `A ? A : B`
 *      * Arguments in favour of short circuiting:
 *        * It allows `IF x AND do_something_with(x)` to behave as you'd expect.
 *        * It would allow for useful syntax like `B = A or "default value"`
 *        * It's in line with what other programming languages do
 *      * Arguments against short circuiting:
 *        * The `OR` operation might need some new instruction to "unpop" the `A` on the stack
 *          (unless I can cleverly use the `I_DUP` instruction). The counter point is that we
 *          can get rid of the `I_AND` and `I_OR` instructions
 *        * Bytecode is less compact you might end up with more jumps
 *      * Implementing it should be easier once I've switched to a Pratt parser
 *  [ ] Replace the expression parser with a Pratt parser
 *      [x] Basic operators
 *      [x] Function calls, Array and Dict expressions. See `parse_value()` in the old parser
 *          [x] FIXME: Why does the string "C" not intern properly in this example?:
 *              `./wts -iE test/select.bas`
 *          [x] FIXME: Why does the `SELECT` in **test/select.bas** not work?
 *      [ ] My pratt parser still relies on some C99 features. It should be changed to work with C89
 *  [ ] I'm starting to regret making linefeeds significant.
 *      * I should consider using semi-colons instead.
 *  [ ] Need some other C API functions to manipulate arrays and dicts.
 *      * I think the best way would be to get the array/dict to the top of the stack,
 *        retrieve it as a `W_value` pointer, and then manipulate it from there.
 *  [ ] The API documentation as a whole needs some TLC
 *     [ ] Lots of stuff still undocumented.
 *     [ ] The documentation in **wts.h** is really disorganised.
 *         For example: `w_dim()` and `w_dict()` are related to `w_push_string()` and `w_push_number()`,
 *         but the declarations are all over **wts.h**
 *     [ ] I really should use my own **d.awk** script instead of Markdeep
 *  * Ideas for more built-in functions:
 *      * `JOIN(array)` that returns a string of the array elements joined together
 *      * Someting akin to SQL's `COALESCE()` function?
 *  [ ] API functions that rely on `FILE*` arguments should be reconsidered so
 *      that it could be used where filesystems are unavailable:
 *      * There ought to be variants of the `w_save_bytecode()` and `w_load_bytecode()`
 *        that take custom output functions so that you're not limited to where you can
 *        write and read the bytecode to.
 *      * I've considered [_frobbing_][memfrob] the string constants in the saved bytecode,
 *        but it seems superfluous
 *  [ ] I wonder how difficult it could be to turn into an [Actually Portable Executable][ape].
 *      See also [cosmopolitan][]
 *
 * [ape]: https://justine.lol/ape.html
 * [cosmopolitan]: https://github.com/jart/cosmopolitan
 * [memfrob]: https://linux.die.net/man/3/memfrob
 */

#ifdef _MSC_VER
#  define _CRT_SECURE_NO_WARNINGS
#endif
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
#ifndef DEBUG_GC
#  define DEBUG_GC 0
#endif

#ifndef STRESS_GC
/* Do random garbage collections in rt_alloc() calls
to check whether memory does not get trashed */
#  define STRESS_GC 0
#  define STRESS_PERCENTAGE 30
#endif

/* Set STD_IO_FUNS to 0 to omit PRINT and INPUT from the
 * standard library, for cases when you're embedding the
 * interpreter in another program that has its own IO
 *
 * TODO: Maybe PRINT and INPUT should be moved to *main.c*
 */
#ifndef STD_IO_FUNS
#  define STD_IO_FUNS 1
#endif

/* Version number written to the bytecode file */
#define FILE_VERSION 1

/* If you want to run multiple scripts on the same runtime, or
 * use the `w_get_ram()` and `w_set_ram()` functions to persist
 * the variables in the interpreter's RAM, then it is necessary to
 * convert constant strings (WV_CSTR) to dynamic strings (WV_DSTR)
 * so that they're not lost when you change the bytecode.
 */
#ifndef W_PRESERVE_RAM
#  define W_PRESERVE_RAM 1
#endif

/* I'd prefer to keep things nicely reentrant, but some target systems
have limited stack space available, leading to hard to debug overflows.
Setting W_REENTRANT to 0 will have WTS use some static and global variables
instead of local variables to mitigate the problem.
*/
#ifndef W_REENTRANT
#  define W_REENTRANT 1
#endif

#if !W_REENTRANT
/* These buffers are used to convert values to strings and so on in the built-in
functions so that those functions don't take up too much stack space.
I just need to be careful that one call doesn't mess up a buffer while another
call is still using it, but since the buffers get copied to and from the VM's RAM
there's no real danger of it happening.
*/
static char buffer1[W_STR_SIZE+1], buffer2[W_STR_SIZE+1];
#endif

/* _"ISO C90 does not support flexible array members"_, but most of the compilers
 * I tried with supports it as an extension.
 * It is part of the reason I had problems compiling it natively on Amiga, and I
 * only need it for `HeapArray` structures, so that's why it is configurable here.
 */
#ifndef FLEXIBLE_ARRAY
#  define FLEXIBLE_ARRAY 0
#endif

/* The maximum number of functions that the interpreter can handle.
That is, the total number of functions that can be registered through `w_add_function()`
*/
#define MAX_FUNCTIONS   64

/* Maximum number of elements in a dictionary. */
#define MAX_DICT    128

/* Max number of CASE clauses in a SELECT statement.
Also the max number of ELSEIFs in a IF statement.
Also the number of clauses (comma separated literals) per CASE. */
#define MAX_CASES 32

/* Maximum number of break/continues per loop */
#define MAX_B_AND_CS    8

/* Length of local variable names */
#define LOCAL_NAME_LEN  32

/* Maximum number of local variables */
#define MAX_LOCALS 32

/* Operators recognised by the lexer */
#define OPERATORS "+-*/&()[]=<>,;:@{}"

/* _Sentinel_ value for garbage collection and hash tables
(0xFFFF or 0xFFFFFFFF, depending on WTS_32BIT) */
#define SENTINEL ((w_uint)~0)

#ifndef __VBCC__
#  define UNUSED(x)    (void)x
#else
#  define UNUSED(x)
#endif

/* These compilers don't have snprintf and vsnprintf */
#ifndef HAS_SNPRINTF
# if defined(__TURBOC__) || defined(__WATCOMC__)
#  define HAS_SNPRINTF 0
# else
#  define HAS_SNPRINTF 1
# endif
#endif

/* These are the functions for which you'll need to find replacements
if you want to use the runtime without a Standard C library.
(I toyed with the idea of using the runtime on an embedded system of
some sort which retrieves the bytecode as a binary blob from somewhere)
*/
#define w_toupper(i)        toupper(i)
#define w_tolower(i)        tolower(i)
#define w_atoi(a)           atoi(a)
#define w_strlen(s)         strlen(s)
#define w_strstr(s,f)       strstr(s,f)
#define w_strcmp(a,b)       strcmp(a,b)
#define w_isspace(c)        isspace(c)
#define w_strcpy(d, s)      strcpy(d, s)
#define w_memcpy(d, s, n)   memcpy(d, s, n)
#define w_memmove(d, s, n)  memmove(d, s, n)
#define w_memset(d, v, n)   memset(d, v, n)

static int w_stricmp(const char *p, const char *q);

int w_debug_info = 1;

#if 0
/* You need to define your own PRNG */
int default_rand_fun() {
    return 4;
}
int (*W_rand_fun)() = default_rand_fun;
#else
int (*W_rand_fun)() = rand;
#endif

static void default_error_fun(const char *e) {
    fputs("error: ", stderr);
    fputs(e, stderr);
    fputc('\n', stderr);
    fflush(stderr);
}
W_output_fun w_error_fun = default_error_fun;

static void default_print_fun(const char *str) {
    fputs(str, stdout);
    fflush(stdout);
}
W_output_fun w_print_fun = default_print_fun;

/* The functions that can be called by the interpreter.
I'm not too fond that this is a global variable, but there's no other convenient place to put it */
static struct function {
    const char *name;
    W_function fun;
} functions[MAX_FUNCTIONS];
static w_uint num_functions = 0;

/* Header data in the bytecode */
typedef struct W_bytecode_header {
    w_ptr code_offset;
    w_uint code_size;
    w_ptr meta_offset;
    w_uint meta_size;
} W_bytecode_header;

/* Header of the meta data in the bytecode */
typedef struct W_meta_header {
    w_ptr strings;
    w_ptr vars;
    w_uint nvars;
    w_ptr procs;
    w_ptr lines;
} W_meta_header;

#define REAL_ADDR(area,ptr) ((void*)&area[ptr])

enum TokenType {
    TT_ERROR = -1,
    TT_EOF = 0,
    TT_END, TT_NEWLINE,
    TT_INT, TT_STR,
    TT_ID, TT_FUNCTION,
    TT_PROC, TT_RETURN, TT_LOCAL,
    TT_IF, TT_THEN, TT_ELSE, TT_ELSEIF,
    TT_WHILE, TT_DO, TT_WEND, TT_LOOP, TT_UNTIL,
    TT_BREAK, TT_CONTINUE,
    TT_FOR, TT_TO, TT_DOWNTO, TT_STEP, TT_NEXT, TT_IN,
    TT_SELECT, TT_CASE, TT_DEFAULT,
    TT_AND = 'A', TT_OR, TT_NOT,
    TT_MOD,
    TT_NEQ, TT_LE, TT_GE
};

static struct Keyword {
    const char *name;
    int token;
} keywords[] = {
    /* N.B. This list needs to stay sorted for the bsearch to work */
    {"AND", TT_AND},
    {"BREAK", TT_BREAK},
    {"CASE", TT_CASE},
    {"CONTINUE", TT_CONTINUE},
    {"DEFAULT", TT_DEFAULT},
    {"DO", TT_DO},
    {"DOWNTO", TT_DOWNTO},
    {"ELSE", TT_ELSE},
    {"ELSEIF", TT_ELSEIF},
    {"END", TT_END},
    {"FOR", TT_FOR},
    {"IF", TT_IF},
    {"IN", TT_IN},
    {"LOCAL", TT_LOCAL},
    {"LOOP", TT_LOOP},
    {"MOD", TT_MOD},
    {"NEXT", TT_NEXT},
    {"NOT", TT_NOT},
    {"OR", TT_OR},
    {"PROC", TT_PROC},
    {"RETURN", TT_RETURN},
    {"SELECT", TT_SELECT},
    {"STEP", TT_STEP},
    {"THEN", TT_THEN},
    {"TO", TT_TO},
    {"UNTIL", TT_UNTIL},
    {"WEND", TT_WEND},
    {"WHILE", TT_WHILE},
    {NULL, 0}
};

static int kw_cmp(const void *ap, const void *bp) {
    const struct Keyword *a = ap, *b = bp;
    return w_strcmp(a->name, b->name);
}

/* For historical reasons, WIDE_OPERAND is 16-bit in the 16-bit build (`WTS_32BIT` == 0)
 * and 32-bit in the 32-bit build ('WTS_32BIT' == 1). The 32-bit version can encode
 * smaller operands in 16-bits (using SHORT_OPERAND) to make the bytecode a bit more compact.
 */
#define BYTE_OPERAND    0x40
#define WIDE_OPERAND    0x80
#if WTS_32BIT
#  define SHORT_OPERAND 0xC0
#endif

typedef enum {
    I_NOP, I_END,
    I_PUSHN, I_PUSHS, /* Push Literals */
    I_PUSHG, I_POPG, /* Push/Pop global variables */
    I_PUSHB, I_POPB, /* Push/Pop proc args (relative to bp) */
    I_PUSHL, I_POPL, /* Push/Pop proc locals (relative to fp) */
    I_JMP, I_JZ, I_JNZ,
    I_SAVEBP, I_ENTER,
    I_CALL, I_CALLX, /* CALL for internal procs, CALLX for external procs */
    I_RET,
    I_ADD, I_SUB, I_MUL, I_DIV, I_MOD, I_CAT,
    I_AND, I_OR, I_NOT,
    I_CMPEQ, I_CMPLT, I_CMPLE,
    I_DIM, I_DICT,  /* Creating arrays & dicts */
    I_ASET, I_AGET, /* Accessings arrays/dicts */
    I_FIRST, I_NEXT, /* Instructions for iterating through arrays/dicts */
    I_DUP, I_CLR
} Instruction;

typedef struct W_variable_meta {
    w_ptr name;
    w_ptr next;
} W_variable_meta;

typedef struct W_string_head {
    unsigned char len;
    unsigned char pad; /* padding byte */
    w_ptr next;
} W_string_head;

typedef struct W_proc {
    w_ptr name;
    w_ptr dest;
    w_uint nargs;
    w_ptr next;
} W_proc;

typedef struct W_line_number {
    w_uint line;
    w_ptr dest;
    w_ptr next;
} W_line_number;

struct input_reader {
    int (*get_char)(void *);
    char last_char;
    void *data;
};

/* Tracks breaks and continues in loops */
typedef struct destinations {
    w_ptr addr[MAX_B_AND_CS];
    w_uint type, n;
    struct destinations *prev;
} destinations;

typedef struct local {
    char name[LOCAL_NAME_LEN];
    char isArg;
} local;

typedef struct parser {

    struct input_reader *reader;

    w_uint line, prev_line, emit_line;

    char lexemes[2][W_STR_SIZE + 1];
    int clexeme;

    char *lexeme;
    w_uint lpos, len, llen[2];

    w_uint fun_index, last_fun;

    /* Storage for code */
    unsigned char code[W_MAX_CODE];
    w_uint ncode;

    /* Storage for string literals
    and other constant meta */
    char meta[W_MAX_CONST];
    w_uint meta_size;

    w_ptr strings;
    w_ptr vars;
    w_ptr procs;
    w_ptr lines;

    /* Number of global variables */
    w_uint nvars;

    /* Tracking automatic variables: proc args and locals */
    W_proc *proc;
    local locals[MAX_LOCALS];
    w_uint nautos;

    /* Tracking BREAK and CONTINUE statements in loops */
    destinations *breaks, *continues;

    int token, last_token;

} Parser;

static int get_char(Parser *parser) {
    struct input_reader *reader = parser->reader;
    if(reader->last_char) {
        char c = reader->last_char;
        reader->last_char = 0;
        return c;
    }
    return reader->get_char(reader->data);
}

static void unget_char(Parser *parser, char c) {
    struct input_reader *reader = parser->reader;
    reader->last_char = c;
}

static w_ptr const_alloc(Parser *parser, w_uint size) {
    w_ptr ptr = parser->meta_size;
    if(size & 0x01) size++;
    if(ptr + size > W_MAX_CONST)
        return w_error("out of const space");
    parser->meta_size += size;
    return ptr;
}


#define EMIT_ERROR SENTINEL

static int update_line_number(Parser *parser, w_ptr addr) {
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
    return 1;
}

static w_ptr emit(Parser *parser, w_op_t opcode) {
    w_ptr addr = parser->ncode;

    if(parser->ncode + sizeof(opcode) >= W_MAX_CODE) {
        w_error("%u: insufficient code space", parser->line);
        return EMIT_ERROR;
    }
    *((w_uint *)(parser->code + parser->ncode)) = opcode;
    parser->ncode += sizeof(opcode);

    if(!update_line_number(parser, addr)) return 0;

    return addr;
}

static w_ptr emit_opr(Parser *parser, w_op_t opcode, w_int operand) {
    w_ptr addr = parser->ncode;
    assert(!(addr & 0x1)); /* Must be word aligned */
    assert(opcode < 0x40);

    if(parser->ncode + sizeof(opcode) >= W_MAX_CODE) {
        w_error("%u: insufficient code space", parser->line);
        return EMIT_ERROR;
    }
    if(operand >= 0 && operand <= 0xFF) {
        *((w_op_t *)(parser->code + parser->ncode)) = opcode | BYTE_OPERAND | ((unsigned char)operand << 8);
        parser->ncode += sizeof(w_op_t);
#if WTS_32BIT
    } else if(operand >= -32768 && operand <= 32767) {
        /* in theory you can stretch this to 24 bits by using the high byte of opcode */
        *((w_op_t *)(parser->code + parser->ncode)) = opcode | SHORT_OPERAND;
        parser->ncode += sizeof(w_op_t);
        if(parser->ncode + sizeof(w_word) >= W_MAX_CODE) {
            w_error("%u: insufficient code space", parser->line);
            return EMIT_ERROR;
        }
        *((w_word *)(parser->code + parser->ncode)) = (w_word)operand;
        parser->ncode += sizeof(w_word);
#endif
    } else {
        *((w_op_t *)(parser->code + parser->ncode)) = opcode | WIDE_OPERAND;
        parser->ncode += sizeof(w_op_t);
        if(parser->ncode + sizeof(operand) >= W_MAX_CODE) {
            w_error("%u: insufficient code space", parser->line);
            return EMIT_ERROR;
        }
        *((w_int *)(parser->code + parser->ncode)) = operand;
        parser->ncode += sizeof(operand);
    }

    if(!update_line_number(parser, addr)) return 0;

    return addr;
}

static w_ptr emit_ptr(Parser *parser, w_op_t opcode, w_ptr ptr) {
    return emit_opr(parser, opcode, (w_int)ptr);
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
        if(len == head->len && !w_strcmp(str, dstr))
            return a;
        a = head->next;
    }
    return emit_string(parser, str, len);
}

#define EMIT(P, code) do{if(emit(P, code) == EMIT_ERROR) return 0;}while(0)
#define EMIT_OPR(P, code, number) do{if(emit_opr(P, code, number) == EMIT_ERROR) return 0;}while(0)
#define EMIT_PTR(P, code, ptr) do{if(emit_ptr(P, code, ptr) == EMIT_ERROR) return 0;}while(0)
#define EMIT_STRING(P, str, len) do{if(emit_string(P, str, len) == EMIT_ERROR) return 0;}while(0)

/* Emit an opcode, but reserve space for a WIDE_OPERAND.
The address of the operand is stored in `addrvar` */
#define EMIT_RESERVE(P, opcode, addrvar)    do{ w_ptr addr = P->ncode; EMIT_PTR(P, opcode, 0xFFFF); addrvar = addr + sizeof(w_op_t); } while(0)
/* Sets the operand of an instruction previously emitted with EMIT_RESERVE */
#define SET_OPERAND(P, addrvar, operand)    do{*((w_ptr *)(P->code + (addrvar))) = (operand);}while(0)

#define INTERN_STRING(P, str, len) do{if(intern_string(P, str, len) == EMIT_ERROR) return 0;}while(0)

static w_ptr get_global(Parser *parser, const char *name) {
    w_ptr varptr = parser->vars;
    W_variable_meta *var;
    while(varptr) {
        const char *vname;
        var = REAL_ADDR(parser->meta, varptr);
        vname = REAL_ADDR(parser->meta, var->name + sizeof(struct W_string_head));
        if(!w_strcmp(vname, name))
            return varptr;
        varptr = var->next;
    }

    varptr = const_alloc(parser, sizeof(struct W_variable_meta));
    if(!varptr) return 0;
    var = REAL_ADDR(parser->meta, varptr);
    var->name = intern_string(parser, name, w_strlen(name));
    if(var->name == EMIT_ERROR) return EMIT_ERROR;

    parser->nvars++;

    var->next = parser->vars;
    parser->vars = varptr;

    return varptr;
}

static w_ptr take_variable(Parser *parser, const char *name, w_uint *pushop, w_uint *popop) {
    W_variable_meta *var;
    w_ptr a;
    if(parser->proc) {
        for(a = 0; a < parser->nautos; a++) {
            if(!w_strcmp(parser->locals[a].name, name)) {
                if(parser->locals[a].isArg) {
                    if(pushop) *pushop = I_PUSHB;
                    if(popop) *popop = I_POPB;
                    return a;
                } else {
                    if(pushop) *pushop = I_PUSHL;
                    if(popop) *popop = I_POPL;
                    return a - parser->proc->nargs;
                }
            }
        }
    }
    a = get_global(parser, parser->lexeme);
    if(a == EMIT_ERROR) return EMIT_ERROR;
    var = REAL_ADDR(parser->meta, a);
    if(pushop) *pushop = I_PUSHG;
    if(popop) *popop = I_POPG;

    return var->name;
}

static w_ptr set_proc(Parser *parser, w_ptr name, w_ptr dest) {
    W_proc *proc;
    w_ptr proc_ptr = const_alloc(parser, sizeof *proc);
    if(!proc_ptr) return 0;
    proc = REAL_ADDR(parser->meta, proc_ptr);
    proc->name = name;
    proc->dest = dest;
    proc->next = parser->procs;
    parser->procs = proc_ptr;
    return proc_ptr;
}

static w_ptr get_proc(Parser *parser, w_ptr name) {
    W_proc *proc;
    w_ptr proc_ptr;
    proc_ptr = parser->procs;
    while(proc_ptr) {
        proc = REAL_ADDR(parser->meta, proc_ptr);
        if(proc->name == name) return proc_ptr;
        proc_ptr = proc->next;
    }
    return 0;
}

static int get_token(Parser *parser) {
    int c, k;
    w_uint i;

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
                unget_char(parser, k);
        } else if(c == '>') {
            k = get_char(parser);
            if(k == '=')
                return TT_GE;
            else
                unget_char(parser, k);
        }
        return c;
    } else if(isdigit(c)) {
        parser->lpos = 0;
        while(isdigit(c)) {
            if(parser->lpos >= W_STR_SIZE) {
                w_error("%u: token too big", parser->line);
                return TT_ERROR;
            }
            parser->lexeme[parser->lpos++] = c;
            c = get_char(parser);
        }
        unget_char(parser, c);
        parser->lexeme[parser->lpos] = '\0';
        return TT_INT;
    } else if(isalpha(c) || c == '$' || c == '_') {
        struct Keyword key, *kw;
        parser->lpos = 0;
        while(isalnum(c) || c == '$' || c == '_') {
            if(parser->lpos >= W_STR_SIZE) {
                w_error("%u: token too big", parser->line);
                return TT_ERROR;
            }
            parser->lexeme[parser->lpos++] = w_toupper(c);
            c = get_char(parser);
        }
        unget_char(parser, c);
        parser->lexeme[parser->lpos] = '\0';
        key.name = parser->lexeme;

        kw = bsearch(&key, keywords, sizeof(keywords)/sizeof(keywords[0]) - 1, sizeof(struct Keyword), &kw_cmp);
        if(kw)
            return kw->token;
        for(i = 0; i < num_functions; i++) {
            if(!w_stricmp(parser->lexeme, functions[i].name)) {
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
            if(parser->lpos >= W_STR_SIZE) {
                w_error("%u: token too long", parser->line);
                return TT_ERROR;
            }
            if(c == '\\') {
                c = get_char(parser);
                if(!c || c == '\n' || c == EOF) {
                    w_error("%u: unterminated string constant", parser->line);
                    return TT_ERROR;
                }
                switch(c) {
                    case 'a' : parser->lexeme[parser->lpos++] = '\a'; break;
                    case 'b' : parser->lexeme[parser->lpos++] = '\b'; break;
                    case 'e' : parser->lexeme[parser->lpos++] = 0x1B; break;
                    case 'f' : parser->lexeme[parser->lpos++] = '\f'; break;
                    case 'n' : parser->lexeme[parser->lpos++] = '\n'; break;
                    case 'r' : parser->lexeme[parser->lpos++] = '\r'; break;
                    case 't' : parser->lexeme[parser->lpos++] = '\t'; break;
                    case 'v' : parser->lexeme[parser->lpos++] = '\v'; break;
                    /* TODO: JSON/JavaScript-style \uXXXX UTF-8 escapes (with surrogate pairs) */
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
    int l = parser->clexeme;
    parser->last_token = parser->token;
    parser->prev_line = parser->line;
    parser->last_fun = parser->fun_index;

    parser->token = get_token(parser);

    parser->len = parser->llen[l];
    parser->clexeme = (parser->clexeme + 1) & 0x1;
    l = parser->clexeme;
    parser->llen[l] = parser->lpos;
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

static int is_stmt(Parser *parser) {
     switch(parser->token) {
        case TT_ID:
        case TT_FUNCTION:
        case TT_RETURN:
        case TT_IF:
        case TT_SELECT:
        case TT_WHILE:
        case TT_DO:
        case TT_FOR:
        case TT_LOCAL:
        case TT_CONTINUE:
        case TT_BREAK:
            return 1;
    }
    return 0;
}

static int parse_program(Parser *parser);
static int parse_stmts(Parser *parser);
static int parse_stmt(Parser *parser);
static int parse_expr(Parser *parser);
/* @@@@@
static int parse_or(Parser *parser);
static int parse_and(Parser *parser);
static int parse_not(Parser *parser);
static int parse_cond(Parser *parser);
static int parse_cat(Parser *parser);
static int parse_term(Parser *parser);
static int parse_factor(Parser *parser);
static int parse_unary(Parser *parser);
static int parse_value(Parser *parser);
********/
static int parse_literal(Parser *parser);

/**
 * # Syntax
 *
 * ```
 * program = { {NL} ( stmts | proc ) } EOF
 *
 * proc = "proc" ID ['(' ID { ',' ID } ')'] NL
 *          stmts
 *        "end" ["proc"]
 */

static int parse_program(Parser *parser) {

    for(;;) {

        while(accept(parser, TT_NEWLINE));
        if(accept(parser, TT_EOF))
            break;
        else if(is_stmt(parser)) {
            if(!parse_stmts(parser)) return 0;
        } else if(accept(parser, TT_PROC)) {
            w_ptr name, end, rsrv, proc_ptr;
            w_uint nargs = 0, nlocals, prev = 0;
            W_proc *proc;
            EMIT_RESERVE(parser, I_JMP, end);
            if(!expect(parser, TT_ID)) return 0;
            name = intern_string(parser, parser->lexeme, parser->len);
            if(name == EMIT_ERROR) return 0;
            proc_ptr = get_proc(parser, name);
            if(proc_ptr) {
                proc = REAL_ADDR(parser->meta, proc_ptr);
                if(proc->dest == SENTINEL) {
                    /* Procedure was called before being defined */
                    proc->dest = parser->ncode;
                    prev = 1;
                } else {
                    return w_error("%u: Duplicate procedure `%s`", parser->line, parser->lexeme);
                }
            } else {
                proc_ptr = set_proc(parser, name, parser->ncode);
                proc = REAL_ADDR(parser->meta, proc_ptr);
            }

            parser->nautos = 0;
            if(accept(parser, '(')) {
                if(!peek(parser, ')')) {
                    do {
                        local *loc;
                        if(!expect(parser, TT_ID)) return 0;
                        if(parser->nautos >= MAX_LOCALS)
                            return w_error("%u: Can't have that many args (max:%d)", parser->line, MAX_LOCALS);
                        if(parser->len >= LOCAL_NAME_LEN)
                            return w_error("%u: Name of argument `%s` is too long (max:%d)", parser->line, parser->lexeme, LOCAL_NAME_LEN - 1);
                        loc = &parser->locals[parser->nautos++];
                        strncpy(loc->name, parser->lexeme, parser->len);
                        loc->name[parser->len] = '\0';
                        loc->isArg = 1;
                        nargs++;
                    } while(accept(parser, ','));
                }
                if(!expect(parser, ')')) return 0;
            }

            if(prev) {
                if(proc->nargs != nargs) {
                    char *pname = REAL_ADDR(parser->meta, proc->name + sizeof(struct W_string_head));
                    return w_error("%u: %s expects %d args; previously called with %d", parser->line, pname, nargs, proc->nargs);
                }
            } else
                proc->nargs = nargs;

            EMIT_RESERVE(parser, I_ENTER, rsrv); /* TODO: Maybe PUSHFP and RSRV can be combined?  */

            if(!expect(parser, TT_NEWLINE)) return 0;
            parser->proc = proc;
            if(!parse_stmts(parser)) return 0;
            nlocals = parser->nautos - proc->nargs;
            parser->proc = NULL;

            parser->nautos = 0;
            if(!expect(parser, TT_END)) return 0;
            accept(parser, TT_PROC);
            if(!peek(parser, TT_EOF)) {
                if(!expect(parser, TT_NEWLINE)) return 0;
            }
            EMIT_OPR(parser, I_PUSHN, 0);
            EMIT_OPR(parser, I_POPG, 0);
            EMIT(parser, I_RET);

            SET_OPERAND(parser, end, parser->ncode);
            SET_OPERAND(parser, rsrv, nlocals);

        } else {
            return w_error("%u: statement or procedure expected (%d)", parser->line, parser->token);
        }
    }
    return 1;
}

/**
 * stmts = { {NL} stmt }
 */
static int parse_stmts(Parser *parser) {
    for(;;) {
        while(accept(parser, TT_NEWLINE));
        if(!is_stmt(parser))
            return 1;
        if(!parse_stmt(parser))
            return 0;
        if(!peek(parser, TT_EOF) && !expect(parser, TT_NEWLINE)) return 0;
    }
}

static void start_loop(Parser *parser, w_uint type, destinations *breaks, destinations *continues) {
    breaks->type = type;
    continues->type = type;
    breaks->n = 0;
    continues->n = 0;
    breaks->prev = parser->breaks;
    continues->prev = parser->continues;
    parser->breaks = breaks;
    parser->continues = continues;
}

static void fix_breaks_and_continues(Parser *parser, w_ptr bdest, w_ptr cdest) {
    w_uint i;
    for(i = 0; i < parser->breaks->n; i++) {
        SET_OPERAND(parser, parser->breaks->addr[i], bdest);
    }
    for(i = 0; i < parser->continues->n; i++) {
        SET_OPERAND(parser, parser->continues->addr[i], cdest);
    }
    parser->breaks = parser->breaks->prev;
    parser->continues = parser->continues->prev;
}

/**
 * stmt = ID [ "[" expr "]" ] "=" expr
 *      | FUNCTION [ ["("] args [")"] ]
 *      | "local" ID { "," ID }
 *      | "return" [expr]
 *      | "if" expr "then" stmt [ "else" stmt ]
 *      | "if" expr "then" NL stmts
 *        {"elseif" expr "then" NL stmts }
 *        [ "else" NL stmts ]
 *        "end" ["if"]
 *      | "select" expr NL
 *          { "case" literal {"," literal} NL stmts }
 *          { "default" NL stmts }
 *        "end" ["select"]
 *      | "while" expr "do" NL
 *          stmts
 *        "wend"
 *      | "do" NL
 *          stmts
 *        "loop" [("until" | "while") expr]
 *      | "for" ID "=" expr ("to" | "downto") expr ["step" expr] NL
 *          stmts
 *        "next"
 *      | "for" ID "=" expr ("to" | "downto") expr ["step" expr] stmt
 *      | "for" ID "in" expr NL
 *          stmts
 *        "next"
 *      | "for" ID "in" expr stmt
 *      | "break"
 *      | "continue"
 *
 * args =  expr { "," expr }
 */
static int parse_stmt(Parser *parser) {
    w_ptr a = 0, a2;
    destinations breaks, continues;
    w_uint pushop, popop;

    w_ptr ends[MAX_CASES], nends = 0;

    if(accept(parser, TT_ID)) {
        if(peek(parser, '[')) {
            a = take_variable(parser, parser->lexeme, &pushop, &popop);
            if(a == EMIT_ERROR) return 0;
            EMIT_PTR(parser, pushop, a);
            if(!accept(parser,'[')) return 0;
            if(!parse_expr(parser)) return 0;
            if(!expect(parser, ']')) return 0;
            while(accept(parser, '[')) {
                EMIT(parser, I_AGET);
                if(!parse_expr(parser)) return 0;
                if(!expect(parser, ']')) return 0;
            }
            if(!expect(parser, '=')) return 0;
            if(!parse_expr(parser)) return 0;
            EMIT(parser, I_ASET);
        } else if(peek(parser, '=')) {
            a = take_variable(parser, parser->lexeme, &pushop, &popop);
            if(a == EMIT_ERROR) return 0;
            if(!accept(parser,'=')) return 0;
            if(!parse_expr(parser)) return 0;
            EMIT_PTR(parser, popop, a);
        } else {
            w_uint nargs = 0;
            w_op_t opcode = I_CALL;
            W_proc *proc;
            w_ptr proc_ptr, name = intern_string(parser, parser->lexeme, parser->len);
            if(name == EMIT_ERROR) return 0;
            if(!peek(parser, TT_NEWLINE) && !peek(parser, TT_EOF)) {
                /* You don't need parens around the args in
                statement level function calls */
                int has_parens = 0;
                if(accept(parser, '(')) {
                    has_parens = 1;
                    if(accept(parser, ')'))
                        goto noargs_1;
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

noargs_1:

            proc_ptr = get_proc(parser, name);
            if(proc_ptr) {
                proc = REAL_ADDR(parser->meta, proc_ptr);
                if(proc->dest != SENTINEL) {
                    proc = REAL_ADDR(parser->meta, proc_ptr);
                    if(proc->nargs != nargs) {
                        char *pname = REAL_ADDR(parser->meta, proc->name + sizeof(struct W_string_head));
                        return w_error("%u: %s expects %d args; got %d", parser->line, pname, proc->nargs, nargs);
                    }
                }
            } else {
                /* Make a note of how many args we called the proc with
                to check when the PROC is actually defined */
                proc_ptr = set_proc(parser, name, SENTINEL);
                proc = REAL_ADDR(parser->meta, proc_ptr);
                proc->nargs = nargs;
            }

            EMIT_OPR(parser, I_SAVEBP, nargs);
            *((w_op_t *)(parser->code + parser->ncode)) = opcode | WIDE_OPERAND;
            parser->ncode += sizeof(w_op_t);
            *((w_ptr *)(parser->code + parser->ncode)) = name;
            parser->ncode += sizeof(w_ptr);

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
                    goto noargs_2;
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
noargs_2:
        EMIT_OPR(parser, I_SAVEBP, nargs);
        EMIT_OPR(parser, I_CALLX, fi);

    } else if(accept(parser, TT_LOCAL)) {
        if(!parser->proc)
            return w_error("%u: can't declare local variables here", parser->line);
        do {
            local *loc;
            if(!expect(parser, TT_ID)) return 0;
            if(parser->nautos >= MAX_LOCALS)
                return w_error("%u: Can't have that many args/locals (max:%d)", parser->line, MAX_LOCALS);
            if(parser->len >= LOCAL_NAME_LEN)
                return w_error("%u: Name of variable `%s` is too long (max:%d)", parser->line, parser->lexeme, LOCAL_NAME_LEN - 1);
            loc = &parser->locals[parser->nautos++];
            strncpy(loc->name, parser->lexeme, parser->len);
            loc->name[parser->len] = '\0';
            loc->isArg = 0;
            if(accept(parser, '=')) {
                if(!parse_expr(parser)) return 0;
                EMIT_PTR(parser, I_POPL, parser->nautos - 1 - parser->proc->nargs);
            }
        } while(accept(parser, ','));
    } else if(accept(parser, TT_RETURN)) {
        if(!parser->proc)
            return w_error("%u: can't RETURN from here", parser->line);
        if(!peek(parser, TT_NEWLINE)) {
            if(!parse_expr(parser)) return 0;
        } else
            EMIT_OPR(parser, I_PUSHN, 0);

        EMIT_PTR(parser, I_POPG, 0);
        EMIT(parser, I_RET);
    } else if(accept(parser, TT_IF)) {
        if(!parse_expr(parser)) return 0;

        EMIT_RESERVE(parser, I_JZ, a);

        if(!expect(parser, TT_THEN)) return 0;

        if(accept(parser, TT_NEWLINE)) {
elseif:
            if(!parse_stmts(parser)) return 0;

            if(accept(parser, TT_END)) {

                accept(parser, TT_IF);
                SET_OPERAND(parser, a, parser->ncode);

            } else if(accept(parser, TT_ELSEIF)) {

                if(nends == MAX_CASES)
                    return w_error("%u: Too many `ELSEIF`s (max %d)", parser->line, MAX_CASES);

                EMIT_RESERVE(parser, I_JMP, ends[nends++]);
                SET_OPERAND(parser, a, parser->ncode);
                if(!parse_expr(parser)) return 0;
                EMIT_RESERVE(parser, I_JZ, a);

                if(!expect(parser, TT_THEN)) return 0;

                if(!expect(parser, TT_NEWLINE)) return 0;
                goto elseif;

            } else if(accept(parser, TT_ELSE)) {

                if(!expect(parser, TT_NEWLINE)) return 0;
                EMIT_RESERVE(parser, I_JMP, a2);
                SET_OPERAND(parser, a, parser->ncode);
                if(!parse_stmts(parser)) return 0;
                if(!expect(parser, TT_END)) return 0;
                accept(parser, TT_IF);
                SET_OPERAND(parser, a2, parser->ncode);

            } else {
                return w_error("%u: END IF expected", parser->line);
            }

            while(nends)
                SET_OPERAND(parser, ends[--nends], parser->ncode);

        } else {
            if(!parse_stmt(parser)) return 0;
            if(accept(parser, TT_ELSE)) {
                EMIT_RESERVE(parser, I_JMP, a2);
                SET_OPERAND(parser, a, parser->ncode);
                if(!parse_stmt(parser)) return 0;
                SET_OPERAND(parser, a2, parser->ncode);
            } else {
                SET_OPERAND(parser, a, parser->ncode);
            }
        }

    } else if(accept(parser, TT_SELECT)) {
        w_ptr clauses[MAX_CASES], nclauses;
        if(!parse_expr(parser)) return 0; /* (X) */
        if(!expect(parser, TT_NEWLINE)) return 0;
        while(accept(parser, TT_CASE)) {
            if(nends == MAX_CASES)
                return w_error("%u: Too many `CASE`s (max %d)", parser->line, MAX_CASES);

            if(a != 0)
                SET_OPERAND(parser, a, parser->ncode);
            nclauses = 0;
            do {
                if(nclauses == MAX_CASES)
                    return w_error("%u: Too many clauses in `CASE` (max %d)", parser->line, MAX_CASES);
                EMIT(parser, I_DUP);
                if(!parse_literal(parser)) return 0;
                EMIT(parser, I_CMPEQ);
                EMIT_RESERVE(parser, I_JNZ, clauses[nclauses++]);
            } while(accept(parser, ','));
            EMIT_RESERVE(parser, I_JMP, a);

            while(nclauses)
                SET_OPERAND(parser, clauses[--nclauses], parser->ncode);

            if(!expect(parser, TT_NEWLINE)) return 0;
            EMIT(parser, I_CLR); /* Clear the value pushed at (X) */
            if(!parse_stmts(parser)) return 0;
            EMIT_RESERVE(parser, I_JMP, ends[nends++]);
        }
        if(a != 0)
            SET_OPERAND(parser, a, parser->ncode);
        EMIT(parser, I_CLR); /* Clear the value pushed at (X) */
        if(accept(parser, TT_DEFAULT)) {
            if(!expect(parser, TT_NEWLINE)) return 0;
            if(!parse_stmts(parser)) return 0;
        }
        if(!expect(parser, TT_END)) return 0;
        accept(parser, TT_SELECT);
        while(nends)
            SET_OPERAND(parser, ends[--nends], parser->ncode);

    } else if(accept(parser, TT_WHILE)) {
        start_loop(parser, TT_WHILE, &breaks, & continues);

        a = parser->ncode;
        if(!parse_expr(parser)) return 0;

        EMIT_RESERVE(parser, I_JZ, a2);

        if(!expect(parser, TT_DO)) return 0;
        if(!expect(parser, TT_NEWLINE)) return 0;

        if(!parse_stmts(parser)) return 0;

        if(!expect(parser, TT_WEND)) return 0;

        EMIT_PTR(parser, I_JMP, a);

        SET_OPERAND(parser, a2, parser->ncode);

        fix_breaks_and_continues(parser, parser->ncode, a);

    } else if(accept(parser, TT_DO)) {
        w_ptr c;
        start_loop(parser, TT_DO, &breaks, & continues);

        a = parser->ncode;
        if(!parse_stmts(parser)) return 0;

        if(!expect(parser,TT_LOOP)) return 0;

        c = parser->ncode;
        if(accept(parser, TT_WHILE)) {
            if(!parse_expr(parser)) return 0;
            EMIT_PTR(parser, I_JNZ, a);
        } else if(accept(parser, TT_UNTIL)) {
            if(!parse_expr(parser)) return 0;
            EMIT_PTR(parser, I_JZ, a);
        } else {
            EMIT_PTR(parser, I_JMP, a);
        }

        fix_breaks_and_continues(parser, parser->ncode, c);

    } else if(accept(parser, TT_FOR)) {
        w_ptr end, step, cond, body1, body2, comp, brk;
        start_loop(parser, TT_FOR, &breaks, & continues);

        if(!expect(parser, TT_ID))return 0;
        a = take_variable(parser, parser->lexeme, &pushop, &popop);
        if(a == EMIT_ERROR) return 0;

        if(accept(parser, '=')) {

            if(!parse_expr(parser)) return 0;
            EMIT_PTR(parser, popop, a);

            if(accept(parser, TT_TO))
                comp = TT_TO;
            else if(accept(parser, TT_DOWNTO))
                comp = TT_DOWNTO;
            else
                return w_error("%u: TO or DOWNTO expected", parser->line);

            EMIT_RESERVE(parser, I_JMP, body1);

            cond = parser->ncode;
            EMIT_PTR(parser, pushop, a);
            if(!parse_expr(parser)) return 0;
            if(comp == TT_TO) {
                EMIT(parser, I_CMPLE);
                EMIT_RESERVE(parser, I_JZ, end);
            } else {
                EMIT(parser, I_CMPLT);
                EMIT_RESERVE(parser, I_JNZ, end);
            }
            EMIT_RESERVE(parser, I_JMP, body2);

            step = parser->ncode;
            EMIT_PTR(parser, pushop, a);
            if(accept(parser, TT_STEP)) {
                if(!parse_expr(parser)) return 0;
            } else {
                EMIT_OPR(parser, I_PUSHN, comp == TT_TO ? 1 : -1);
            }
            EMIT(parser, I_ADD);
            EMIT_PTR(parser, popop, a);
            EMIT_PTR(parser, I_JMP, cond);

            SET_OPERAND(parser, body1, parser->ncode);
            SET_OPERAND(parser, body2, parser->ncode);

            if(accept(parser, TT_NEWLINE)) {
                if(!parse_stmts(parser)) return 0;
                if(!expect(parser, TT_NEXT))return 0;
            } else {
                if(!parse_stmt(parser)) return 0;
            }
            EMIT_PTR(parser, I_JMP, step);

            SET_OPERAND(parser, end, parser->ncode);
            brk = parser->ncode;

        } else if(accept(parser, TT_IN)) {

            if(!parse_expr(parser)) return 0;
            /* (1) This leaves an array/dict on the stack */
            EMIT(parser, I_DUP);
            EMIT(parser, I_FIRST);
            EMIT_PTR(parser, popop, a);

            body1 = parser->ncode;
            if(accept(parser, TT_NEWLINE)) {
                if(!parse_stmts(parser)) return 0;
                if(!expect(parser, TT_NEXT))return 0;
            } else {
                if(!parse_stmt(parser)) return 0;
            }

            step = parser->ncode;
            EMIT(parser, I_DUP);
            EMIT_PTR(parser, pushop, a);
            EMIT_RESERVE(parser, I_NEXT, end);
            EMIT_PTR(parser, popop, a);

            EMIT_PTR(parser, I_JMP, body1);

            SET_OPERAND(parser, end, parser->ncode);
            brk = parser->ncode;
            EMIT(parser, I_CLR); /* Clear the array/dict pushed at (1) */

        } else {
            return w_error("%u: bad FOR loop", parser->line);
        }

        fix_breaks_and_continues(parser, brk, step);
    } else if(accept(parser, TT_BREAK)) {
        if(!parser->breaks)
            return w_error("%u: Can't break here", parser->line);
        if(parser->breaks->n >= MAX_B_AND_CS)
            return w_error("%u: Too many `break`s in this loop", parser->line);
        EMIT_RESERVE(parser,I_JMP, parser->breaks->addr[parser->breaks->n]);
        parser->breaks->n++;
    } else if(accept(parser, TT_CONTINUE)) {
        if(!parser->continues)
            return w_error("%u: Can't continue here", parser->line);
        if(parser->continues->n >= MAX_B_AND_CS)
            return w_error("%u: Too many `continue`s in this loop", parser->line);
        EMIT_RESERVE(parser,I_JMP, parser->continues->addr[parser->continues->n]);
        parser->continues->n++;
    } else
        return w_error("%u: statement expected", parser->line);

    return 1;
}

#if 1
/* @@@@@
Pratt Parser for expressions
*/

typedef int (*nud_t)(Parser *, int);
typedef int (*led_t)(Parser *, int);

static int prec(int t);
static int expression(Parser *parser, int rbp);

static int nud_literal(Parser *parser, int token) {
    w_ptr a;
    if(token == TT_INT) {
        w_int value = w_atoi(parser->lexeme);
        EMIT_OPR(parser, I_PUSHN, value);
    } else if(token == TT_STR) {
        a = intern_string(parser, parser->lexeme, parser->len);
        if(a == EMIT_ERROR) return 0;
        EMIT_PTR(parser, I_PUSHS, a);
    } else if(token == '@') {
        /* TODO: The '@' will only work with global variables.
        I might have to rethink what I do with local variables. */
        if(!accept(parser, TT_ID))
            return w_error("%u: Identifier expected after @", parser->line);
        a = intern_string(parser, parser->lexeme, parser->len);
        if(a == EMIT_ERROR) return 0;
        EMIT_PTR(parser, I_PUSHS, a);
    }
    return 1;
}

static int nud_unary(Parser *parser, int token) {
    if(token == '-')
        EMIT_OPR(parser, I_PUSHN, 0);
	if(!expression(parser, 100))
        return 0;
    if(token == '-')
        EMIT(parser, I_SUB);
    return 1;
}

static int nud_not(Parser *parser, int token) {
	(void)token;
	if(!expression(parser, 60))
        return 0;
    EMIT(parser, I_NOT);
    return 1;
}

static int nud_parens(Parser *parser, int token) {
	(void)token;
    int result = expression(parser, 0);
	if(!accept(parser, ')'))
		return w_error("')' expected");
	return result;
}

static int nud_id(Parser *parser, int token) {

    w_ptr a, name;
    w_uint pushop, popop;
    (void)token;
    if(peek(parser, '[')) {
        a = take_variable(parser, parser->lexeme, &pushop, &popop);
        if(a == EMIT_ERROR) return 0;
        EMIT_PTR(parser, pushop, a);
        while(accept(parser, '[')) {
            if(!parse_expr(parser)) return 0;
            if(!expect(parser, ']')) return 0;
            EMIT(parser, I_AGET);
        }
    } else if(peek(parser, '(')) {
        w_uint nargs = 0;
        w_op_t opcode = I_CALL;
        w_ptr proc_ptr;
        W_proc *proc;
        name = intern_string(parser, parser->lexeme, parser->len);
        if(name == EMIT_ERROR) return 0;
        if(!accept(parser, '(')) return 0;
        if(!accept(parser, ')')) {
            while(1) {
                accept(parser, TT_NEWLINE);
                if(!parse_expr(parser)) return 0;
                nargs++;
                if(nargs > 32) return w_error("%u: too many arguments", parser->line);
                if(!accept(parser, ',')) break;
            }
            if(!expect(parser, ')')) return 0;
        }

        proc_ptr = get_proc(parser, name);
        if(proc_ptr) {
            proc = REAL_ADDR(parser->meta, proc_ptr);
            if(proc->dest != SENTINEL) {
                proc = REAL_ADDR(parser->meta, proc_ptr);
                if(proc->nargs != nargs) {
                    char *pname = REAL_ADDR(parser->meta, proc->name + sizeof(struct W_string_head));
                    return w_error("%u: %s expects %d args; got %d", parser->line, pname, proc->nargs, nargs);
                }
            }
        } else {
            /* Make a note of how many args we called the proc with
            to check when the PROC is actually defined */
            proc_ptr = set_proc(parser, name, SENTINEL);
            proc = REAL_ADDR(parser->meta, proc_ptr);
            proc->nargs = nargs;
        }

        EMIT_OPR(parser, I_SAVEBP, nargs);
        if(parser->ncode + sizeof(w_op_t) + sizeof(w_ptr) >= W_MAX_CODE) {
            w_error("%u: insufficient code space", parser->line);
            return EMIT_ERROR;
        }
        *((w_op_t *)(parser->code + parser->ncode)) = opcode | WIDE_OPERAND;
        parser->ncode += sizeof(w_op_t);
        *((w_ptr *)(parser->code + parser->ncode)) = name;
        parser->ncode += sizeof(w_ptr);
        EMIT_OPR(parser, I_PUSHG, 0);

    } else {
        a = take_variable(parser, parser->lexeme, &pushop, &popop);
        if(a == EMIT_ERROR) return 0;
        /* TODO: Maybe if it turns out that there's a proc with the
        same name we should give the user an error, because they
        might be omitting the '()' when invoking the procedure */
        EMIT_PTR(parser, pushop, a);
    }
    return 1;
}

static int nud_function(Parser *parser, int token) {
    w_uint nargs = 0, fi = parser->last_fun;
    (void)token;
    if(!expect(parser, '(')) return 0;
    if(!accept(parser, ')')) {
        while(1) {
            if(!expression(parser, 0)) return 0;
            nargs++;
            if(nargs > 32) return w_error("%u: too many arguments", parser->line);
            if(!accept(parser, ',')) break;
        }
        if(!expect(parser, ')')) return 0;
    }
    assert(nargs < 256);
    EMIT_OPR(parser, I_SAVEBP, nargs);
    EMIT_PTR(parser, I_CALLX, fi);
    EMIT_OPR(parser, I_PUSHG, 0);
    return 1;
}

static int nud_array(Parser *parser, int token) {
    w_uint elems = 0;
    w_ptr pos = parser->ncode;
    (void)token;
    EMIT(parser, I_DIM);
    *((w_ptr *)(parser->code + pos)) |= WIDE_OPERAND;
    pos = parser->ncode;
    parser->ncode += sizeof(w_ptr);
    if(!accept(parser, ']')) {
        do {
            accept(parser, TT_NEWLINE); /* newlines after the comma are accepted */
            if(peek(parser, ']')) break; /* comma before the closing brace: `,]` */
            EMIT(parser, I_DUP);
            EMIT_OPR(parser, I_PUSHN, ++elems);
            if(!parse_expr(parser)) return 0;
            EMIT(parser, I_ASET);
        } while(accept(parser, ','));
        if(!expect(parser, ']')) return 0;
    }
    *((w_ptr *)(parser->code + pos)) = elems;
    return 1;
}

static int nud_dict(Parser *parser, int token) {
    w_uint elems = 0, size = 8;
    w_ptr pos = parser->ncode;
    (void)token;
    EMIT(parser, I_DICT);
    *((w_ptr *)(parser->code + pos)) |= WIDE_OPERAND;
    pos = parser->ncode;
    parser->ncode += sizeof(w_ptr);
    if(!accept(parser, '}')) {
        do {
            accept(parser, TT_NEWLINE); /* newlines after the comma are accepted */
            if(peek(parser, '}')) break; /* comma before the closing brace: `,}` */
            EMIT(parser, I_DUP);
            if(accept(parser, TT_INT)) {
                w_int value = w_atoi(parser->lexeme);
                EMIT_OPR(parser, I_PUSHN, value);
            } else if(accept(parser, TT_STR)) {
                w_ptr a = intern_string(parser, parser->lexeme, parser->len);
                if(a == EMIT_ERROR) return 0;
                EMIT_PTR(parser, I_PUSHS, a);
            } else
                return w_error("%u: key expected", parser->line);
            if(!expect(parser, ':')) return 0;
            if(!parse_expr(parser)) return 0;
            EMIT(parser, I_ASET);
            elems++;
        } while(accept(parser, ','));
        if(!expect(parser, '}')) return 0;
    }
    while(size < elems * 4 / 3) size <<= 1;
    *((w_ptr *)(parser->code + pos)) = size;
    return 1;
}

static int binop(Parser *parser, int token) {
	if(!expression(parser, prec(token))) return 0;
    switch(token) {
		case '&': EMIT(parser, I_CAT); break;
		case '+': EMIT(parser, I_ADD); break;
		case '-': EMIT(parser, I_SUB); break;
		case '*': EMIT(parser, I_MUL); break;
		case '/': EMIT(parser, I_DIV); break;
		case TT_MOD: EMIT(parser, I_MOD); break;
		case '=':   EMIT(parser, I_CMPEQ); break;
		case '<':   EMIT(parser, I_CMPLT); break;
		case TT_LE: EMIT(parser, I_CMPLE); break;
		case TT_NEQ: EMIT(parser, I_CMPEQ); EMIT(parser, I_NOT); break;
		case '>':    EMIT(parser, I_CMPLE); EMIT(parser, I_NOT); break;
		case TT_GE:  EMIT(parser, I_CMPLT); EMIT(parser, I_NOT); break;
		case TT_AND: EMIT(parser, I_AND); break;
		case TT_OR:  EMIT(parser, I_OR); break;
        default: w_error("shouldn't happen :("); return 0;
	}
    return 1;
}
typedef struct {
	int lbp;
	nud_t nud;
	led_t led;
} operator_t;

static const operator_t operators[] = {
	[TT_END] = {.lbp = 0},
	[TT_INT] = { .nud = nud_literal},
	[TT_STR] = { .nud = nud_literal},
	[TT_NOT] = { .nud = nud_not},
	[TT_ID] = { .nud = nud_id},
	[TT_FUNCTION] = { .nud = nud_function},
	['['] = { .nud = nud_array},
	[']'] = {.lbp = 0},
	['{'] = { .nud = nud_dict},
	['}'] = {.lbp = 0},
	['@'] = { .nud = nud_literal},
	[TT_OR] = {.lbp = 50, .led = binop},
	[TT_AND] = {.lbp = 60, .led = binop},
	['='] = {.lbp = 70, .led = binop},
	['<'] = {.lbp = 70, .led = binop},
	['>'] = {.lbp = 70, .led = binop},
	[TT_NEQ] = {.lbp = 70, .led = binop},
	[TT_LE] = {.lbp = 70, .led = binop},
	[TT_GE] = {.lbp = 70, .led = binop},
	['&'] = {.lbp = 80, .led = binop},
	['-'] = {.lbp = 90, .nud = nud_unary, .led = binop},
	['+'] = {.lbp = 90, .nud = nud_unary, .led = binop},
	['*'] = {.lbp = 100, .led = binop},
	['/'] = {.lbp = 100, .led = binop},
	[TT_MOD] = {.lbp = 20, .led = binop},
	['('] = {.nud = nud_parens},
	[')'] = {.lbp = 0},
};

static int prec(int t) {
	return operators[t].lbp;
}

static int expression(Parser *parser, int rbp) {
	int t = parser->token;
    if(next_sym(parser) == TT_ERROR) return 0;
	nud_t nud = operators[t].nud;
	if(!nud)
		return w_error("expression expected");
	if(!nud(parser, t))
        return 0;
	while(rbp < operators[parser->token].lbp) {
        t = parser->token;
        if(next_sym(parser) == TT_ERROR) return 0;
		assert(operators[t].led);
		if(!operators[t].led(parser, t))
            return 0;
	}
	return 1;
}

static int parse_expr(Parser *parser) {
    return expression(parser, 0);
}

/* TODO: `parse_literal` only used once, so you can inline it */
static int parse_literal(Parser *parser) {
    int t = parser->token;
    next_sym(parser);
    return nud_literal(parser, t);
}
/* @@@@@@@@@@ */
#else
/**
 * expr = or_expr
 */
static int parse_expr(Parser *parser) {
    return parse_or(parser);
}

/**
 * or_expr = and_expr { "or" and_expr }
 */
static int parse_or(Parser *parser) {
    if(!parse_and(parser)) return 0;
    while(accept(parser, TT_OR)) {
        accept(parser, TT_NEWLINE);
        if(!parse_and(parser)) return 0;
        EMIT(parser, I_OR);
    }
    return 1;
}

/**
 * and_expr = not_expr { "and" not_expr }
 */
static int parse_and(Parser *parser) {
    if(!parse_not(parser)) return 0;
    while(accept(parser, TT_AND)) {
        accept(parser, TT_NEWLINE);
        if(!parse_not(parser)) return 0;
        EMIT(parser, I_AND);
    }
    return 1;
}

/**
 * not_expr = "not" conditional
 *          | conditional
 */
static int parse_not(Parser *parser) {
    if(accept(parser, TT_NOT)) {
        if(!parse_cond(parser)) return 0;
        EMIT(parser, I_NOT);
        return 1;
    }
    return parse_cond(parser);
}

/**
 * conditional = cat { ( "=" | "<" | ">" | "<>" | "<=" | ">=" ) cat }
 */
static int parse_cond(Parser *parser) {
    if(!parse_cat(parser)) return 0;
    while(accept(parser, '=') || accept(parser, '<') || accept(parser, '>') ||
        accept(parser, TT_NEQ) || accept(parser, TT_LE) || accept(parser, TT_GE)) {
        int op = parser->last_token;
        accept(parser, TT_NEWLINE);
        if(!parse_cat(parser)) return 0;
        if(op == '=')
            EMIT(parser, I_CMPEQ);
        else if(op == '<')
            EMIT(parser, I_CMPLT);
        else if(op == TT_LE)
            EMIT(parser, I_CMPLE);
        else {
            if(op == TT_NEQ)
                EMIT(parser, I_CMPEQ);
            else if(op == '>')
                EMIT(parser, I_CMPLE);
            else if(op == TT_GE)
                EMIT(parser, I_CMPLT);
            EMIT(parser, I_NOT);
        }
    }
    return 1;
}

/**
 * cat = term { "&" term }
 */
static int parse_cat(Parser *parser) {
    if(!parse_term(parser)) return 0;
    while(accept(parser, '&')) {
        accept(parser, TT_NEWLINE);
        if(!parse_term(parser)) return 0;
        EMIT(parser, I_CAT);
    }
    return 1;
}

/**
 * term = factor { ("+"|"-") factor }
 */
static int parse_term(Parser *parser) {
    if(!parse_factor(parser)) return 0;
    while(accept(parser, '+') || accept(parser, '-')) {
        int op = parser->last_token;
        accept(parser, TT_NEWLINE);
        if(!parse_factor(parser)) return 0;
        if(op == '+') EMIT(parser, I_ADD);
        if(op == '-') EMIT(parser, I_SUB);
    }
    return 1;
}

/**
 * factor = unary {("*" | "/" | "mod") unary}
 */
static int parse_factor(Parser *parser) {
    if(!parse_unary(parser)) return 0;
    while(accept(parser, '*') || accept(parser, '/') || accept(parser, TT_MOD)) {
        int op = parser->last_token;
        if(!parse_unary(parser)) return 0;
        if(op == '*') EMIT(parser, I_MUL);
        if(op == '/') EMIT(parser, I_DIV);
        if(op == TT_MOD) EMIT(parser, I_MOD);
    }
    return 1;
}

/**
 * unary = ["-"|"+"] value
 */
static int parse_unary(Parser *parser) {
    if(accept(parser, '-')) {
        EMIT_OPR(parser, I_PUSHN, 0);
        if(!parse_value(parser)) return 0;
        EMIT(parser, I_SUB);
        return 1;
    } else if(accept(parser, '+')) { /* do nothing */ }
    return parse_value(parser);
}

/**
 * value = ID { "[" expr "]" }
 *      | ID "(" [args] ")"
 *      | FUNCTION "(" [args] ")"
 *      | "(" expr ")"
 *      | array
 *      | dictionary
 *      | literal
 *
 * array = "[" expr { "," expr } "]"
 * dictionary = "{" [ [NL] key ":" expr { "," [NL] key ":" expr} [","] ] "}"
 *
 * key = INT | STRING
 */
static int parse_value(Parser *parser) {
    w_ptr a, name;
    w_uint pushop, popop;
    if(accept(parser, TT_ID)) {
        if(peek(parser, '[')) {
            a = take_variable(parser, parser->lexeme, &pushop, &popop);
            if(a == EMIT_ERROR) return 0;
            EMIT_PTR(parser, pushop, a);
            while(accept(parser, '[')) {
                if(!parse_expr(parser)) return 0;
                if(!expect(parser, ']')) return 0;
                EMIT(parser, I_AGET);
            }
        } else if(peek(parser, '(')) {
            w_uint nargs = 0;
            w_op_t opcode = I_CALL;
            w_ptr proc_ptr;
            W_proc *proc;
            name = intern_string(parser, parser->lexeme, parser->len);
            if(name == EMIT_ERROR) return 0;
            if(!accept(parser, '(')) return 0;
            if(!accept(parser, ')')) {
                while(1) {
                    accept(parser, TT_NEWLINE);
                    if(!parse_expr(parser)) return 0;
                    nargs++;
                    if(nargs > 32) return w_error("%u: too many arguments", parser->line);
                    if(!accept(parser, ',')) break;
                }
                if(!expect(parser, ')')) return 0;
            }

            proc_ptr = get_proc(parser, name);
            if(proc_ptr) {
                proc = REAL_ADDR(parser->meta, proc_ptr);
                if(proc->dest != SENTINEL) {
                    proc = REAL_ADDR(parser->meta, proc_ptr);
                    if(proc->nargs != nargs) {
                        char *pname = REAL_ADDR(parser->meta, proc->name + sizeof(struct W_string_head));
                        return w_error("%u: %s expects %d args; got %d", parser->line, pname, proc->nargs, nargs);
                    }
                }
            } else {
                /* Make a note of how many args we called the proc with
                to check when the PROC is actually defined */
                proc_ptr = set_proc(parser, name, SENTINEL);
                proc = REAL_ADDR(parser->meta, proc_ptr);
                proc->nargs = nargs;
            }

            EMIT_OPR(parser, I_SAVEBP, nargs);
            if(parser->ncode + sizeof(w_op_t) + sizeof(w_ptr) >= W_MAX_CODE) {
                w_error("%u: insufficient code space", parser->line);
                return EMIT_ERROR;
            }
            *((w_op_t *)(parser->code + parser->ncode)) = opcode | WIDE_OPERAND;
            parser->ncode += sizeof(w_op_t);
            *((w_ptr *)(parser->code + parser->ncode)) = name;
            parser->ncode += sizeof(w_ptr);
            EMIT_OPR(parser, I_PUSHG, 0);

        } else {
            a = take_variable(parser, parser->lexeme, &pushop, &popop);
            if(a == EMIT_ERROR) return 0;
            /* TODO: Maybe if it turns out that there's a proc with the
            same name we should give the user an error, because they
            might be omitting the '()' when invoking the procedure */
            EMIT_PTR(parser, pushop, a);
        }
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
        EMIT_OPR(parser, I_SAVEBP, nargs);
        EMIT_PTR(parser, I_CALLX, fi);
        EMIT_OPR(parser, I_PUSHG, 0);
    } else if(accept(parser, '(')) {
        if(!parse_expr(parser)) return 0;
        return expect(parser, ')');
    } else if(accept(parser, '[')) {
        w_uint elems = 0;
        w_ptr pos = parser->ncode;
        EMIT(parser, I_DIM);
        *((w_ptr *)(parser->code + pos)) |= WIDE_OPERAND;
        pos = parser->ncode;
        parser->ncode += sizeof(w_ptr);
        if(!accept(parser, ']')) {
            do {
                accept(parser, TT_NEWLINE); /* newlines after the comma are accepted */
                if(peek(parser, ']')) break; /* comma before the closing brace: `,]` */
                EMIT(parser, I_DUP);
                EMIT_OPR(parser, I_PUSHN, ++elems);
                if(!parse_expr(parser)) return 0;
                EMIT(parser, I_ASET);
            } while(accept(parser, ','));
            if(!expect(parser, ']')) return 0;
        }
        *((w_ptr *)(parser->code + pos)) = elems;
    } else if(accept(parser, '{')) {
        w_uint elems = 0, size = 8;
        w_ptr pos = parser->ncode;
        EMIT(parser, I_DICT);
        *((w_ptr *)(parser->code + pos)) |= WIDE_OPERAND;
        pos = parser->ncode;
        parser->ncode += sizeof(w_ptr);
        if(!accept(parser, '}')) {
            do {
                accept(parser, TT_NEWLINE); /* newlines after the comma are accepted */
                if(peek(parser, '}')) break; /* comma before the closing brace: `,}` */
                EMIT(parser, I_DUP);
                if(accept(parser, TT_INT)) {
                    w_int value = w_atoi(parser->lexeme);
                    EMIT_OPR(parser, I_PUSHN, value);
                } else if(accept(parser, TT_STR)) {
                    a = intern_string(parser, parser->lexeme, parser->len);
                    if(a == EMIT_ERROR) return 0;
                    EMIT_PTR(parser, I_PUSHS, a);
                } else
                    return w_error("%u: key expected", parser->line);
                if(!expect(parser, ':')) return 0;
                if(!parse_expr(parser)) return 0;
                EMIT(parser, I_ASET);
                elems++;
            } while(accept(parser, ','));
            if(!expect(parser, '}')) return 0;
        }
        while(size < elems * 4 / 3) size <<= 1;
        *((w_ptr *)(parser->code + pos)) = size;
    } else
        return parse_literal(parser);
    return 1;
}

/**
 * literal = INT
 *         | STRING
 *         | "@" ID
 */
static int parse_literal(Parser *parser) {
    w_ptr a;
    if(accept(parser, TT_INT)) {
        w_int value = w_atoi(parser->lexeme);
        EMIT_OPR(parser, I_PUSHN, value);
    } else if(accept(parser, TT_STR)) {
        a = intern_string(parser, parser->lexeme, parser->len);
        if(a == EMIT_ERROR) return 0;
        EMIT_PTR(parser, I_PUSHS, a);
    } else if(accept(parser, '@')) {
        /* TODO: The '@' will only work with global variables.
        I might have to rethink it when I add local variables. */
        if(!accept(parser, TT_ID))
            return w_error("%u: Identifier expected after @", parser->line);
        a = intern_string(parser, parser->lexeme, parser->len);
        if(a == EMIT_ERROR) return 0;
        EMIT_PTR(parser, I_PUSHS, a);
    } else
        return w_error("%u: expression expected", parser->line);
    return 1;
}
#endif

/**
 * ```
 */

static w_ptr bc_c_alloc(W_bytecode *bc, w_ptr size) {
    w_ptr ptr = bc->romsize;
    if(size & 0x01) size++;
    if(ptr + size > W_MAX_ROM)
        return w_error("out of ROM space");
    bc->romsize += size;
    return ptr;
}

static w_uint find_line_meta(const char *meta, w_ptr pc);
static w_op_t decode(unsigned char *code, w_ptr *pc, w_int *operand);

static int resolve_procs(W_bytecode *bc) {
    w_ptr p = 0, a;
    w_uint opcode, addr;
    w_int operand = 0;

    const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
    unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);
    const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
    W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

    while(p < hdr->code_size) {
        addr = p;
        opcode = decode(code, &p, &operand);
        if(opcode == I_CALL) {
            char *name = REAL_ADDR(meta, operand + sizeof(struct W_string_head));
            a = metahdr->procs;
            while(a) {
                W_proc *proc = REAL_ADDR(meta, a);
                if(proc->dest != SENTINEL) {
                    char *lname = REAL_ADDR(meta, proc->name + sizeof(struct W_string_head));
                    if(!w_strcmp(name, lname)) {
                        *((w_uint *)(code + addr + sizeof(w_op_t))) = proc->dest;
                        goto next;
                    }
                }
                a = proc->next;
            }
            w_error("%u: call to undefined proc '%s'", find_line_meta(meta, p), name);
            return 0;
        }
next:
#ifndef __VBCC__
        (void)0;
#endif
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

    parser->token = 0;

    parser->ncode = 0;
    w_memset(parser->code, 0, W_MAX_CODE);

    parser->meta_size = sizeof(struct W_meta_header);
    w_memset(parser->meta, 0, W_MAX_CONST);

    parser->breaks = NULL;
    parser->continues = NULL;
    parser->proc = NULL;
    parser->nautos = 0;

    parser->strings = 0;
    parser->vars = 0;
    parser->procs = 0;
    parser->lines = 0;
    parser->nvars = 0; /* The var at index 0 is for the return value of functions */

    parser->fun_index = 0;
}

static int compile_pass(W_bytecode *bc, struct input_reader *reader) {
    int sym;

    w_ptr hdr_ptr;
    W_bytecode_header *hdr;
    W_meta_header *metahdr;

#if W_REENTRANT
    Parser parser;
#else
    static Parser parser;
#endif

    init_parser(&parser, reader);

    sym = next_sym(&parser);
    if(sym == TT_ERROR)
        return 0;

    while(!peek(&parser, TT_EOF)) {
        if(!parse_program(&parser))
            return 0;
    }

    EMIT(&parser, I_END);

    hdr_ptr = bc_c_alloc(bc, sizeof *hdr);
    assert(hdr_ptr == 0);
    hdr = REAL_ADDR(bc->rom, hdr_ptr);

    hdr->code_offset = bc_c_alloc(bc, parser.ncode);
    if(!hdr->code_offset) return 0;
    w_memcpy(REAL_ADDR(bc->rom, hdr->code_offset), parser.code, parser.ncode);
    hdr->code_size = parser.ncode;

    hdr->meta_offset = bc_c_alloc(bc, parser.meta_size);
    if(!hdr->meta_offset) return 0;
    w_memcpy(REAL_ADDR(bc->rom, hdr->meta_offset), parser.meta, parser.meta_size);
    hdr->meta_size = parser.meta_size;

    metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

    metahdr->strings = parser.strings;
    metahdr->vars = parser.vars;
    metahdr->nvars = parser.nvars;
    metahdr->procs = parser.procs;
    metahdr->lines = parser.lines;

    return resolve_procs(bc);
}

static void init_bytecode(W_bytecode *bc) {
    /* It is rather important that these are all the same size: */
    assert(sizeof(w_uint) == sizeof(w_int) && sizeof(w_uint) == sizeof(w_ptr));

    bc->romsize = 0;
    w_memset(bc->rom, 0, W_MAX_ROM);
}

int w_compile_custom(W_bytecode *bc, int (*get_char)(void *), void *data) {
    struct input_reader reader;
    reader.get_char = get_char;
    reader.data = data;
    reader.last_char = 0;

    init_bytecode(bc);

    return compile_pass(bc, &reader);
}

struct string_input {
    const char *program;
    int pos;
};

static int string_input_get_char(void *data) {
    struct string_input *si = data;
    int ch = si->program[si->pos];
    if(ch) si->pos++;
    return ch;
}

int w_compile_string(W_bytecode *bc, const char *str) {
    struct string_input si;
    si.program = str;
    si.pos = 0;
    return w_compile_custom(bc, string_input_get_char, &si);
}

static int file_input_get_char(void *data) {
    FILE *file = data;
    int c = fgetc(file);
    if(c == EOF)
        return '\0';
    return c;
}

int w_compile_file(W_bytecode *bc, FILE *file) {
    return w_compile_custom(bc, file_input_get_char, file);
}

int w_printf(const char *fmt, ...) {
#if W_REENTRANT
    char buffer1[W_STR_SIZE+1];
#endif
    va_list arg;
    va_start(arg, fmt);
#if HAS_SNPRINTF
    vsnprintf(buffer1, sizeof buffer1, fmt, arg);
#else
    vsprintf(buffer1, fmt, arg);
#endif
    va_end(arg);
    assert(w_strlen(buffer1) <= 256);
    w_print_fun(buffer1);
    return 0;
}

int w_error(const char *fmt, ...) {
#if W_REENTRANT
    char buffer1[W_STR_SIZE+1];
#endif
    va_list arg;
    va_start(arg, fmt);
#if HAS_SNPRINTF
    vsnprintf(buffer1, sizeof buffer1, fmt, arg);
#else
    vsprintf(buffer1, fmt, arg);
#endif
    va_end(arg);
    assert(w_strlen(buffer1) <= W_STR_SIZE);
    w_error_fun(buffer1);
    return 0;
}

/* Case insensitive strcmp() */
static int w_stricmp(const char *p, const char *q) {
    for(;*p && w_tolower(*p) == w_tolower(*q); p++, q++);
    return w_tolower(*p) - w_tolower(*q);
}

static const char *w_itoa(int x, char *a, unsigned int n) {
	char *b = a, *c, t;
	assert(a && n > 0);
	if(!x) {
		if(n < 2) goto error;
		a[0] = '0';
		a[1] = '\0';
		return a;
	}
	if(x < 0) {
		*b++ = '-';
		x = -x;
		if(--n == 0) goto error;
	}
	c = b;
	while(x) {
		div_t d = div(x, 10);
		*b++ = d.rem + '0'; /* *b++ = (x % 10) + '0'; */
		x = d.quot;         /* x /= 10; */
		if(--n == 0) goto error;
	}
    *b-- = '\0';
	while(c < b) {
		t = *c; *c++ = *b; *b-- = t;
	}
	return a;
error:
	*a = '\0';
	return a;
}

static void out_string(const char *s) {
#if W_REENTRANT
    char buffer2[W_STR_SIZE+1];
#endif
    char *o = buffer2;
    while(*s) {
        switch(*s) {
            case '\a': *(o++) = '\\'; *(o++) = 'a'; break;
            case '\b': *(o++) = '\\'; *(o++) = 'b'; break;
            case 0x1B: *(o++) = '\\'; *(o++) = 'e'; break;
            case '\f': *(o++) = '\\'; *(o++) = 'f'; break;
            case '\n': *(o++) = '\\'; *(o++) = 'n'; break;
            case '\r': *(o++) = '\\'; *(o++) = 'r'; break;
            case '\t': *(o++) = '\\'; *(o++) = 't'; break;
            case '\v': *(o++) = '\\'; *(o++) = 'v'; break;
            case '\\': *(o++) = '\\'; *(o++) = '\\'; break;
            case '"': *(o++) = '\\'; *(o++) = '"'; break;
            default: *(o++) = *s; break;
        }
        s++;
        if(o - buffer2 >= W_STR_SIZE - 10) {
            *o = '\0';
            w_print_fun(buffer2);
            o = buffer2;
        }
    }
    *o = '\0';
    w_print_fun(buffer2);
}

static void dump_bytecode(const W_bytecode *bc) {
    w_ptr p = 0, a;
    w_uint opcode;
    w_int operand = 0;

    const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
    unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);
    const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
    W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

    while(p < hdr->code_size) {
        w_printf("  %04X ", p);
        opcode = decode(code, &p, &operand);
        switch(opcode) {
            case I_NOP : w_printf("NOP\n"); break;

            case I_END : w_printf("END\n"); break;

            case I_PUSHN  : w_printf("%-8s %-4d\n", "PUSHN", (w_int)operand); break;
            case I_PUSHS :
                w_printf("%-8s %04X ; \"", "PUSHS", operand);
                out_string(meta + operand + sizeof(struct W_string_head));
                w_print_fun("\"\n");
                break;

            case I_PUSHG :
                w_printf("%-8s %04X ; ", "PUSHG", operand);
                if(operand) {
                    out_string(meta + operand + sizeof(struct W_string_head));
                    w_print_fun("\n");
                } else
                    w_print_fun("return value\n");
                break;
            case I_POPG :
                w_printf("%-8s %04X ; ", "POPG", operand);
                if(operand) {
                    out_string(meta + operand + sizeof(struct W_string_head));
                    w_print_fun("\n");
                } else
                    w_print_fun("return value\n");
                break;

            case I_PUSHB  : w_printf("%-8s %-4d ; arg[%d]\n", "PUSHB", operand, operand); break;
            case I_POPB  : w_printf("%-8s %-4d ; arg[%d]\n", "POPB", operand, operand); break;
            case I_PUSHL  : w_printf("%-8s %-4d ; local[%d]\n", "PUSHL", operand, operand); break;
            case I_POPL  : w_printf("%-8s %-4d ; local[%d]\n", "POPL", operand, operand); break;
            case I_JMP  :
                w_printf("%-8s %04X\n", "JMP", operand);
                break;
            case I_RET : w_printf("RET\n"); break;
            case I_JZ  :
                w_printf("%-8s %04X\n", "JZ", operand);
                break;
            case I_JNZ  :
                w_printf("%-8s %04X\n", "JNZ", operand);
                break;
            case I_SAVEBP  : w_printf("%-8s %04X\n", "SAVEBP", operand); break;
            case I_ENTER  :
                w_printf("%-8s %-4d ; %d local variables\n", "ENTER", operand, operand);
                break;
            case I_CALL  :
                w_printf("%-8s %04X ; ", "CALL", operand);
                a = metahdr->procs;
                while(a) {
                    W_proc *proc = REAL_ADDR(meta, a);
                    if(proc->dest == (w_ptr)operand) {
                        char *vname = REAL_ADDR(meta, proc->name + sizeof(struct W_string_head));
                        out_string(vname);
                        break;
                    }
                    a = proc->next;
                }
                w_print_fun("\n");
                break;
            case I_CALLX  :
                w_printf("%-8s %04X ; %s\n", "CALLX", operand, functions[operand].name);
                break;
            case I_ADD :   w_printf("%-8s\n", "ADD"); break;
            case I_SUB :   w_printf("%-8s\n", "SUB"); break;
            case I_MUL :   w_printf("%-8s\n", "MUL"); break;
            case I_DIV :   w_printf("%-8s\n", "DIV"); break;
            case I_MOD :   w_printf("%-8s\n", "MOD"); break;
            case I_CAT :   w_printf("%-8s\n", "CAT"); break;
            case I_AND :   w_printf("%-8s\n", "AND"); break;
            case I_OR  :   w_printf("%-8s\n", "OR"); break;
            case I_NOT :   w_printf("%-8s\n", "NOT"); break;
            case I_CMPEQ : w_printf("%-8s\n", "CMPEQ"); break;
            case I_CMPLT : w_printf("%-8s\n", "CMPLT"); break;
            case I_CMPLE : w_printf("%-8s\n", "CMPLE"); break;
            case I_DIM  : w_printf("%-8s %-4d\n", "DIM", (w_int)operand); break;
            case I_DICT : w_printf("%-8s %-4d\n", "DICT", (w_int)operand); break;
            case I_ASET : w_printf("%-8s\n", "ASET"); break;
            case I_AGET : w_printf("%-8s\n", "AGET"); break;
            case I_FIRST : w_printf("%-8s\n", "FIRST"); break;
            case I_NEXT : w_printf("%-8s %04X\n", "NEXT", (w_int)operand); break;
            case I_DUP : w_printf("%-8s\n", "DUP"); break;
            case I_CLR : w_printf("%-8s\n", "CLR"); break;
            default : w_printf("??? %-04X %-08X; indecipherable\n", opcode, operand); break;
        }
    }
}

void w_show_info(W_bytecode *bc) {
    w_ptr a;

    const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
    const char *meta = REAL_ADDR(bc->rom, hdr->meta_offset);
    W_meta_header *metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

    w_printf("Header Data ....:\n");

    w_printf(" * Code Offset .: %u\n", hdr->code_offset);
    w_printf(" * Code Size ...: %u bytes\n", hdr->code_size);
    w_printf(" * Meta Offset .: %u\n", hdr->meta_offset);
    w_printf(" * Meta Size ...: %u bytes\n", hdr->meta_size);

    w_printf("Code space .....: %u bytes\n", hdr->meta_offset - hdr->code_offset);

    dump_bytecode(bc);

    w_printf("Meta Data ......: %u bytes\n", hdr->meta_size);

    w_printf(" * Strings .....: %04X\n", metahdr->strings);
    w_printf(" * Vars ........: %04X (%u)\n", metahdr->vars, metahdr->nvars);
    w_printf(" * Procs .......: %04X\n", metahdr->procs);
    w_printf(" * Lines .......: %04X\n", metahdr->lines);

    if(metahdr->strings) {
        w_ptr slen = 0, n = 0;
        w_printf("Strings ........:\n");
        a = metahdr->strings;
        while(a) {
            W_string_head *head = REAL_ADDR(meta, a);
            w_printf("  %04X: %-3d \"", a, head->len);
            slen += head->len;
            a += sizeof(struct W_string_head);
            out_string(meta + a);
            w_print_fun("\"\n");
            a = head->next;
            n++;
        }
        w_printf("  * Total length ....: %u + %u + %u bytes \n", slen, n, n * (unsigned short)sizeof(struct W_string_head));
    }

    if(metahdr->vars) {
        w_printf("Variables ......: %u\n", metahdr->nvars);
        a = metahdr->vars;
        while(a) {
            W_variable_meta *var = REAL_ADDR(meta, a);
            char *vname = REAL_ADDR(meta, var->name + sizeof(struct W_string_head));
            w_printf("  %04X: %-16s\n", a, vname);
            a = var->next;
        }
    }

    if(metahdr->procs) {
        w_printf("Procs ..........:\n");
        a = metahdr->procs;
        while(a) {
            W_proc *proc = REAL_ADDR(meta, a);
            char *vname = REAL_ADDR(meta, proc->name);
            w_printf("  %04X: %-16s/%-2d => %04X\n", a, vname + sizeof(struct W_string_head), proc->nargs, proc->dest);
            a = proc->next;
        }
    }

    if(metahdr->lines) {
        w_printf("Lines ..........:\n");
        a = metahdr->lines;
        while(a) {
            W_line_number *line = REAL_ADDR(meta, a);
            w_printf("  %04X: Line %u at %04X\n", a, line->line, line->dest);
            a = line->next;
        }
    }

}

#ifndef __WATCOMC__
#pragma pack(push, 1)
#endif
typedef struct io_header {
    char sig[3];
    unsigned char version;
    w_uint bom;
    w_uint chksum;
    w_uint romsize;
} io_header;
#ifndef __WATCOMC__
#pragma pack(pop)
#endif

/* The purpose of the checksum is to make sure that the interpreter that's
going to run the bytecode has the same functions as the one that was used
to compile it (If they differ you're going to have some hurt).
https://en.wikipedia.org/wiki/Fletcher%27s_checksum#Straightforward */
static w_uint get_checksum() {
    w_uint sum1 = 0, sum2 = 0, i, j;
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

    w_strcpy(hdr.sig, "BC");
    hdr.version = FILE_VERSION | (sizeof(w_ptr) << 4);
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

#if !WTS_32BIT
/* For fixing endianess issues in the 16-bit build.
I've decided against fixing these in the 32-bit build.
*/
static w_uint fix_uint(w_uint in) {
    return ((in >> 8) & 0xFF) + ((in & 0xFF) << 8);
}

static void fix_bytecode(const W_bytecode *bc) {
    w_ptr p = 0;

    const W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
    unsigned char *code = REAL_ADDR(bc->rom, hdr->code_offset);

    while(p < hdr->code_size) {
        w_uint *op = (w_uint *)(code + p);
        *op = fix_uint(*op);
        p += 2;
    }
}

static void fix_endianess(W_bytecode *bc) {
    w_ptr a;
    W_bytecode_header *hdr = REAL_ADDR(bc->rom, 0);
    char *meta;
    W_meta_header *metahdr;

    assert(sizeof(w_uint) == 2);

    hdr->code_offset = fix_uint(hdr->code_offset);
    hdr->code_size = fix_uint(hdr->code_size);
    hdr->meta_offset = fix_uint(hdr->meta_offset);
    hdr->meta_size = fix_uint(hdr->meta_size);

    meta = REAL_ADDR(bc->rom, hdr->meta_offset);
    metahdr = REAL_ADDR(bc->rom, hdr->meta_offset);

    metahdr->strings = fix_uint(metahdr->strings);
    metahdr->vars = fix_uint(metahdr->vars);
    metahdr->nvars = fix_uint(metahdr->nvars);
    metahdr->procs = fix_uint(metahdr->procs);
    metahdr->lines = fix_uint(metahdr->lines);

    if(metahdr->strings) {
        a = metahdr->strings;
        while(a) {
            W_string_head *head = REAL_ADDR(meta, a);
            head->next = fix_uint(head->next);
            a = head->next;
        }
    }

    if(metahdr->vars) {
        a = metahdr->vars;
        while(a) {
            W_variable_meta *var = REAL_ADDR(meta, a);
            var->name = fix_uint(var->name);
            var->next = fix_uint(var->next);
            a = var->next;
        }
    }

    if(metahdr->procs) {
        a = metahdr->procs;
        while(a) {
            W_proc *proc = REAL_ADDR(meta, a);
            proc->name = fix_uint(proc->name);
            proc->dest = fix_uint(proc->dest);
            proc->next = fix_uint(proc->next);
            a = proc->next;
        }
    }

    if(metahdr->lines) {
        a = metahdr->lines;
        while(a) {
            W_line_number *line = REAL_ADDR(meta, a);
            line->line = fix_uint(line->line);
            line->dest = fix_uint(line->dest);
            line->next = fix_uint(line->next);
            a = line->next;
        }
    }

    fix_bytecode(bc);
}
#endif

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

    if(w_strcmp(hdr.sig, "BC")) {
        w_error("w_load_bytecode: invalid file");
        goto error;
    }
    if(((hdr.version & 0xF0) >> 4) != sizeof(w_ptr)) {
        w_error("w_load_bytecode: mismatched word size");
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
#if !WTS_32BIT
        hdr.chksum = fix_uint(hdr.chksum);
        hdr.romsize = fix_uint(hdr.romsize);
#else
        /* For now I'm not going to fix the endianess in the 32-bit build. */
        w_error("w_load_bytecode: mismatched endianess");
        goto error;
#endif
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

#if !WTS_32BIT
    if(swapped)
        fix_endianess(bc);
#endif

    rv = 1;

error:
    fclose(f);
    return rv;
}

/* Maybe I should've kept the stack at the top of rt->ram and have it grow
downwards, but I didn't, and the way I did it has at least some benefits */
#define MAX_STACK   128

typedef enum {HO_STRING, HO_ARRAY, HO_DICT, HO_CONS} HOType;

typedef struct HeapObj {
    /* Maybe we can combine the type and the size to save some space? */
    w_uint type; /* actually a HOType, but that adds 2 bytes on modern systems */
    w_uint size;
    w_ptr mark;
} HeapObj ;

/* I observe that the arrays when compiled on modern systems (clang and gcc)
occupy about twice as much memory as when compiled with retro compilers.
It's not the end of the world, but I'd like to know why. */
typedef struct HeapArray {
    HeapObj obj;
    w_uint  dim;
#if FLEXIBLE_ARRAY
    W_value elements[];
#else
    W_value elements[1];
#endif
} HeapArray;

typedef struct HeapCons {
    HeapObj obj;
    W_value car;
    W_value cdr;
} HeapCons;

typedef struct HeapDict {
    HeapObj obj;
    w_uint  fill; /* Number of elements in the table */
    W_value buckets; /* An array */
} HeapDict;

static int isdptr(W_value *val) {
    return val->type == WV_DSTR || val->type == WV_ARR || val->type == WV_CONS || val->type == WV_DICT;
}

#define CHAR_PTR(x) REAL_ADDR(rt->ram, (x) + sizeof(struct HeapObj))

#if DEBUG_GC
static void gc_debug_memory(W_runtime *rt) {
    w_ptr addr = rt->heap;
    printf("HEAP ------------------\n");
    while(addr < rt->bump) {
        HeapObj *obj = REAL_ADDR(rt->ram, addr);
        if(obj->type == HO_STRING) {
            char *str = REAL_ADDR(rt->ram, addr + sizeof(struct HeapObj));
            printf("@ %04X:%d [%04X]: \"%s\"\n", addr, obj->size, obj->mark, str);
        } else if(obj->type == HO_ARRAY) {
            int i;
            HeapArray *arr = (HeapArray*)obj;
            printf("@ %04X:%d [%04X]: Array[%d]\n", addr, obj->size, obj->mark, arr->dim);
            for(i = 0; i < arr->dim; i++) {
                W_value *val = &arr->elements[i];
                if(isdptr(val)) {
                    printf("    * [%d] => [%04X]\n", i, val->v.ap);
                }
            }
        } else if(obj->type == HO_CONS) {
            HeapCons *cons = (HeapCons*)obj;
            W_value *car, *cdr;
            printf("@ %04X:%d [%04X]: Cons\n", addr, obj->size, obj->mark);
            car = &cons->car;
            if(isdptr(car)) {
                printf("    * car => [%04X]\n", car->v.ap);
            }
            cdr = &cons->cdr;
            if(isdptr(cdr)) {
                printf("    * cdr => [%04X]\n", cdr->v.ap);
            }
        } else if(obj->type == HO_DICT) {
            HeapDict *dic = (HeapDict*)obj;
            printf("@ %04X:%d [%04X]: Dict [%04X]\n", addr, obj->size, obj->mark, dic->buckets.v.ap);
        } else {
            /* should never happen... */
            w_printf("error: Unexpected heap object (%04X: %02X; %u)\n", addr, obj->type, obj->size);
        }

        addr += obj->size;
    }
    printf("-----------------------\n");
}
#else
#  define gc_debug_memory(x)
#endif

/*
Mark-compact garbage collector.

References:
https://en.wikipedia.org/wiki/Mark-compact_algorithm#LISP2_algorithm
https://github.com/munificent/lisp2-gc
*/
static void mark_value(W_runtime *rt, W_value *val) {
    w_uint i;
    if(val->type == WV_DSTR) {
        HeapObj *obj = REAL_ADDR(rt->ram, val->v.sp);
        if(obj->mark) return;
        assert(obj->type == HO_STRING);
        obj->mark = SENTINEL;
#if DEBUG_GC
        w_printf("Marked %04X (String)\n", val->v.sp);
#endif
    } else if(val->type == WV_ARR) {
        HeapArray *arr = REAL_ADDR(rt->ram, val->v.ap);
        if(arr->obj.mark) return;
        assert(arr->obj.type == HO_ARRAY);
        arr->obj.mark = SENTINEL;
#if DEBUG_GC
        w_printf("Marked %04X (Array)\n", val->v.ap);
#endif
        for(i = 0; i < arr->dim; i++) {
#if DEBUG_GC
            w_printf(" * Visiting array element [%d]:\n", i);
#endif
            mark_value(rt, &arr->elements[i]);
        }
    } else if(val->type == WV_CONS) {
        HeapCons *cons = REAL_ADDR(rt->ram, val->v.ap);
        assert(cons->obj.type == HO_CONS);
        cons->obj.mark = SENTINEL;
#if DEBUG_GC
        w_printf("Marked %04X (Cons)\n", val->v.ap);
#endif
        mark_value(rt, &cons->car);
        mark_value(rt, &cons->cdr);
    } else if(val->type == WV_DICT) {
        HeapDict *dic = REAL_ADDR(rt->ram, val->v.ap);
        if(dic->obj.mark) return;
        assert(dic->obj.type == HO_DICT);
        dic->obj.mark = SENTINEL;
#if DEBUG_GC
        w_printf("Marked %04X (Dict)\n", val->v.ap);
#endif
        mark_value(rt, &dic->buckets);
    }
}

static void update_pointer(W_runtime *rt, W_value *val) {
    if(isdptr(val)) {
        HeapObj *obj = REAL_ADDR(rt->ram, val->v.sp);
#if DEBUG_GC
        w_printf("Updating %04X => %04X\n", val->v.sp, obj->mark);
#endif
        val->v.sp = obj->mark;
    }
}

static unsigned int garbage_collect(W_runtime *rt) {
    w_ptr addr, bump, i, count, initial;
    HeapObj *obj, *dest;

    /* I rely on rt->heap to be non-zero so that
    0 values can be used for unreachable objects */
    assert(rt->heap);

    initial = rt->bump;
    count = 2 + rt->sp;

#if DEBUG_GC
    w_printf("Garbage collecting... (2 + %u = %u)\n", rt->sp, count);
    w_printf("Initial bump: %04X\n", rt->bump);

    /* Step 0: Mark all the reachable objects... */
    /*gc_debug_memory(rt);*/
    w_printf("Step 0...\n");

#endif
    for(i = 0; i < count; i++) {
#if DEBUG_GC
        w_printf("Variable %d:\n", i);
#endif
        mark_value(rt, &rt->variables[i]);
    }
    gc_debug_memory(rt);

    /* Step 1: Compute the forwarding pointer */
#if DEBUG_GC
    w_printf("Step 1...\n");
#endif
    addr = rt->heap;
    bump = rt->heap;
    while(addr < rt->bump) {
        obj = REAL_ADDR(rt->ram, addr);
        if(obj->mark) {
            obj->mark = bump;
            bump += obj->size;
#if DEBUG_GC
            w_printf("Computed: %04X => %04X (%d)\n", addr, obj->mark, obj->size);
#endif
        }
        addr += obj->size;
    }
    gc_debug_memory(rt);

    /* Step 2: Update the pointers */
#if DEBUG_GC
    w_printf("Step 2a...\n");
#endif
    for(i = 0; i < count; i++) {
#if DEBUG_GC
        w_printf("Variable %d:\n", i);
#endif
        update_pointer(rt, &rt->variables[i]);
    }
#if DEBUG_GC
    w_printf("Step 2b...\n");
#endif
    addr = rt->heap;
    while(addr < rt->bump) {
        obj = REAL_ADDR(rt->ram, addr);
        if(obj->mark) {
#if DEBUG_GC
            w_printf("@ %04X:\n", addr);
#endif
            if(obj->type == HO_ARRAY) {
                HeapArray *arr = (HeapArray *)obj;
                w_uint i;
                for(i = 0; i < arr->dim; i++) {
#if DEBUG_GC
                    w_printf(" * Visiting array element [%d]:\n", i);
#endif
                    update_pointer(rt, &arr->elements[i]);
                }
            } else if(obj->type == HO_DICT) {
                HeapDict *dic = (HeapDict *)obj;
                update_pointer(rt, &dic->buckets);
            } else if(obj->type == HO_CONS) {
                HeapCons *cons = (HeapCons *)obj;
                update_pointer(rt, &cons->car);
                update_pointer(rt, &cons->cdr);
            }
        }
        addr += obj->size;
    }

    /* Step 3: Move the objects */
#if DEBUG_GC
    w_printf("Step 3...\n");
#endif
    addr = rt->heap;
    while(addr < rt->bump) {
        w_uint size;
        obj = REAL_ADDR(rt->ram, addr);
        size = obj->size;
        assert(size > 0);
        if(obj->mark) {
#if DEBUG_GC
            w_printf("Moving: %04X => %04X\n", addr, obj->mark);
#endif
            assert(!(obj->mark & 0x1));
            dest = REAL_ADDR(rt->ram, obj->mark);

            obj->mark = 0;
            w_memmove(dest, obj, obj->size);
        }
        addr += size;
    }

    rt->bump = bump;

#if DEBUG_GC
    w_printf("New bump: %04X\n", rt->bump);
    gc_debug_memory(rt);
    w_printf("Garbage collecting done. %u bytes reclaimed\n", initial - rt->bump);
#endif
    return initial - rt->bump;
}

#define ALIGN(x)  (((x) + 1) & 0xFFFE)

#if STRESS_GC
#  define rt_alloc(R,T,S) _rt_alloc(R,T,S,__LINE__)
static w_ptr _rt_alloc(W_runtime *rt, HOType type, w_uint size, int line) {
#else
static w_ptr rt_alloc(W_runtime *rt, HOType type, w_uint size) {
#endif
    w_uint tsize = ALIGN(sizeof(struct HeapObj) + size);
    /* Of course, the above makes the assumption that rt->ram[] is aligned */
    HeapObj *obj;
    w_ptr addr;

#if STRESS_GC
    if((rt->bump + tsize > W_MAX_RAM) || ((rand() % 100) < STRESS_PERCENTAGE) ) {
        w_printf("*** Garbage collecting @ line %d\n", line);
#else
    if(rt->bump + tsize > W_MAX_RAM) {
#endif

#if DEBUG_GC
        {
            unsigned int bytes = garbage_collect(rt);
            w_printf("*** Garbage collected %u bytes\n", bytes);
            fflush(stdout);
        }
#else
        garbage_collect(rt);
#endif
        if(rt->bump + tsize > W_MAX_RAM)
            return w_error("insufficient runtime memory");
    }
    addr = rt->bump;
    rt->bump += tsize;
    obj = REAL_ADDR(rt->ram, addr);
    obj->type = type;
    obj->size = tsize;
    obj->mark = 0;
#if DEBUG_GC
    w_printf("%04X: %02X (%u) @%d\n", addr, obj->type, tsize, line);
#endif
    return addr;
}

static w_ptr dim(W_runtime *rt, w_uint capacity) {
    HeapArray *array;
    w_uint index;
#if FLEXIBLE_ARRAY
    w_ptr ap = rt_alloc(rt, HO_ARRAY, sizeof(HeapArray) + capacity * sizeof(W_value));
#else
    w_ptr ap = rt_alloc(rt, HO_ARRAY, sizeof(HeapArray) + (capacity - 1) * sizeof(W_value));
#endif
    if(!ap)
        return 0;
    array = REAL_ADDR(rt->ram, ap);
    array->dim = capacity;
    for(index = 0; index < capacity; index++) {
        W_value *var = &array->elements[index];
        var->type = WV_NUM;
        var->v.n = 0;
    }
    return ap;
}

W_value *w_dim(W_runtime *rt, unsigned int len) {
    w_ptr ptr;
    W_value *arr = w_push(rt);
    if(!arr) return NULL;
    ptr = dim(rt, len);
    if(!ptr) return NULL;
    arr->type = WV_ARR;
    arr->v.ap = ptr;
    return arr;
}

int w_array_len(W_runtime *rt, W_value *arrayv) {
    HeapArray *array;
    if(arrayv->type != WV_ARR) return 0;
    array = REAL_ADDR(rt->ram, arrayv->v.ap);
    return array->dim;
}

W_value *w_array_get(W_runtime *rt, W_value *arrayv, w_uint elem) {
    HeapArray *array;
    if(arrayv->type != WV_ARR) return 0;
    array = REAL_ADDR(rt->ram, arrayv->v.ap);
    if(elem > array->dim)
        return NULL;
    return &array->elements[elem];
}

int w_array_set(W_runtime *rt, w_uint elem) {
    HeapArray *array;
    W_value *arrayv, *val;
    assert(rt->sp > 1);
    val = &rt->stack[rt->sp-1];
    arrayv = &rt->stack[rt->sp-2];
    if(arrayv->type != WV_ARR)
        return 0;
    array = REAL_ADDR(rt->ram, arrayv->v.ap);
    if(elem > array->dim)
        return 0;
    array->elements[elem] = *val;
    rt->sp--;
    return 1;
}

static w_ptr dict(W_runtime *rt, w_uint icapacity) {
    HeapDict *dic;
    w_ptr ap, aap;
    W_value *var;
    if(icapacity < 8)
        icapacity = 8;
    ap = rt_alloc(rt, HO_DICT, sizeof(HeapDict));
    if(!ap)
        return 0;

    dic = REAL_ADDR(rt->ram, ap);
    dic->fill = 0;
    dic->buckets.type = WV_NUM;
    dic->buckets.v.n = 0;

    /* Store the empty dict on the stack, in case a GC
    happens in the `dim()` call */
    if(rt->sp == MAX_STACK)
        return w_error("stack overflow @%d", __LINE__);
    var = &rt->stack[rt->sp++];
    var->type = WV_DICT;
    var->v.ap = ap;

    aap = dim(rt, icapacity);
    if(!aap)
        return 0;

    /* In case a GC happened, get the dict from the stack */
    ap = var->v.ap;
    rt->sp--;
    dic = REAL_ADDR(rt->ram, ap);

    dic->buckets.type = WV_ARR;
    dic->buckets.v.ap = aap;

    return ap;
}

W_value *w_dict(W_runtime *rt, unsigned int icapacity) {
    w_ptr ptr;
    W_value *arr = w_push(rt);
    if(!arr) return NULL;
    ptr = dict(rt, icapacity);
    if(!ptr) return NULL;
    arr->type = WV_DICT;
    arr->v.ap = ptr;
    return arr;
}

/*
Caveat emptor: I didn't immediately find a suitable 16-bit hash function, so
I rolled my own, and I cannot vouch for its performance.
I found K here: https://www.eecs.umich.edu/courses/eecs380/ALG/niemann/s_has.htm
Apparently it is based on something Knuth said.
It is on my TODO list to find a proper one
 */
#define K 40503
static w_uint hash(const char* str) {
    w_uint H = 0;
    while(*str) {
        H += K * str[0];
        str++;
    }
    return H;
}

static W_value *find_hash_element(W_runtime *rt, HeapDict *dict, const char *key) {
    HeapArray *buckets;
    w_uint H;
    W_value *val;

    buckets = REAL_ADDR(rt->ram, dict->buckets.v.ap);

    H = hash(key);
    val = &buckets->elements[(H++) & (buckets->dim - 1)];
    while(val->type == WV_CONS) {
        HeapCons *cons = REAL_ADDR(rt->ram, val->v.ap);
        W_value *car = &cons->car;
        const char *ikey = w_as_string(rt, car);
        if(!w_strcmp(key, ikey))
            return val;
        val = &buckets->elements[(H++) & (buckets->dim - 1)];
    }
    return NULL;
}

static W_value *dict_get(W_runtime *rt, W_value *dictv, W_value *keyv) {
    const char *key;

    W_value *consv;
    HeapDict *dict;

    assert(dictv->type == WV_DICT);

    dict = REAL_ADDR(rt->ram, dictv->v.ap);
    assert(dict->buckets.type == WV_ARR); /* should've handled this already */

    key = w_as_string_cvrt(rt, keyv);
    consv = find_hash_element(rt, dict, key);
    if(consv) {
        HeapCons *cons = REAL_ADDR(rt->ram, consv->v.ap);
        return &cons->cdr;
    }
    return NULL;
}

static int rehash(W_runtime *rt, W_value *dictv) {
    w_uint i;
    HeapDict *dict = REAL_ADDR(rt->ram, dictv->v.ap);
    HeapArray *buckets = REAL_ADDR(rt->ram, dict->buckets.v.ap), *new_buckets;
    w_ptr new_buckets_ptr;

    if(buckets->dim >= MAX_DICT)
        return w_error("Dict capacity (%d) exceeded", MAX_DICT);

    new_buckets_ptr = dim(rt, buckets->dim * 2);
    if(!new_buckets_ptr)
        return 0;

    dict = REAL_ADDR(rt->ram, dictv->v.ap);
    buckets = REAL_ADDR(rt->ram, dict->buckets.v.ap);
    new_buckets = REAL_ADDR(rt->ram, new_buckets_ptr);

    /* printf("Rehashing: %d -> %d\n", buckets->dim, new_buckets->dim); */

    for(i = 0; i < buckets->dim; i++) {
        W_value *val = &buckets->elements[i];
        if(val->type == WV_CONS) {
            HeapCons *cons = REAL_ADDR(rt->ram, val->v.ap);
            W_value *car = &cons->car;
            const char *key = w_as_string(rt, car);
            w_uint H = hash(key);

            W_value *bucket = &new_buckets->elements[(H++) & (new_buckets->dim - 1)];
            while(bucket->type == WV_CONS) {
                bucket = &new_buckets->elements[(H++) & (new_buckets->dim - 1)];
            }
            bucket->type = WV_CONS;
            bucket->v.ap = val->v.ap;
            /*printf(" * '%s' to bucket %d\n", key, (H + new_buckets->dim - 1) & (new_buckets->dim - 1));*/
        }
    }

    dict->buckets.v.ap = new_buckets_ptr;
    return 1;
}

/* Assumes dictv, keyv and val are all on the stack.
If they're not then they could move around during garbage collections,
which complicates matters a lot. */
static HeapCons *dict_put_val(W_runtime *rt, W_value *dictv, W_value *keyv, W_value *val) {
    const char *key;
    W_value *consv;
    HeapDict *dict;
    HeapCons *cons;

    assert(dictv->type == WV_DICT);

    dict = REAL_ADDR(rt->ram, dictv->v.ap);
    assert(dict->buckets.type == WV_ARR); /* should've handled this already */

    key = w_as_string_cvrt(rt, keyv);
    consv = find_hash_element(rt, dict, key);

#if W_PRESERVE_RAM
    if(val->type == WV_CSTR) {
        const char *cstr = REAL_ADDR(rt->meta, val->v.sp);
        size_t len = w_strlen(cstr);
        w_ptr ptr = rt_alloc(rt, HO_STRING, len + 1);
        if(!ptr) return NULL;
        val->v.sp = ptr;
        val->type = WV_DSTR;
        w_strcpy(CHAR_PTR(val->v.sp), cstr);
    }
#endif

    if(consv) {
        /* replacing an existing value in the dict */
        cons = REAL_ADDR(rt->ram, consv->v.ap);
        cons->cdr = *val;
    } else {
        /* inserting a new value into the dict */
        HeapArray *buckets;
        w_uint H = hash(key);
        W_value *bucket;
        w_ptr cons_ptr;

        if(keyv->type != WV_DSTR) {
            size_t len = w_strlen(key);
            w_ptr ptr = rt_alloc(rt, HO_STRING, len + 1);
            if(!ptr) return NULL;
            keyv->v.sp = ptr;
            keyv->type = WV_DSTR;
            w_strcpy(CHAR_PTR(keyv->v.sp), key);
        }

        if(rt->sp == MAX_STACK) {
            w_error("stack overflow @%d", __LINE__);
            return NULL;
        }
        cons_ptr = rt_alloc(rt, HO_CONS, sizeof(HeapCons));
        consv = &rt->stack[rt->sp++];
        consv->type = WV_CONS;
        consv->v.ap = cons_ptr;
        if(!consv->v.ap)
            return NULL;

        dict = REAL_ADDR(rt->ram, dictv->v.ap);
        buckets = REAL_ADDR(rt->ram, dict->buckets.v.ap);
        if(dict->fill >= buckets->dim * 3 / 4) {
            if(!rehash(rt, dictv))
                return NULL;
            dict = REAL_ADDR(rt->ram, dictv->v.ap);
            buckets = REAL_ADDR(rt->ram, dict->buckets.v.ap);
        }

        cons = REAL_ADDR(rt->ram, consv->v.ap);

        cons->car = *keyv;
        cons->cdr = *val;

        bucket = &buckets->elements[(H++) & (buckets->dim - 1)];
        while(bucket->type == WV_CONS) {
            bucket = &buckets->elements[(H++) & (buckets->dim - 1)];
        }
        bucket->type = WV_CONS;
        bucket->v.ap = consv->v.ap;
        rt->sp--;
        dict->fill++;
    }
    return cons;
}

static int dict_put(W_runtime *rt, W_value *dictv, W_value *keyv, W_value *val) {
    return dict_put_val(rt, dictv, keyv, val) != NULL;
}

static W_value *dict_next(W_runtime *rt, HeapDict *dict, const char *key) {
    HeapArray *buckets;
    HeapCons *cons;
    w_uint H = 0;
    W_value *val, *car;
    const char *ikey;

    buckets = REAL_ADDR(rt->ram, dict->buckets.v.ap);

    if(key) {
        H = hash(key) & (buckets->dim - 1);
        val = &buckets->elements[H];
        cons = REAL_ADDR(rt->ram, val->v.ap);
        car = &cons->car;
        ikey = w_as_string(rt, car);
        while(w_strcmp(key, ikey)) {
            val = &buckets->elements[H];
            if(val->type != WV_CONS)
                return NULL;
            H = (H + 1) & (buckets->dim - 1);
            val = &buckets->elements[H];
            cons = REAL_ADDR(rt->ram, val->v.ap);
            car = &cons->car;
            ikey = w_as_string(rt, car);
        }
        if(++H >= buckets->dim)
            return NULL;
    }
    val = &buckets->elements[H];
    while(val->type != WV_CONS) {
        if(++H >= buckets->dim)
            return NULL;
        val = &buckets->elements[H];
    }
    cons = REAL_ADDR(rt->ram, val->v.ap);
    return &cons->car;
}

W_value *w_dict_get(W_runtime *rt, const char *key) {
    W_value *consv;
    HeapDict *dict;

    W_value *stack = rt->stack;
    if(stack[rt->sp-1].type != WV_DICT)
        return NULL;

    dict = REAL_ADDR(rt->ram, stack[rt->sp-1].v.ap);
    assert(dict->buckets.type == WV_ARR); /* should've handled this already */

    consv = find_hash_element(rt, dict, key);
    if(consv) {
        HeapCons *cons = REAL_ADDR(rt->ram, consv->v.ap);
        stack[rt->sp] = cons->cdr;
        return &stack[rt->sp++];
    } else {
        return w_push_string(rt, "");
    }
}

int w_dict_set(W_runtime *rt, const char *key) {
    W_value *stack = rt->stack;
    if(stack[rt->sp-2].type != WV_DICT)
        return 0;
    if(!w_push_string(rt, key))
        return 0;
    if(!dict_put(rt, &stack[rt->sp-3], &stack[rt->sp-1], &stack[rt->sp-2]))
        return 0;
    rt->sp -= 2;
    return 1;
}

static w_uint find_line_meta(const char *meta, w_ptr pc) {
    w_ptr a, last = pc+1;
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

int w_init_runtime(W_runtime *rt, W_bytecode *bc) {
    const W_bytecode_header *hdr;
    w_ptr ptr;

    /* It is rather important that these are all the same size: */
    assert(sizeof(w_uint) == sizeof(w_int) && sizeof(w_uint)  == sizeof(w_ptr));

    if(!bc || !rt)
        return w_error("w_init_runtime: bad arguments");
    rt->bc = bc;
    rt->pc = 0;
    rt->fp = 0;
    rt->bp = 0;
    rt->state = W_STATE_OK;
    rt->max_cycles = 0;

    hdr = REAL_ADDR(bc->rom, 0);
    rt->code = REAL_ADDR(bc->rom, hdr->code_offset);
    rt->meta = REAL_ADDR(bc->rom, hdr->meta_offset);

    rt->ncode = hdr->code_size;

    w_memset(rt->ram, 0, W_MAX_RAM);

    /* Bear in mind that the GC relies on the stack being just behind the variables */
    rt->variables = REAL_ADDR(rt->ram, 0);

    /* rt->variables[0] is where return values are kept */
    rt->globals = &rt->variables[1];
    rt->stack = &rt->variables[2];

    rt->heap = ALIGN((2 + MAX_STACK) * sizeof(struct W_value));
    rt->bump = rt->heap;

    ptr = dict(rt, 8);
    rt->globals->type = WV_DICT;
    rt->globals->v.ap = ptr;

    return 1;
}

const unsigned char *w_get_ram(W_runtime *rt, w_ptr *size) {
    assert(rt);
    if(size) *size = rt->bump;
    return rt->ram;
}

void w_set_ram(W_runtime *rt, const unsigned char *ram, w_ptr size) {
    assert(rt && size <= W_MAX_RAM);
    w_memcpy(rt->ram, ram, size);
    rt->bump = size;
}

int w_value_cmp(W_runtime *rt, W_value *p, W_value *q) {
    if(p->type == WV_NUM) {
        w_int b = w_as_number(rt, q);
        w_int a = w_as_number(rt, p);
        return a - b;
    } else {
        const char *a, *b;
        b = w_as_string_cvrt(rt, q);
        a = w_as_string_cvrt(rt, p);
        return w_strcmp(a,b);
    }
}

static int str_cat(W_runtime *rt, W_value *p, W_value *q, W_value *out) {
    const char *a, *b;
    char *c;
    size_t alen, blen, len;
    /* Note to self: If p and q are WV_DSTRs then they are
    copied to the respective buffers. It is not ideal, but
    it ensures that `a` and `b` are not scrambled were a
    garbage collection to occur in the rt_alloc() below. */
    b = w_as_string_cvrt(rt, q);
    a = w_as_string_cvrt(rt, p);

    alen = w_strlen(a);
    blen = w_strlen(b);
    len = alen + blen;

    out->v.sp = rt_alloc(rt, HO_STRING, len + 1);
    if(!out->v.sp) return 0;
    out->type = WV_DSTR;
    c = CHAR_PTR(out->v.sp);
    w_memcpy(c, a, alen);
    w_memcpy(c + alen, b, blen);
    c[len] = '\0';
    return 1;
}

static int valid_operand(W_value *v) {
    return !(v->type == WV_ARR || v->type == WV_CONS || v->type == WV_DICT);
}

static w_op_t decode(unsigned char *code, w_ptr *pc, w_int *operand) {
    w_op_t opcode = *((w_op_t *)(code + *pc));
    w_op_t op = opcode & 0x3F;
    *pc += sizeof(w_op_t);
    if((opcode & 0xC0) == BYTE_OPERAND) {
        *operand = (opcode >> 8) & 0xFF;
#if WTS_32BIT
    } else if((opcode & 0xC0) == SHORT_OPERAND) {
        *operand = *((w_word *)(code + *pc));
        *pc += sizeof(w_word);
#endif
    } else if((opcode & 0xC0) == WIDE_OPERAND) {
        *operand = *((w_uint *)(code + *pc));
        *pc += sizeof(*operand);
    }
    return op;
}

static int run(W_runtime *rt, w_ptr pc) {
    w_uint opcode, index, ctr = 0;
    W_value *var, *stack = rt->stack;
    HeapArray *array;
    w_int operand = 0, tmp;

    unsigned char *code = rt->code;

    assert(rt->ncode > 0);

    while(rt->state == W_STATE_OK && pc < rt->ncode) {
        opcode = decode(code, &pc, &operand);

        rt->pc = pc;
        ctr++;

        /* Stack overflows are runtime errors because they can happen with too
        complex programs, while stack underflows are assertions because they
        indicate something didn't compile correctly. */

        switch(opcode) {
            case I_NOP : break;
            case I_END : rt->state = W_STATE_HALTED; break;

            case I_PUSHN  :
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                stack[rt->sp].type = WV_NUM;
                stack[rt->sp].v.n = operand;
                rt->sp++;
                break;

            case I_PUSHS : {
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                stack[rt->sp].type = WV_CSTR;
                stack[rt->sp].v.sp = operand + sizeof(struct W_string_head);
                rt->sp++;
            } break;

            case I_PUSHG :
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                if(!operand) {
                    var = &rt->variables[0];
                    stack[rt->sp].type = var->type;
                    stack[rt->sp].v = var->v;
                } else {
                    const char *key = REAL_ADDR(rt->meta, operand + sizeof(struct W_string_head));
                    W_value *dictv = rt->globals, *consv;

                    HeapDict *dict = REAL_ADDR(rt->ram, dictv->v.ap);

                    consv = find_hash_element(rt, dict, key);
                    if(consv) {
                        HeapCons *cons = REAL_ADDR(rt->ram, consv->v.ap);
                        var = &cons->cdr;
                        stack[rt->sp].type = var->type;
                        stack[rt->sp].v = var->v;
                    } else {
                        char *out;
                        var = &stack[rt->sp];
                        var->type = WV_DSTR;
                        var->v.sp = rt_alloc(rt, HO_STRING, 1);
                        if(!var->v.sp)
                            return 0;
                        out = REAL_ADDR(rt->ram, var->v.sp + sizeof(struct HeapObj));
                        out[0] = '\0';
                    }
                }
                rt->sp++;
                break;

            case I_POPG :
                assert(rt->sp > 0);

                if(!operand) {
                    rt->sp--;
                    var = &rt->variables[0];
                    var->type = stack[rt->sp].type;
                    var->v = stack[rt->sp].v;
                } else {
                    if(rt->sp == MAX_STACK)
                        return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                    stack[rt->sp].type = WV_CSTR;
                    stack[rt->sp].v.sp = operand + sizeof(struct W_string_head);
                    rt->sp++;
                    if(!dict_put(rt, rt->globals, &stack[rt->sp-1], &stack[rt->sp-2]))
                        return 0;
                    rt->sp -= 2;
                }

                break;

            case I_PUSHB :
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                var = &rt->stack[rt->bp + operand];
                stack[rt->sp].type = var->type;
                stack[rt->sp].v = var->v;
                rt->sp++;
                break;

            case I_POPB :
                assert(rt->sp > 0);
                rt->sp--;
                var = &rt->stack[rt->bp + operand];
                var->type = stack[rt->sp].type;
                var->v = stack[rt->sp].v;
                break;

            case I_PUSHL :
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                var = &rt->stack[rt->fp + operand];
                stack[rt->sp].type = var->type;
                stack[rt->sp].v = var->v;
                rt->sp++;
                break;

            case I_POPL :
                assert(rt->sp > 0);
                rt->sp--;
                var = &rt->stack[rt->fp + operand];
                var->type = stack[rt->sp].type;
                var->v = stack[rt->sp].v;
                break;

            case I_JMP  :
                pc = operand;
                break;

            case I_JZ :
                assert(rt->sp > 0);
                rt->sp--;
                if(!w_as_number(rt, &stack[rt->sp]))
                    pc = operand;
                break;

            case I_JNZ :
                assert(rt->sp > 0);
                rt->sp--;
                if(w_as_number(rt, &stack[rt->sp]))
                    pc = operand;
                break;

            case I_SAVEBP:
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                stack[rt->sp].type = WV_PTR;
                stack[rt->sp].v.p = rt->bp;
                rt->bp = rt->sp - operand;
                rt->sp++;
                break;

            case I_ENTER: {
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                stack[rt->sp].type = WV_PTR;
                stack[rt->sp].v.p = rt->fp;
                rt->sp++;
                rt->fp = rt->sp;
#if 0
                rt->sp += operand;
#else
                /* Zero out all the local variables */
                for(tmp = 0; tmp < operand; tmp++, rt->sp++) {
                    stack[rt->sp].type = WV_NUM;
                    stack[rt->sp].v.n = 0;
                }
#endif
                } break;

            case I_CALL  :
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                stack[rt->sp].type = WV_PTR;
                stack[rt->sp].v.p = pc;
                rt->sp++;
                pc = operand;
                break;

            case I_RET :
                rt->sp = rt->fp - 1;
                assert(stack[rt->sp].type == WV_PTR);
                rt->fp = stack[rt->sp].v.p;
                assert(stack[rt->sp-1].type == WV_PTR);
                pc = stack[--rt->sp].v.p;
                assert(stack[rt->sp-1].type == WV_PTR);
                tmp = stack[--rt->sp].v.p;
                rt->sp = rt->bp;
                rt->bp = tmp;
                break;

            case I_CALLX  : {
                w_uint argc;
                W_value *argv;
                W_function function;

                tmp = rt->sp-1;
                argc = rt->sp - rt->bp - 1;
                argv = &stack[rt->bp];

                assert((w_uint)operand < num_functions);
                function = functions[operand].fun;

                /* Return 0 by default */
                w_return_number(rt, 0);

                if(!function(rt, argc, argv)) return 0;

                assert(stack[tmp].type == WV_PTR);
                tmp = stack[tmp].v.p;
                rt->sp = rt->bp;
                rt->bp = tmp;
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
                assert(rt->sp >= 2);

                if(!valid_operand(&stack[rt->sp - 1]) || !valid_operand(&stack[rt->sp - 2]))
                    return w_error("%u: Invalid operand for arithmetic", find_line(rt, pc));

                b = w_as_number(rt, &stack[--rt->sp]);
                a = w_as_number(rt, &stack[--rt->sp]);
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
                    default: c = 0; break;
                }
                stack[rt->sp].type = WV_NUM;
                stack[rt->sp].v.n = c;
                rt->sp++;
            } break;
            case I_NOT :
            {
                w_int a;
                assert(rt->sp >= 1);
                var = &stack[rt->sp - 1];

                if(!valid_operand(&stack[rt->sp - 1]))
                    return w_error("%u: Invalid operand for 'not'", find_line(rt, pc));

                a = !w_as_number(rt, var);
                var->type = WV_NUM;
                var->v.n = a;
            } break;
            case I_CAT :
            {
                if(!valid_operand(&stack[rt->sp - 1]) || !valid_operand(&stack[rt->sp - 2]))
                    return w_error("%u: Invalid operand for concatenation", find_line(rt, pc));
                if(!str_cat(rt, &stack[rt->sp - 2], &stack[rt->sp - 1], &stack[rt->sp - 2]))
                    return 0;
                rt->sp--; /* popped 2 then pushed 1 */
            } break;

            case I_CMPEQ :
            case I_CMPLT :
            case I_CMPLE :
            {
                w_int c;
                assert(rt->sp >= 2);

                if(!valid_operand(&stack[rt->sp - 1]) || !valid_operand(&stack[rt->sp - 2]))
                    return w_error("%u: Invalid operand for comparison", find_line(rt, pc));
                c = w_value_cmp(rt, &stack[rt->sp - 2], &stack[rt->sp - 1]);
                rt->sp -= 2;
                switch(opcode) {
                    case I_CMPEQ : c = c == 0; break;
                    case I_CMPLT : c = c < 0; break;
                    case I_CMPLE : c = c <= 0; break;
                }
                stack[rt->sp].type = WV_NUM;
                stack[rt->sp].v.n = c;
                rt->sp++;
            } break;

            case I_DIM : {
                w_ptr ptr;
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                ptr = dim(rt, operand);
                if(!ptr)
                    return w_error("%u: insufficient memory @%d", find_line(rt, pc), __LINE__);
                var = &stack[rt->sp++];
                var->type = WV_ARR;
                var->v.ap = ptr;
            } break;
            case I_DICT: {
                w_ptr ptr;
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                ptr = dict(rt, operand);
                if(!ptr)
                    return w_error("%u: insufficient memory @%d", find_line(rt, pc), __LINE__);
                var = &stack[rt->sp++];
                var->type = WV_DICT;
                var->v.ap = ptr;
            } break;
            case I_ASET : {
                W_value *val;
                assert(rt->sp >= 3);
                var = &stack[rt->sp-3];
                if(var->type == WV_ARR) {
                    array = REAL_ADDR(rt->ram, var->v.ap);
                    index = w_as_number(rt, &stack[rt->sp-2]);
                    if(index <= 0 || index > array->dim)
                        return w_error("%u: array index out of bounds", find_line(rt, pc));
                    var = &array->elements[index - 1];
                    val = &stack[rt->sp-1];
#if W_PRESERVE_RAM
                    if(val->type == WV_CSTR) {
                        const char *cstr = REAL_ADDR(rt->meta, val->v.sp);
                        size_t len = w_strlen(cstr);
                        w_ptr ptr = rt_alloc(rt, HO_STRING, len + 1);
                        if(!ptr) return 0;
                        val->v.sp = ptr;
                        val->type = WV_DSTR;
                        w_strcpy(CHAR_PTR(val->v.sp), cstr);
                    }
#endif
                    var->type = val->type;
                    var->v = val->v;
                    rt->sp -= 3;
                } else if(var->type == WV_DICT) {
                    if(!dict_put(rt, var, &stack[rt->sp-2], &stack[rt->sp-1]))
                        return 0;
                    rt->sp -= 3;
                } else
                    return w_error("%u: not an array/dictionary in assignment", find_line(rt, pc));
            } break;
            case I_AGET : {
                assert(rt->sp >= 2);
                var = &stack[rt->sp-2];
                if(var->type == WV_ARR) {
                    array = REAL_ADDR(rt->ram, var->v.ap);
                    index = w_as_number(rt, &stack[rt->sp-1]);
                    if(index <= 0 || index > array->dim)
                        return w_error("%u: array index out of bounds", find_line(rt, pc));
                    var = &array->elements[index - 1];
                    rt->sp -= 2;
                    stack[rt->sp] = *var;
                    rt->sp++;
                } else if(var->type == WV_DICT) {
                    var = dict_get(rt, var, &stack[rt->sp-1]);
                    if(!var) {
                        /* TODO: I might prefer it if it returns "", but haven't decided */
                        return w_error("%u: key not found in dict", find_line(rt, pc));
                    } else {
                        rt->sp -= 2;
                        stack[rt->sp] = *var;
                        rt->sp++;
                    }
                } else
                    return w_error("%u: not an array/dictionary in expression", find_line(rt, pc));
            } break;
            case I_DUP: {
                if(rt->sp == MAX_STACK)
                    return w_error("%u: stack overflow @%d", find_line(rt, pc), __LINE__);
                stack[rt->sp] = stack[rt->sp-1];
                rt->sp++;
                /*printf("DUP @ %04X: Stack @ %u\n", pc-2, rt->sp);*/
            } break;
            case I_CLR: {
                if(rt->sp == 0)
                    return w_error("%u: stack underflow @%d", find_line(rt, pc), __LINE__);
                rt->sp--;
                /*printf("CLR @ %04X: Stack @ %u\n", pc-2, rt->sp);*/
            } break;
            case I_FIRST:
                assert(rt->sp >= 1);
                var = &stack[rt->sp-1];
                if(var->type == WV_ARR) {
                    var->type = WV_NUM;
                    var->v.n = 1;
                } else if(var->type == WV_DICT) {
                    HeapDict *dict = REAL_ADDR(rt->ram, var->v.ap);
                    *var = *dict_next(rt, dict, NULL);
                } else
                    return w_error("%u: not an array/dictionary in loop", find_line(rt, pc));
                break;
            case I_NEXT:
                /* Pops an array/dict and the current index/key from the stack.
                If it was the last key/index, it jumps to the operand, else
                it pushes the next key/index onto the stack */
                assert(rt->sp >= 2);
                var = &stack[rt->sp-2];
                if(var->type == WV_ARR) {
                    array = REAL_ADDR(rt->ram, var->v.ap);
                    index = w_as_number(rt, &stack[rt->sp-1]);
                    rt->sp -= 2;
                    if(index >= array->dim) {
                        pc = operand;
                    } else {
                        stack[rt->sp].type = WV_NUM;
                        stack[rt->sp].v.n = index + 1;
                        rt->sp++;
                    }
                } else if(var->type == WV_DICT) {
                    HeapDict *dict = REAL_ADDR(rt->ram, var->v.ap);
                    const char *key = w_as_string(rt, &stack[rt->sp-1]);
                    W_value *val = dict_next(rt, dict, key);
                    rt->sp -= 2;
                    if(!val) {
                        pc = operand;
                    } else {
                        stack[rt->sp++] = *val;
                    }
                } else
                    return w_error("%u: not an array/dictionary in loop", find_line(rt, pc));
                break;

            default:
                return w_error("%u: unknown instruction %02X", find_line(rt, pc), opcode);
        }
        if(rt->max_cycles > 0 && ctr >= rt->max_cycles) {
            w_error("Yielding interpreter after %d cycles", ctr);
            rt->state = W_STATE_PREEMPT;
        }
    }

    return 1;
}

int w_execute(W_runtime *rt) {
    int rv;
    if(rt->state == W_STATE_HALTED)
        return 0;

    if(w_yielded(rt))
        return w_resume(rt);

    rt->sp = 0;
    rv = run(rt, 0);
#ifndef NDEBUG
    if(rv != 0 && !w_yielded(rt)) {
        /* Make sure the stack is where it started */
        assert(rt->sp == 0);
    }
#endif
    return rv;
}

int w_yield(W_runtime *rt) {
    rt->state = W_STATE_YIELDED;
    return 1;
}

int w_yielded(W_runtime *rt) {
    return rt->state == W_STATE_YIELDED || rt->state == W_STATE_PREEMPT;
}

int w_resume(W_runtime *rt) {
    if(!w_yielded(rt)) return 0;
    rt->state = W_STATE_OK;
    return run(rt, rt->pc);
}

int w_start_call(W_runtime *rt, const char *sub, W_caller *caller) {
    w_ptr a;
    W_meta_header *metahdr = (W_meta_header *)rt->meta;

    assert(rt->ncode > 0 && *((w_op_t*)&rt->code[rt->ncode-sizeof(w_op_t)]) == I_END);

    if(w_yielded(rt)) {
        w_error("w_start_call: interpreter is yielded");
        return 0;
    }
    /* caveat: rt->state might be W_STATE_HALTED because of an earlier error,
    but I'm going to assume that the error's been handled properly */
    rt->state = W_STATE_OK;

    caller->is_bif = 0;
    caller->dest = SENTINEL;
    a = metahdr->procs;
    while(a) {
        W_proc *proc = REAL_ADDR(rt->meta, a);
        char *vname = (char *)REAL_ADDR(rt->meta, proc->name) + sizeof(struct W_string_head);
        if(!w_stricmp(vname, sub)) {
            caller->dest = proc->dest;
            break;
        }
        a = proc->next;
    }

    if(caller->dest == SENTINEL) {
        w_uint i;
        for(i = 0; i < num_functions; i++) {
            if(!w_stricmp(sub, functions[i].name)) {
                caller->is_bif = 1;
                caller->dest = i;
                break;
            }
        }
        if(caller->dest == SENTINEL)
            return -1; /* not found */
    }

    caller->savbp = rt->bp;
    caller->savfp = rt->fp;
    caller->savsp = rt->sp;
    caller->savpc = rt->pc;

    return 1;
}

void w_call_restore(W_runtime *rt, W_caller *caller) {
    rt->pc = caller->savpc;
    rt->fp = caller->savfp;
    rt->bp = caller->savbp;
    rt->sp = caller->savsp;
}

int w_do_call(W_runtime *rt, W_caller *caller) {
    int rv = 0, nargs = 0;
    enum W_rt_state save_state = rt->state;

    nargs = rt->sp - caller->savsp;

    if(rt->sp >= MAX_STACK - 1){
        w_error("w_do_call: stack overflow @%d", __LINE__);
        goto cleanup;
    }
    if(w_yielded(rt)) {
        w_error("w_do_call: interpreter is yielded");
        goto cleanup;
    }

    /* I_SAVEBP */
    rt->stack[rt->sp].type = WV_PTR;
    rt->stack[rt->sp].v.p = rt->bp;
    rt->bp = rt->sp - nargs;
    rt->sp++;

    if(caller->is_bif) {
        /* I_CALLX */
        w_uint argc;
        W_value *argv;
        W_function function;

        argc = rt->sp - rt->bp - 1;
        argv = &rt->stack[rt->bp];

        assert(caller->dest < num_functions);
        function = functions[caller->dest].fun;

        w_return_number(rt, 0);

        rv = function(rt, argc, argv);

    } else {
    /* I_CALL
    At the end of the program there is an I_END instruction,
    so push that as the return address */
    rt->stack[rt->sp].type = WV_PTR;
    rt->stack[rt->sp].v.p = rt->ncode - 2;
    rt->sp++;

    rv = run(rt, caller->dest);
    }

    rt->state = save_state;

cleanup:
    w_call_restore(rt, caller);

    return rv;
}

W_value *w_push(W_runtime *rt) {
    W_value *var;
    if(rt->sp == MAX_STACK) {
        /* FIXME: Remove this error string. Caller should handle it */
        w_error("w_push: stack overflow @%d", __LINE__);
        return NULL;
    }
    var = &rt->stack[rt->sp++];
    var->type = WV_NUM;
    var->v.n = 0;
    return var;
}

W_value *w_push_string(W_runtime *rt, const char *str) {
    unsigned int len = w_strlen(str);
    W_value *var = w_push(rt);
    if(!var)
        return NULL;
    var->v.sp = rt_alloc(rt, HO_STRING, len + 1);
    if(!var->v.sp)
        return NULL;
    w_memcpy(CHAR_PTR(var->v.sp), str, len + 1);
    var->type = WV_DSTR;
    return var;
}

W_value *w_push_number(W_runtime *rt, w_int num) {
    W_value *var = w_push(rt);
    if(!var)
        return NULL;
    assert(var->type == WV_NUM);
    var->v.n = num;
    return var;
}

W_value *w_pop(W_runtime *rt) {
    W_value *var;
    if(rt->sp == 0)
        return NULL;

    var = &rt->stack[--rt->sp];
    /* It returns the value popped, but you shouldn't do anything
     * too complicated with it because it might get removed by the GC */
    return var;
}

int w_call(W_runtime *rt, const char *sub, const char *argspec, ...) {
    W_caller caller;
    va_list ap;

    int rv = w_start_call(rt, sub, &caller), ready = 1;

    if(rv != 1)
        return rv;

    va_start(ap, argspec);
    for(; argspec[0] && ready; argspec++) {
        W_value *var;
        if(w_isspace(argspec[0])) continue;

        var = w_push(rt);
        if(!var) {
            ready = 0;
            break;
        }

        if(argspec[0] == 'i') {
            var->type = WV_NUM;
            var->v.n = va_arg(ap, int);
        } else if(argspec[0] == 's') {
            char *out;
            const char *s = va_arg(ap, const char *);
            size_t len = w_strlen(s);
            var->v.sp = rt_alloc(rt, HO_STRING, len + 1);
            if(!var->v.sp) {
                ready = 0;
                break;
            }
            var->type = WV_DSTR;
            out = REAL_ADDR(rt->ram, var->v.sp + sizeof(struct HeapObj));
            w_memcpy(out, s, len);
            out[len] = '\0';
        }
    }
    va_end(ap);

    if(!ready) {
        w_call_restore(rt, &caller);
        return 0;
    }

    return w_do_call(rt, &caller);
}

int w_calla(W_runtime *rt, const char *sub, int argc, W_value *argv) {
    W_caller caller;
    int i, rv;

    rv = w_start_call(rt, sub, &caller);
    if(rv != 1)
        return rv;

    for(i = 0; i < argc; i++) {
        W_value *var = w_push(rt);
        if(!var)
            return 0;
        *var = argv[i];
    }

    return w_do_call(rt, &caller);
}

void w_details() {
    w_printf("Compiled .....................: %s %s\n", __DATE__, __TIME__);
    w_printf("Bytecode version .............: %d\n", FILE_VERSION);
    /* Caveat: not all the functions are neccessarily loaded yet: */
    w_printf("Bytecode checksum ............: 0x%04X *\n", get_checksum());
    w_printf("Reentrant? ...................: %s\n", W_REENTRANT ? "yes": "no");
    w_printf("W_MAX_CODE ...................: %d\n", W_MAX_CODE);
    w_printf("W_MAX_CONST ..................: %d\n", W_MAX_CONST);
    w_printf("W_MAX_RAM ....................: %d\n", W_MAX_RAM);
    w_printf("MAX_STACK ....................: %d\n", MAX_STACK);
    w_printf("MAX_FUNCTIONS ................: %d\n", MAX_FUNCTIONS);
    w_printf("MAX_DICT .....................: %d\n", MAX_DICT);
    w_printf("MAX_LOCALS ...................: %d\n", MAX_LOCALS);
    w_printf("MAX_CASES ....................: %d\n", MAX_CASES);
    w_printf("MAX_B_AND_CS .................: %d\n", MAX_B_AND_CS);
    w_printf("LOCAL_NAME_LEN ...............: %d\n", LOCAL_NAME_LEN);
    w_printf("sizeof(w_ptr) ................: %d\n", sizeof(w_ptr));
    w_printf("sizeof(w_uint) ...............: %d\n", sizeof(w_uint));
    w_printf("sizeof(w_int) ................: %d\n", sizeof(w_int));
    w_printf("sizeof(W_value) ..............: %d\n", sizeof(W_value));
    w_printf("sizeof(HeapObj) ..............: %d\n", sizeof(HeapObj));
    w_printf("sizeof(HeapArray) ............: %d\n", sizeof(HeapArray));
    w_printf("sizeof(HeapCons) .............: %d\n", sizeof(HeapCons));
    w_printf("sizeof(HeapDict) .............: %d\n", sizeof(HeapDict));
    w_printf("sizeof(struct io_header) .....: %d\n", sizeof(struct io_header));
}

static void show_value(W_runtime *rt, W_value *val) {
    w_uint i;
    if(val->type == WV_NUM) {
        w_printf("%d", w_as_number(rt, val));
    } else if(val->type == WV_DSTR || val->type == WV_CSTR) {
        w_print_fun("\"");
        out_string(w_as_string(rt, val));
        w_print_fun("\"");
    } else if(val->type == WV_ARR) {
        HeapArray *array = REAL_ADDR(rt->ram, val->v.ap);
        w_print_fun("[");
        for(i = 0; i < array->dim; i++) {
            show_value(rt, &array->elements[i]);
            w_print_fun(", ");
        }
        w_print_fun("]");
    } else if(val->type == WV_DICT) {
        HeapDict *dic = REAL_ADDR(rt->ram, val->v.ap);
        HeapArray *array = REAL_ADDR(rt->ram, dic->buckets.v.ap);
        w_print_fun("{");
        for(i = 0; i < array->dim; i++) {
            val = &array->elements[i];
            if(val->type == WV_CONS) {
                HeapCons *cons = REAL_ADDR(rt->ram, val->v.ap);
                show_value(rt, &cons->car);
                w_print_fun(": ");
                show_value(rt, &cons->cdr);
                w_print_fun(", ");
            }
        }
        w_print_fun("}");
    }
}

int w_show_variables(W_runtime *rt) {
    w_uint i;
    W_value *val = rt->globals;
    HeapDict *dic = REAL_ADDR(rt->ram, val->v.ap);
    HeapArray *array = REAL_ADDR(rt->ram, dic->buckets.v.ap);
    for(i = 0; i < array->dim; i++) {
        val = &array->elements[i];
        if(val->type == WV_CONS) {
            HeapCons *cons = REAL_ADDR(rt->ram, val->v.ap);
            show_value(rt, &cons->car);
            w_print_fun(" = ");
            show_value(rt, &cons->cdr);
            w_print_fun("\n");
        }
    }
    w_print_fun("\n");
    return 1;
}

int w_set_variable(W_runtime *rt, const char *name) {
    char *buf;
    unsigned int len = w_strlen(name);
    rt->stack[rt->sp].type = WV_DSTR;
    rt->stack[rt->sp].v.sp = rt_alloc(rt, HO_STRING, len + 1);
    if(!rt->stack[rt->sp].v.sp)
        return 0;
    buf = CHAR_PTR(rt->stack[rt->sp].v.sp);
    while(*name)
        *buf++ = w_toupper(*name++);
    *buf = '\0';
    rt->sp++;

    if(!dict_put(rt, rt->globals, &rt->stack[rt->sp-1], &rt->stack[rt->sp-2]))
        return 0;
    rt->sp -= 2;
    return 1;
}

int w_set_variable_stringl(W_runtime *rt, const char *name, const char *str, unsigned int len) {
    char *buf;
    if(rt->sp >= MAX_STACK - 1)
        return 0;

    rt->stack[rt->sp].type = WV_DSTR;
    rt->stack[rt->sp].v.sp = rt_alloc(rt, HO_STRING, len + 1);
    if(!rt->stack[rt->sp].v.sp)
        return 0;
    buf = CHAR_PTR(rt->stack[rt->sp].v.sp);
    w_memcpy(buf, str, len + 1);
    rt->sp++;

    return w_set_variable(rt, name);
}

int w_set_variable_string(W_runtime *rt, const char *name, const char *str) {
    return w_set_variable_stringl(rt, name, str, w_strlen(str));
}

int w_set_variable_number(W_runtime *rt, const char *name, w_int num) {
    if(rt->sp >= MAX_STACK - 1)
        return 0;
    rt->stack[rt->sp].type = WV_NUM;
    rt->stack[rt->sp].v.n = num;
    rt->sp++;
    return w_set_variable(rt, name);
}

W_value *w_get_variable(W_runtime *rt, const char *name) {
    /* TODO: Maybe impose a stricter limit on identifier lengths */
    char NAME[W_STR_SIZE+1];

    unsigned int i;
    HeapCons *cons;
    W_value *dictv = rt->globals, *consv, *var;
    HeapDict *dict = REAL_ADDR(rt->ram, dictv->v.ap);

    for(i = 0; name[i]; i++) {
        if(i > W_STR_SIZE) {
            w_error("name too long: `%s`", name);
            return NULL;
        }
        NAME[i] = w_toupper(name[i]);
    }
    NAME[i] = '\0';

    consv = find_hash_element(rt, dict, NAME);
    if(consv) {
        cons = REAL_ADDR(rt->ram, consv->v.ap);
        var = &cons->cdr;
        rt->stack[rt->sp].type = var->type;
        rt->stack[rt->sp].v = var->v;
    } else {
        char *out;
        var = &rt->stack[rt->sp];
        var->type = WV_DSTR;
        var->v.sp = rt_alloc(rt, HO_STRING, 1);
        if(!var->v.sp)
            return 0;
        out = REAL_ADDR(rt->ram, var->v.sp + sizeof(struct HeapObj));
        out[0] = '\0';
    }
    return &rt->stack[rt->sp++];
}

const char *w_get_variable_string(W_runtime *rt, const char *name) {
    const char *val;
    W_value *var = w_get_variable(rt, name);
    assert(var != NULL);
    val = w_as_string_cvrt(rt, var);
    rt->sp--;
    return val;
}

w_int w_get_variable_number(W_runtime *rt, const char *name) {
    w_int num;
    const W_value *var = w_get_variable(rt, name);
    assert(var != NULL);
    num = w_as_number(rt, var);
    rt->sp--;
    return num;
}

int w_is_string(W_value *val) {
    return val->type == WV_DSTR || val->type == WV_CSTR;
}

const char *w_as_string(W_runtime *rt, const W_value *val) {
    if(val->type == WV_DSTR) {
        return CHAR_PTR(val->v.sp);
    } else if(val->type == WV_CSTR) {
        return REAL_ADDR(rt->meta, val->v.sp);
    } else {
        return "";
    }
}

const char *w_as_string_cvrt(W_runtime *rt, W_value *val) {
    switch(val->type) {
    case WV_NUM: {
        char *buffer;
        w_ptr ptr = rt_alloc(rt, HO_STRING, 32);
        if(!ptr)
            return NULL;
        buffer = CHAR_PTR(ptr);
        w_itoa(val->v.n, buffer, 32);
        val->v.sp = ptr;
        val->type = WV_DSTR;
        return buffer;
        }
    case WV_CSTR:
        return REAL_ADDR(rt->meta, val->v.sp);
    case WV_DSTR:
        return CHAR_PTR(val->v.sp);
    default:
        /* array/dict... */
        return "";
    }
}

/*
const char *w_string_value(W_runtime *rt, const W_value *val, char *buffer, unsigned int buf_size) {
    switch(val->type) {
    case WV_NUM:
        w_itoa(val->v.n, buffer, buf_size);
        return buffer;
    case WV_CSTR:
        return REAL_ADDR(rt->meta, val->v.sp);
    case WV_DSTR:
        return CHAR_PTR(val->v.sp);
    default:
        return "";
    }
}*/

int w_is_number(W_value *val) {
    return val->type == WV_NUM;
}

w_int w_as_number(W_runtime *rt, const W_value *val) {
    if(val->type == WV_DSTR) {
        return w_atoi(CHAR_PTR(val->v.sp));
    } else if(val->type == WV_CSTR) {
        return w_atoi(REAL_ADDR(rt->meta, val->v.sp));
    } else if(val->type == WV_ARR) {
        return 0;
    }
    assert(val->type == WV_NUM);
    return val->v.n;
}

int w_is_array(W_value *val) {
    return val->type == WV_ARR;
}

int w_is_dict(W_value *val) {
    return val->type == WV_DICT;
}

W_value *w_get_return(W_runtime *rt) {
    return &rt->variables[0];
}

int w_return_val(W_runtime *rt, const W_value *val) {
    assert(val != NULL);
    rt->variables[0] = *val;
    return 1;
}

int w_return_number(W_runtime *rt, w_int num) {
    rt->variables[0].type = WV_NUM;
    rt->variables[0].v.n = num;
    return 1;
}

char *w_return_alloc(W_runtime *rt, unsigned int len) {
    char *s;
    rt->variables[0].v.sp = rt_alloc(rt, HO_STRING, len + 1);
    if(!rt->variables[0].v.sp)
        return NULL;
    rt->variables[0].type = WV_DSTR;
    s = REAL_ADDR(rt->ram, rt->variables[0].v.sp + sizeof(struct HeapObj));
    s[len] = '\0';
    return s;
}

int w_return_stringl(W_runtime *rt, const char *str, unsigned int len) {
    char *dest = w_return_alloc(rt, len);
    if(!dest)
        return 0;
    w_memcpy(dest, str, len);
    return 1;
}

int w_return_string(W_runtime *rt, const char *str) {
    return w_return_stringl(rt, str, w_strlen(str));
}

int w_add_function(const char *name, W_function fun) {
    struct function *f;
    assert(num_functions < MAX_FUNCTIONS);
    if(num_functions == MAX_FUNCTIONS)
        return 0;
    f = &functions[num_functions++];
    f->name = name;
    f->fun = fun;
    return 1;
}

/**
 * # Standard functions
 *
 * These functions are built-in to the interpreter by default. See `w_init_stdlib()`
 * in the Adding functions to the interpreter subsection
 */

/**
 * `DIM([n])`
 * :   Returns an array with `n` elements.
 *     `n` defaults to 10 if unspecified.
 */
static int bif_dim(W_runtime *rt, int argc, W_value *argv) {
    int icapacity = 10;
    if(argc > 0) {
        icapacity = w_as_number(rt, &argv[0]);
    }
    rt->variables[0].v.ap = dim(rt, icapacity);
    if(!rt->variables[0].v.ap)
        return 0;
    rt->variables[0].type = WV_ARR;
    return 1;
}

/**
 * `REDIM(A, n)`
 * :   Returns a copy of the array `A` resized to `n` elements.
 *
 *     If `n` is greater than the number of elements in `A` then
 *     the extra elements is set to 0. If `n` is smaller than the
 *     number of elements in `A` then only the first `n` elements
 *     are kept.
 *
 *     So to resize an array you'd use `A = REDIM(A, newsize)`
 */
static int bif_redim(W_runtime *rt, int argc, W_value *argv) {
    HeapArray *arrayIn, *arrayOut;
    int n;
    if(argc != 2)
        return w_error("%u: REDIM() expects two arguments", w_current_line(rt));
    if(!w_is_array(&argv[0]))
        return w_error("%u: REDIM() expects an array as its first arg", w_current_line(rt));
    n = w_as_number(rt, &argv[1]);
    if(n <= 0)
        return w_error("%u: Invalid new size in REDIM()", w_current_line(rt));

    rt->variables[0].v.ap = dim(rt, n);
    if(!rt->variables[0].v.ap)
        return 0;
    rt->variables[0].type = WV_ARR;

    arrayIn = REAL_ADDR(rt->ram, argv[0].v.ap);
    arrayOut = REAL_ADDR(rt->ram, rt->variables[0].v.ap);

    if((w_uint)n > arrayIn->dim) n = arrayIn->dim;
    w_memcpy(arrayOut->elements, arrayIn->elements, n * sizeof arrayIn->elements[0]);

    return 1;
}

#if STD_IO_FUNS
/**
 * `PRINT(v1,v2,v3,...)`
 * :   Prints the values `v1`, `v2`, `v3`, etc. to the terminal.
 */
static int bif_print(W_runtime *rt, int argc, W_value *argv) {
    int i;
    for(i = 0; i < argc; i++) {
        switch(argv[i].type) {
            case WV_NUM:
                w_printf("%d", w_as_number(rt, &argv[i]));
                break;
            case WV_DSTR:
            case WV_CSTR:
                w_print_fun(w_as_string(rt, &argv[i]));
                break;
            case WV_ARR:
                w_print_fun("[ARRAY]");
                break;
            case WV_DICT:
                w_print_fun("[DICT]");
                break;
        }
        if(i < argc-1) w_print_fun(" ");
    }
    w_print_fun("\n");
    return 1;
}

/**
 * `INPUT([prompt])`
 * :   Prompts the user for input using an optional message `prompt`,
 *     and returns the user input as a string.
 */
static int bif_input(W_runtime *rt, int argc, W_value *argv) {
#if W_REENTRANT
    char buffer1[W_STR_SIZE+1];
#endif
    size_t len;
    const char *prompt = "INPUT> ";
    if(argc > 0)
        prompt = w_as_string_cvrt(rt, &argv[0]);
    w_print_fun(prompt);

    /* TODO: I need to abstract away the `fgets()` - What if you don't have a stdin? */
    if(!fgets(buffer1, sizeof buffer1, stdin))
        return w_error("%u: unable to read input: %s", w_current_line(rt), strerror(errno));

    len = w_strlen(buffer1);
    while(len && strchr("\r\n", buffer1[len-1]))
        buffer1[--len] = '\0';

    return w_return_stringl(rt, buffer1, len);
}
#endif

/**
 * `IIF(cond, tval, fval)`
 * :   If `cond` is non-zero, returns `tval` otherwise returns `fval`.
 */
static int bif_iif(W_runtime *rt, int argc, W_value *argv) {
    if(argc < 3)
        return w_error("%u: IIF() expects three arguments", w_current_line(rt));

    if(w_as_number(rt, &argv[0]))
        return w_return_val(rt, &argv[1]);
    else
        return w_return_val(rt, &argv[2]);
}

/*
    TODO: Perhaps, SQL-like COALESCE() and IFNULL() functions to complement IIF()
*/

/**
 * `YIELD()`
 * :   Yields the interpreter.
 */
static int bif_yield(W_runtime *rt, int argc, W_value *argv) {
    UNUSED(argc);
    UNUSED(argv);
    return w_yield(rt);
}

/**
 * `MIN(A)` or `MIN(v1,v2,v3,...)`
 * :    If the first argument is an array, it returns the smallest
 *      value in the array.
 *
 *      Otherwise, returns the smallest value among its arguments `v1`, `v2`, `v3`, etc
 */
static int bif_min(W_runtime *rt, int argc, W_value *argv) {
    int i, len;
    W_value *min_val;
    if(argc < 1)
        return w_return_number(rt, 0);
    if(w_is_array(&argv[0])) {
        len = w_array_len(rt, &argv[0]);
        min_val = w_array_get(rt, &argv[0], 0);
        if(len == 0) return w_return_number(rt, 0);
        for(i = 1; i < len; i++) {
            W_value *value = w_array_get(rt, &argv[0], i);
            if(w_value_cmp(rt, value, min_val) < 0)
                min_val = value;
        }
    } else {
        min_val = &argv[0];
        for(i = 1; i < argc; i++) {
            if(w_value_cmp(rt, &argv[i], min_val) < 0)
                min_val = &argv[i];
        }
    }
    return w_return_val(rt, min_val);
}

/**
 * `MAX(A)` or `MAX(v1,v2,v3,...)`
 * :    If the first argument is an array, it returns the largest
 *      value in the array.
 *
 *      Otherwise, returns the largest value among its arguments
 *      `v1`, `v2`, `v3`, etc
 */
static int bif_max(W_runtime *rt, int argc, W_value *argv) {
    int i, len;
    W_value *max_val;
    if(argc < 1)
        return w_return_number(rt, 0);
    if(w_is_array(&argv[0])) {
        len = w_array_len(rt, &argv[0]);
        max_val = w_array_get(rt, &argv[0], 0);
        if(len == 0) return w_return_number(rt, 0);
        for(i = 1; i < len; i++) {
            W_value *value = w_array_get(rt, &argv[0], i);
            if(w_value_cmp(rt, value, max_val) > 0)
                max_val = value;
        }
    } else {
        max_val = &argv[0];
        for(i = 1; i < argc; i++) {
            if(w_value_cmp(rt, &argv[i], max_val) > 0)
                max_val = &argv[i];
        }
    }
    return w_return_val(rt, max_val);
}

/**
 * `ABS(n)`
 * :   Returns the absolute value of `n`
 */
static int bif_abs(W_runtime *rt, int argc, W_value *argv) {
    w_int n;
    if(argc < 1)
        return w_error("%u: ABS() expects a numeric argument", w_current_line(rt));
    n = w_as_number(rt, &argv[0]);
    return w_return_number(rt, n < 0 ? -n : n);
}

/**
 * `RND([M, N])`
 * :   Returns a random number.
 *
 *     `RND()` returns a number between 1 and 100;
 *     `RND(N)` returns a number between 1 and `N`;
 *     `RND(M,N)` returns a number between `M` and `N` inclusive.
 */
static int bif_rnd(W_runtime *rt, int argc, W_value *argv) {
    w_int v, m = 1, n = 100, d;
    assert(W_rand_fun != NULL);
    v = W_rand_fun();
    if(argc == 1) {
        n = w_as_number(rt, &argv[0]);
    } else if(argc == 2) {
        m = w_as_number(rt, &argv[0]);
        n = w_as_number(rt, &argv[1]);
    } else if(argc > 2)
        return w_error("RND() expects at most two parameters");

    d = n - m + 1;
    if(d <= 1)
        return w_error("Parameters to RND(M,N) must satisfy N > M");
    v = (v % d) + m;

    return w_return_number(rt, v);
}

#if 1
/**
 * `CALL(proc, args...)`
 * :   Calls a procedure named `proc`.
 *
 *     `CALL("sub", 1,2,3)` is equivalent to `sub(1,2,3)`, though with a
 *     slight performance penalty.
 */
static int bif_call(W_runtime *rt, int argc, W_value *argv) {
    const char *sub;
    int mustExist = 1, result;

    if(argc < 1 || !w_is_string(&argv[0]))
        return w_error("%u: CALL() expects a string argument", w_current_line(rt));

    sub = w_as_string(rt, &argv[0]);

    result = w_calla(rt, sub, argc-1, argv+1);
    w_return_number(rt, result);
    if(result < 0) {
        /* TODO: Is there some way the `mustExist` can be controlled by the user? */
        if(mustExist)
            return w_error("%u: CALL(): No proc named '%s'", w_current_line(rt), sub);
        else
            return 1;
    }
    return result;
}
#endif

/**
 * `ERROR([msg])`
 * :   Halts the interpreter and displays the optional error message `msg`
 */
static int bif_error(W_runtime *rt, int argc, W_value *argv) {
    if(argc)
        return w_error("%u: %s", w_current_line(rt), w_as_string(rt, &argv[0]));
    return w_error("%u: ?", w_current_line(rt));
}

/**
 * ## Conversion Functions
 *
 * `ASC(s)`
 * :   Returns the ASCII value of the first character in the string `s`
 */
static int bif_asc(W_runtime *rt, int argc, W_value *argv) {
    const char *s;
    if(argc < 1)
        return w_return_number(rt, 0);
    s = w_as_string_cvrt(rt, &argv[0]);
    return w_return_number(rt, s[0]);
}

/**
 * `CHR(n)`
 * :   Converts the ASCII value `n` to a string.
 */
static int bif_chr(W_runtime *rt, int argc, W_value *argv) {
    char s[2] = {0,0};
    if(argc < 1)
        return w_return_string(rt, "");
    s[0] = w_as_number(rt, &argv[0]);
    return w_return_string(rt, s);
}

/**
 * `STR(v)`
 * :   Converts the value `v` to a string.
 */
static int bif_str(W_runtime *rt, int argc, W_value *argv) {
    const char *s;
    if(argc < 1)
        return w_return_string(rt, "");
    s = w_as_string_cvrt(rt, &argv[0]);
    return w_return_string(rt, s);
}

/**
 * `NUM(v)`
 * :   Converts the value `v` to a number.
 */
static int bif_num(W_runtime *rt, int argc, W_value *argv) {
    w_int n;
    if(argc < 1)
        return w_return_number(rt, 0);
    n = w_as_number(rt, &argv[0]);
    return w_return_number(rt, n);
}

/**
 * ## String Functions
 *
 * `LEN(s)`
 * :   Returns the length of `s`.
 *
 *     If `s` is an array or dictionary it returns the number of items.
 *     Otherwise it treats `s` as a string, it returns the number of
 *     characters.
 */
static int bif_len(W_runtime *rt, int argc, W_value *argv) {
    const char *s;
    if(argc < 1)
        return w_error("%u: LEN() expects an argument", w_current_line(rt));
    /* I'd have preferred it if you didn't need to know anything about the
    internals of the interpreter to be able to implement these built-in
    functions, but I don't have a nice API for manipulating arrays/dicts (yet). */
    if(w_is_array(&argv[0])) {
        HeapArray *array = REAL_ADDR(rt->ram, argv[0].v.ap);
        return w_return_number(rt, array->dim);
    } else if(w_is_dict(&argv[0])) {
        HeapDict *dic = REAL_ADDR(rt->ram, argv[0].v.ap);
        return w_return_number(rt, dic->fill);
    } else {
        s = w_as_string_cvrt(rt, &argv[0]);
        return w_return_number(rt, w_strlen(s));
    }
}

/**
 * `UCASE(s)`
 * :   Converts the string `s` to uppercase.
 */
static int bif_ucase(W_runtime *rt, int argc, W_value *argv) {
    char *dest;
    const char *s;
    size_t len;
    if(argc < 1)
        return w_error("%u: UCASE() expects a string", w_current_line(rt));
    s = w_as_string_cvrt(rt, &argv[0]);
    len = w_strlen(s);
    dest = w_return_alloc(rt, len);
    if(!dest)
        return 0;
    for(;s[0]; s++, dest++)
        dest[0] = w_toupper(s[0]);
    return 1;
}

/**
 * `LCASE(s)`
 * :   Converts the string `s` to lowercase.
 */
static int bif_lcase(W_runtime *rt, int argc, W_value *argv) {
    char *dest;
    const char *s;
    size_t len;
    if(argc < 1)
        return w_error("%u: UCASE() expects a string", w_current_line(rt));
    s = w_as_string_cvrt(rt, &argv[0]);
    len = w_strlen(s);
    dest = w_return_alloc(rt, len);
    if(!dest)
        return 0;
    for(;s[0]; s++, dest++)
        dest[0] = w_tolower(s[0]);
    return 1;
}

/**
 * `LEFT(s, n)`
 * :   Returns the `n` leftmost characters in `s`
 */
static int bif_left(W_runtime *rt, int argc, W_value *argv) {
    char *dest;
    const char *s;
    int n;
    if(argc < 2)
        return w_error("%u: LEFT() expects a string and a number", w_current_line(rt));
    s = w_as_string_cvrt(rt, &argv[0]);
    n = w_as_number(rt, &argv[1]);
    if(n < 0) n = 0;
    if(n >= W_STR_SIZE) n = W_STR_SIZE - 1;
    dest = w_return_alloc(rt, n);
    if(!dest)
        return 0;
    w_memcpy(dest, s, n);
    return 1;
}

/**
 * `RIGHT(s, n)`
 * :   Returns the `n` rightmost characters in `s`
 */
static int bif_right(W_runtime *rt, int argc, W_value *argv) {
    const char *s;
    w_int n;
    size_t len;
    if(argc < 2)
        return w_error("%u: RIGHT() expects a string and a number", w_current_line(rt));
    s = w_as_string_cvrt(rt, &argv[0]);
    n = w_as_number(rt, &argv[1]);
    if(n < 0) n = 0;
    len = w_strlen(s);
    if(n < (w_int)len)
        s = s + len - n;
    return w_return_string(rt, s);
}

/**
 * `MID(s, m,n)`
 * :   Returns `n` characters from the middle of `s` starting at index `m`
 */
static int bif_mid(W_runtime *rt, int argc, W_value *argv) {
    w_int m,n;
    const char *s;
    size_t len;
    if(argc < 3)
        return w_error("%u: MID() expects a string and two numbers", w_current_line(rt));
    s = w_as_string_cvrt(rt, &argv[0]);
    m = w_as_number(rt, &argv[1]) - 1;
    n = w_as_number(rt, &argv[2]);
    if(n < 0 || m < 0)
        return w_error("%u: bad parameters to MID()", w_current_line(rt));
    len = w_strlen(s);
    if(m >= (w_int)len)
        return w_return_string(rt, "");
    len -= m;
    if(n > (w_int)len) n = len;
    return w_return_stringl(rt, s + m, n);
}

/**
 * `TRIM(s)`
 * :   Trims leading and trailing whitespace from the string `s`
 */
static int bif_trim(W_runtime *rt, int argc, W_value *argv) {
    const char *s;
    size_t len;
    if(argc < 1)
        return w_error("%u: TRIM() expects a string argument", w_current_line(rt));
    s = w_as_string_cvrt(rt, &argv[0]);
    while(s[0] && w_isspace(s[0])) s++;
    len = w_strlen(s);
    while(len > 0 && w_isspace(s[len - 1])) len--;
    return w_return_stringl(rt, s, len);
}

/**
 * `INSTR(s,f)`
 * :   Searches for the string `f` in `s` and returns its index, or 0 if not found.
 */
static int bif_instr(W_runtime *rt, int argc, W_value *argv) {
    const char *s, *f;
    if(argc < 2)
        return w_return_number(rt, 0);
    s = w_as_string_cvrt(rt, &argv[0]);
    f = w_as_string_cvrt(rt, &argv[1]);
    f = w_strstr(s, f);
    if(f)
        return w_return_number(rt, (f - s) + 1);
    return w_return_number(rt, 0);
}

/**
 * `MATCH(str,pattern)`
 * :   Matches a string `str` against the wildcard string `pattern`.
 *
 *     `?` matches a single character and `*` matches a sequence of
 *     characters in the pattern.
 */
static int match(const char *str, const char *pattern) {
    /* Simplified from Rich Salz' matcher. See:
    https://en.wikipedia.org/wiki/Wildmat */
    for(;*pattern; str++, pattern++) {
        if(*pattern == '*') {
            while(*++pattern == '*');
            if(!*pattern)
                return 1;
            while(*str)
                if(match(str++, pattern))
                    return 1;
            return 0;
        } else if(*pattern != '?' && *str != *pattern)
            return 0;
    }
    return !*str;
}

static int bif_match(W_runtime *rt, int argc, W_value *argv) {
    const char *s, *f;
    if(argc < 2)
        return w_return_number(rt, 0);
    s = w_as_string_cvrt(rt, &argv[0]);
    f = w_as_string_cvrt(rt, &argv[1]);
    return w_return_number(rt, match(s, f));
}

/**
 * ## Array functions
 *
 * `COPY(A)`
 * :    Copies (shallow copy) an array or dictionary `A`.
 */
static int bif_copy(W_runtime *rt, int argc, W_value *argv) {
    if(argc < 1)
        return w_error("%u: COPY() expects an argument", w_current_line(rt));
    if(w_is_array(&argv[0])) {
        w_uint i;
        HeapArray *array = REAL_ADDR(rt->ram, argv[0].v.ap), *dest;
        W_value ret;

        ret.type = WV_ARR;
        ret.v.ap = dim(rt, array->dim);
        if(!ret.v.ap)
            return w_error("%u: Out of memory", w_current_line(rt));

        array = REAL_ADDR(rt->ram, argv[0].v.ap); /* in case the dim() caused a GC */
        dest = REAL_ADDR(rt->ram, ret.v.ap);

        for(i = 0; i < array->dim; i++) {
            dest->elements[i] = array->elements[i];
        }

        return w_return_val(rt, &ret);
    } else if(w_is_dict(&argv[0])) {
        HeapDict *dic = REAL_ADDR(rt->ram, argv[0].v.ap);
        W_value ret, *key;
        w_uint n = 8;

        while(n < dic->fill) n <<= 1;

        ret.type = WV_DICT;
        ret.v.ap = dict(rt, n);
        if(!ret.v.ap)
            return w_error("%u: Out of memory", w_current_line(rt));

        key = dict_next(rt, dic, NULL);
        while(key) {
            W_value *val = dict_get(rt, &argv[0], key);
            dict_put(rt, &ret, key, val);
            key = dict_next(rt, dic, w_as_string(rt, key));
        }
        return w_return_val(rt, &ret);
    } else {
        return w_return_val(rt, &argv[0]);
    }
}

/**
 * `FIND(A, v)`
 * :    Searches for the value `v` in an array or dictionary `A`.
 *
 *      Returns the index/key if `v` was found, otherwise returns 0.
 */
static int bif_find(W_runtime *rt, int argc, W_value *argv) {
    if(argc < 2)
        return w_error("%u: FIND() expects two arguments", w_current_line(rt));
    if(w_is_array(&argv[0])) {
        w_uint i;
        HeapArray *array = REAL_ADDR(rt->ram, argv[0].v.ap);
        for(i = 0; i < array->dim; i++) {
            if(!w_value_cmp(rt, &argv[1], &array->elements[i]))
                return w_return_number(rt, i+1);
        }
    } else if(w_is_dict(&argv[0])) {
        HeapDict *dict = REAL_ADDR(rt->ram, argv[0].v.ap);
        W_value *key = dict_next(rt, dict, NULL);
        while(key) {
            W_value *val = dict_get(rt, &argv[0], key);
            if(!w_value_cmp(rt, &argv[1], val))
                return w_return_val(rt, key);
            key = dict_next(rt, dict, w_as_string(rt, key));
        }
        /* There's a caveat that if I return 0 if not found, it means you'd have to jump through
        hoops to use 0 as a key and be able to use FIND() properly */
    } else {
        return w_error("%u: first argument to FIND() must be array or dict", w_current_line(rt));
    }
    return w_return_number(rt, 0);
}

/**
 * `SORT(A)`
 * :    Sorts the array `A` in-place.
 */
static int bif_sort(W_runtime *rt, int argc, W_value *argv) {
    if(argc > 0 && w_is_array(&argv[0])) {
        HeapArray *array = REAL_ADDR(rt->ram, argv[0].v.ap);
        /* Based on Raymond Gardner's public domain isort function:
        https://github.com/vonj/snippets.org/blob/master/rg_isort.c */
        W_value *elements = array->elements,
            *end = elements + array->dim, *i, *j, t;
        for ( j = elements, i = j+1; i < end; j = i, i++ ) {
            /* Just note that it won't work if you mix
             * numbers and strings in your array because the
             * values might be converted back and forth between
             * the types */
            for ( ; w_value_cmp(rt, j, (j+1)) > 0; j-- ) {
                t = *j;
                *j = *(j+1);
                *(j+1) = t;
                if (j == elements) break;
            }
        }
    } else {
        return w_error("%u: SORT() expects an array argument", w_current_line(rt));
    }
    return w_return_val(rt, &argv[0]);
}

/**
 * `REVERSE(A)`
 * :    Reverses the array `A` in-place.
 */
static int bif_reverse(W_runtime *rt, int argc, W_value *argv) {
    if(argc > 0 && w_is_array(&argv[0])) {
        w_uint i, j;
        HeapArray *array = REAL_ADDR(rt->ram, argv[0].v.ap);
        for(i = 0, j = array->dim - 1; i < array->dim / 2; i++, j--) {
            W_value t = array->elements[i];
            array->elements[i] = array->elements[j];
            array->elements[j] = t;
        }
    } else {
        return w_error("%u: REVERSE() expects an array argument", w_current_line(rt));
    }
    return w_return_val(rt, &argv[0]);
}

/**
 * `SHUFFLE(A)`
 * :    Shuffles the array `A` in-place.
 *
 *      It uses the [Fisher-Yates shuffle][shuffle] algorithm.
 *
 * [shuffle]: https://en.wikipedia.org/wiki/Fisher%E2%80%93Yates_shuffle
 */
static int bif_shuffle(W_runtime *rt, int argc, W_value *argv) {
    if(argc > 0 && w_is_array(&argv[0])) {
        int i, j;
        HeapArray *array = REAL_ADDR(rt->ram, argv[0].v.ap);
        for(i = array->dim - 1; i > 1; i--) {
            W_value t = array->elements[i];
            j = W_rand_fun() % (i+1);
            array->elements[i] = array->elements[j];
            array->elements[j] = t;
        }
    } else {
        return w_error("%u: SHUFFLE() expects an array argument", w_current_line(rt));
    }
    return w_return_val(rt, &argv[0]);
}

/**
 * ## Advanced Functions
 * These functions have access to internal mechanisms of the interpreter
 * and enables some advanced functionality.
 *
 * `GC()`
 * :   Invokes the garbage collector.
 *
 *     Returns the number of bytes reclaimed.
 */
static int bif_gc(W_runtime *rt, int argc, W_value *argv) {
    unsigned int reclaimed;
    UNUSED(argc);
    UNUSED(argv);
    reclaimed = garbage_collect(rt);
    return w_return_number(rt, reclaimed);
}

/**
 * `VSET(varname, value)`
 * :   Sets a global variable named `varname` to `value`.
 *
 *     For example, `VSET("var", "a value")` has the same effect as
 *     `var = "a value"`, though with a slight performance penalty.
 */
static int bif_vset(W_runtime *rt, int argc, W_value *argv) {
    const char *name;
    W_value *var;
    if(argc != 2 || !w_is_string(&argv[0]))
        return w_error("%u: VSET() expects a string and value argument", w_current_line(rt));
    name = w_as_string_cvrt(rt, &argv[0]);

    var = w_push(rt);
    if(!var) return 0;

    *var = argv[1];
    return w_set_variable(rt, name);
}

/**
 * `VGET(varname)`
 * :   Retrieves the value of a global variable named `varname`.
 *
 *     For example, `PRINT VGET("var")` has the same effect as
 *     `PRINT var`, though with a slight performance penalty.
 *
 *     It returns "" if the variable is not defined.
 */
static int bif_vget(W_runtime *rt, int argc, W_value *argv) {
    const char *str;
    const W_value *var;
    if(argc != 1 || !w_is_string(&argv[0]))
        return w_error("%u: VGET() expects a string argument", w_current_line(rt));
    str = w_as_string_cvrt(rt, &argv[0]);
    var = w_get_variable(rt, str);
    assert(var != NULL);
    w_pop(rt);
    return w_return_val(rt, var);
}

/**
 * !!! note:
 *     WTS provides the `@` operator as syntactic sugar to _stringify_ an identifier for
 *     use with functions like `CALL()`, `VSET()` and `VGET()`: The expression `@variable`
 *     is equivalent to `"variable"`, so one can use, for example, `VGET(@variable)`
 *     rather than `VGET("variable")`
 */

void w_init_stdlib() {
    w_add_function("ERROR", bif_error);
    w_add_function("DIM", bif_dim);
    w_add_function("REDIM", bif_redim);
#if STD_IO_FUNS
    w_add_function("PRINT", bif_print);
    w_add_function("INPUT", bif_input);
#endif
    w_add_function("MIN", bif_min);
    w_add_function("MAX", bif_max);
    w_add_function("ABS", bif_abs);
    w_add_function("RND", bif_rnd);
    w_add_function("ASC", bif_asc);
    w_add_function("CHR", bif_chr);
    w_add_function("STR", bif_str);
    w_add_function("NUM", bif_num);
    w_add_function("LEN", bif_len);
    w_add_function("UCASE", bif_ucase);
    w_add_function("LCASE", bif_lcase);
    w_add_function("LEFT", bif_left);
    w_add_function("RIGHT", bif_right);
    w_add_function("MID", bif_mid);
    w_add_function("TRIM", bif_trim);
    w_add_function("INSTR", bif_instr);
    w_add_function("COPY", bif_copy);
    w_add_function("FIND", bif_find);
    w_add_function("SORT", bif_sort);
    w_add_function("REVERSE", bif_reverse);
    w_add_function("SHUFFLE", bif_shuffle);
    w_add_function("MATCH", bif_match);
    w_add_function("IIF", bif_iif);
    w_add_function("YIELD", bif_yield);
    w_add_function("CALL", bif_call);
    w_add_function("GC", bif_gc);
    w_add_function("VSET", bif_vset);
    w_add_function("VGET", bif_vget);
}
