#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__GNUC__)
#  include <unistd.h>
#else
#  include "getopt.h"
#endif

#ifndef SETENV
#define SETENV 0
#endif

#include "wts.h"

/* defined in io.c */
int register_io_funs(void);

/**
 * ## Additional Functions
 *
 * These additional functions are available in the standalone
 * WTS interpreter.
 *
 * `SYSTEM(cmd)`
 * :   Runs the shell command `cmd`.
 *
 *     It uses the `system()` function in the C standard library
 *     so its exact behaviour is dependent on the particular
 *     operating system.
 *
 * `GETENV(var)`
 * :   Retrieves the value of the environment variable `var`.
 *
 * `SETENV(var, val)`
 * :   Sets the value of the environment variable `var` to `val`
 *     (on platforms that support it).
 *
 */
/* (they're declared at the bottom of this file) */
static int bif_system(W_runtime *rt, int argc, W_value *argv);
static int bif_getenv(W_runtime *rt, int argc, W_value *argv);
static int bif_setenv(W_runtime *rt, int argc, W_value *argv);

static void usage(const char *name, FILE *f, int more) {
    /* Why, yes, I did have fun with figlets. */

    if(!more) {
        fprintf(f, "  __        ____________  \n");
        fprintf(f, "  \\ \\      / /_   _/ ___| \n");
        fprintf(f, "   \\ \\ /\\ / /  | | \\___ \\ \n");
        fprintf(f, "    \\ V  V /   | |  ___) | \n");
        fprintf(f, "     \\_/\\_/    |_| |____/ \n\n");
    }

    fprintf(f, "       What The Script!?\n\n");
    fprintf(f, "Usage: %s [options] infile\n", name);

    if(more) {
        fprintf(f, "Where [options] can be:\n");
        fprintf(f, " -b bfile   : read Bytecode from `bfile` rather than compiling\n");
        fprintf(f, " -c cfile   : write Compiled bytecode to `cfile`\n");
        fprintf(f, " -D         : omit Debug info from bytecode\n");
        fprintf(f, " -i         : show Information about the bytecode\n");
        fprintf(f, " -E         : don't Execute the bytecode\n");
        fprintf(f, " -C proc    : Call procedure `proc` after the script executed\n");
        fprintf(f, " -s var=val : Sets variable `var` to value `val` before executing\n");
        fprintf(f, " -r var     : Retrieves variable `var` after executing\n");
        fprintf(f, " -u         : dUmp variables' contents after executing\n");
        fprintf(f, " -v         : Verbose output\n");
        fprintf(f, " -I         : dump development Information about the interpreter\n");
        fprintf(f, " -R         : Resumes if the script ends in a yielded state\n");
        fprintf(f, " -Y n       : Yields the interpreter after `n` cycles\n");
        fprintf(f, " -S seed    : sets the Seed of srand()\n");
        fprintf(f, " -M file    : Save the VM's RAM to a file after executing\n");
        fprintf(f, " -m file    : Restore the VM's RAM from a file before executing\n");
        fprintf(f, " -t         : Displays some technical information\n");
        fprintf(f, " -h         : displays this Help message\n");
    } else {
        fprintf(f, "Type:\n\t%s -h\nfor more information\n", name);
    }
}

static struct W_bytecode bytecodes;
static struct W_runtime runtime;

#if defined(__VBCC__) && !defined(NDEBUG)
/* VBCC helped track down my problems with some
functions using up too much stack space */
extern size_t __stack_usage;
#endif

#if 0
/* Test to confirm whether `W_rand_fun` works */
#define XKCD
static int rand_xkcd() {
    return 4;
}
#endif

int main(int argc, char *argv[]) {
    FILE *file;

    int c, execute = 1, info = 0, variables = 0, verbose = 0, resume = 0, cycles = 0;
    char *bfile = NULL, *cfile = NULL;
    char *save_ram_file = NULL, *load_ram_file = NULL;

#define MAX_CALLS 8
    const char *calls[MAX_CALLS];
    int ncalls = 0, i;

#define MAX_CHK_VARS 8
    struct {char *var; enum {SET, GET} op; } chkvars[MAX_CHK_VARS];
    int nchkvars = 0;
    unsigned int seed = (unsigned int)time(NULL);

    while ((c = getopt(argc, argv, "b:c:DEiuvIC:s:r:hRY:S:M:m:t")) != -1) {
        switch (c) {
            case 'b': bfile = optarg; break;
            case 'c': cfile = optarg; break;
            case 'D': w_debug_info = 0; break;
            case 'E': execute = 0; break;
            case 'i': info = 1; break;
            case 'C':
                if(ncalls == MAX_CALLS) {
                    w_error("too many calls (max: %d)", MAX_CALLS);
                    return 1;
                }
                calls[ncalls++] = optarg;
                break;
            case 's':
            case 'r':
                if(nchkvars == MAX_CHK_VARS) {
                    w_error("too many variables to set/retrieve (max: %d)", MAX_CHK_VARS);
                    return 1;
                }
                chkvars[nchkvars].var = optarg;
                chkvars[nchkvars].op = c == 's' ? SET : GET;
                nchkvars++;
                break;
            case 'u': variables = 1; break;
            case 'v': verbose++; break;
            case 'R': resume = 1; break;
            case 'Y': cycles = atoi(optarg); break;
            case 'S': seed = strtoul(optarg, NULL, 0); break;
            case 'I': w_details(); return 0;
			case 'M': save_ram_file = optarg; break;
			case 'm': load_ram_file = optarg; break;
            case 't':
                printf("sizeof(w_op_t) = %u\n", (unsigned int)sizeof(w_op_t));
                printf("sizeof(w_int)  = %u\n", (unsigned int)sizeof(w_int));
                printf("sizeof(w_uint) = %u\n", (unsigned int)sizeof(w_uint));
                printf("sizeof(w_ptr)  = %u\n", (unsigned int)sizeof(w_ptr));
                printf("WTS_UINT_MAX   = %X\n", WTS_UINT_MAX);
                return 0;
            case 'h': usage(argv[0], stdout, 1); return 0;
            case '?':
            default: usage(argv[0], stderr, 0); return 1;
        }
	}

    if (verbose)
		printf("seed: %u\n", seed);

    srand(seed);
    w_init_stdlib();
    if(!register_io_funs()
    || !w_add_function("SYSTEM", bif_system)
    || !w_add_function("GETENV", bif_getenv)
    || !w_add_function("SETENV", bif_setenv)) {
        w_error("Unable to register built-in functions");
        return 1;
    }

#ifdef XKCD
    W_rand_fun = rand_xkcd;
#endif

    if(!bfile) {
        if(optind < argc) {
            const char *filename = argv[optind++];
            file = fopen(filename, "r");
            if(!file) {
                w_error("unable to open %s", filename);
                return 1;
            }
            if(!w_compile_file(&bytecodes, file)) {
                w_error("unable to compile");
                fclose(file);
                return 1;
            }
            fclose(file);
            if(verbose) printf("* Script %s compiled\n", filename);
        } else {
            usage(argv[0], stderr, 0);
            return 1;
        }
    } else {
        if(!w_load_bytecode(&bytecodes, bfile)) {
            w_error("unable to load bytecode from %s", bfile);
            return 1;
        }
        if(verbose) printf("* bytecode loaded from %s\n", bfile);
    }

    if(info)
        w_show_info(&bytecodes);

    if(cfile) {
        if(!w_save_bytecode(&bytecodes, cfile)) {
            w_error("unable to write bytecode to %s", cfile);
            return 1;
        }
        if(verbose) printf("* bytecode written to %s\n", cfile);
    }

    if(!w_init_runtime(&runtime, &bytecodes)) {
        w_error("couldn't create runtime :(");
        return 1;
    }

	if(load_ram_file) {
		FILE *f = fopen(load_ram_file, "rb");
		long size;
		unsigned char *readbuf;
		if(!f) {
			w_error("unable to open %s for input", load_ram_file);
			return 1;
		}
		fseek(f, 0, SEEK_END);
		size = ftell(f);
		rewind(f);
		readbuf = malloc(size);
		if(fread(readbuf, size, 1, f) != 1) {
            w_error("unable to load RAM from %s", load_ram_file);
			return 1;
        }
		w_set_ram(&runtime, readbuf, (w_ptr)size);
		free(readbuf);
		fclose(f);
		if(verbose) printf("RAM loaded from %s\n", load_ram_file);
	}

	w_dim(&runtime, argc - optind);
	for(i = 0; optind < argc; optind++, i++) {
		if(verbose) printf("args[%d] = %s\n", i, argv[optind]);
		if(!w_push_string(&runtime, argv[optind])
			|| !w_array_set(&runtime, i)) {
				w_error("unable to set args[%d] = %s", i, argv[optind]);
		}
	}
	w_set_variable(&runtime, "args");

#if 0
	w_dict(&runtime, 8);
	w_push_string(&runtime, "A Value");
	w_dict_set(&runtime, "first");
	w_push_string(&runtime, "Another Value");
	w_dict_set(&runtime, "second");
	{
		W_value *val = w_dict_get(&runtime, "second");
		printf("@@@ second: `%s`\n", w_as_string(&runtime, val));
		w_pop(&runtime);
	}
	w_push_string(&runtime, "Yet Another Value");
	w_dict_set(&runtime, "third");
	w_set_variable(&runtime, "dict_demo");
#endif

    for(i = 0; i < nchkvars; i++) {
        int result;
        char *var, *val;
        if(chkvars[i].op != SET) continue;
        var = chkvars[i].var;
        val = strchr(var, '=');
        if(val) {
            *val = '\0';
            val++;
        } else
            val = "";
        if(verbose) printf("Set `%s` to `%s`\n", var, val);
        result = w_set_variable_string(&runtime, var, val);
        if(!result) {
            w_error("Unable to set variable `%s` to value `%s`", var, val);
            return 1;
        }
    }

    if(verbose) printf("===========\n");
    if(execute) {

        if(cycles) {
            runtime.max_cycles = cycles;
        }

        if(!w_execute(&runtime)) {
            w_error("%u: executing failed :(", w_current_line(&runtime));
            return 1;
        }

        if(resume) {
            int rcount = 0;
            while(w_yielded(&runtime)) {
                rcount++;
                if(verbose)
                    printf("Resume %d:\n", rcount);

                /* You can make the YIELD() function return anything */
                w_return_number(&runtime, rcount);

                if(!w_resume(&runtime)) {
                    w_error("%u: resume failed :(", w_current_line(&runtime));
                    return 1;
                }
            }
        } else if(w_yielded(&runtime) && verbose) {
            printf("script ended in a yielded state\n");
        }
    }

    for(i = 0; i < ncalls; i++) {
        int res;
        if(verbose) printf("gosub %s:\n", calls[i]);
        /* Call the subroutine with two integers and a string parameter
           (for demonstration purposes) */
        res = w_call(&runtime, calls[i], "iis", i, 42, "a string");
        if(res < 0) {
            w_error("no subroutine named `%s`", calls[i]);
        } else if(!res) {
            w_error("%u: error in subroutine `%s`", w_current_line(&runtime), calls[i]);
            return 1;
        }
		if(verbose) {
			W_value *ret = w_get_return(&runtime);
			printf("%s returned: %s\n", calls[i], w_as_string_cvrt(&runtime, ret));
		}
    }

    if(verbose) printf(" ~ fin ~\n");

    if(variables) {
        /* gc_strings(&runtime); */
        printf("-------\nvariables:\n");
        w_show_variables(&runtime);
    }

    for(i = 0; i < nchkvars; i++) {
        char *var;
        const char *val;
        if(chkvars[i].op != GET) continue;
        var = chkvars[i].var;
        val = w_get_variable_string(&runtime, var);
        printf("%s = '%s'\n", var, val);
    }

	if(save_ram_file) {
		FILE *f = fopen(save_ram_file, "wb");
		w_ptr size;
		const unsigned char *ram;
		if(!f) {
			w_error("unable to open %s for output", save_ram_file);
			return 1;
		}
		ram = w_get_ram(&runtime, &size);
		fwrite(ram, size, 1, f);
		fclose(f);
		if(verbose) printf("RAM saved to %s\n", save_ram_file);
	}

#if defined(__VBCC__) && !defined(NDEBUG)
    printf("stack used: %lu\n",(unsigned long)__stack_usage);
#endif

    return 0;
}

static int bif_system(W_runtime *rt, int argc, W_value *argv) {
    const char *str;
    if(argc == 0)
        return w_return_number(rt, system(NULL));
    if(argc != 1 || !w_is_string(&argv[0]))
        return w_error("%u: SYSTEM() expects a string argument", w_current_line(rt));
    str = w_as_string(rt, &argv[0]);
    return w_return_number(rt, system(str));
}

static int bif_getenv(W_runtime *rt, int argc, W_value *argv) {
    const char *env;
    if(argc != 1 || !w_is_string(&argv[0]))
        return w_error("%u: GETENV() expects a string argument", w_current_line(rt));
    env = w_as_string(rt, &argv[0]);
    env = getenv(env);
    if(!env)
        return w_return_string(rt, "");
    return w_return_string(rt, env);
}

static int bif_setenv(W_runtime *rt, int argc, W_value *argv) {
#if SETENV
    const char *env, *val;
    if(argc != 2 || !w_is_string(&argv[0]))
        return w_error("%u: SETENV() expects two arguments", w_current_line(rt));
    env = w_as_string(rt, &argv[0]);
    val = w_as_string_cvrt(rt, &argv[1]);
    return setenv(env, val, 1) == 0;
#else
	/* TODO: Some compilers have a `putenv()` that can be used... */
	(void)argc, (void)argv;
	return w_error("%u: SETENV() not supported", w_current_line(rt));
#endif
}
