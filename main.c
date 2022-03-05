#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "getopt.h"

#include "wts.h"

static void usage(const char *name, FILE *f) {
	/* Why, yes, I did have fun with figlets. */

	fprintf(f, "  __        ____________  \n");
	fprintf(f, "  \\ \\      / /_   _/ ___| \n");
	fprintf(f, "   \\ \\ /\\ / /  | | \\___ \\ \n");
	fprintf(f, "    \\ V  V /   | |  ___) | \n");
	fprintf(f, "     \\_/\\_/    |_| |____/ \n\n");
	
	fprintf(f, "       What The Script!?\n\n");
	fprintf(f, "Usage: %s [options] infile\n", name);
	fprintf(f, "Where [options] can be:\n");
	fprintf(f, " -b bfile : read Bytecode from `bfile` rather than compiling\n");
	fprintf(f, " -c cfile : write Compiled bytecode to `cfile`\n");
	fprintf(f, " -D       : omit Debug info from bytecode\n");
	fprintf(f, " -i       : show Information about the bytecode\n");
	fprintf(f, " -E       : don't Execute the bytecode\n");
	fprintf(f, " -g sub   : Gosub to subroutine `sub` and execute it\n");
	fprintf(f, " -v       : show Variables contents after executing\n");
	fprintf(f, " -V       : Verbose output\n");
	fprintf(f, " -h       : displays this Help message\n");
}

static struct W_bytecode bytecodes;
static struct W_runtime runtime;

int main(int argc, char *argv[]) {
	FILE *file;
		
	int c, execute = 1, info = 0, variables = 0, verbose = 0;
	char *bfile = NULL, *cfile = NULL;
	

#define MAX_GOSUBS 8
	const char *gosubs[MAX_GOSUBS];
	int ngosubs = 0, i;
	
	while ((c = getopt(argc, argv, "b:c:DEivVg:h")) != -1)
		switch (c) {
			case 'b': bfile = optarg; break;
			case 'c': cfile = optarg; break;
			case 'D': w_debug_info = 0; break;
			case 'E': execute = 0; break;
			case 'i': info = 1; break;
			case 'g': 
				if(ngosubs == MAX_GOSUBS) {
					w_error("too many gosubs (max: %d)", MAX_GOSUBS);
					return 1;
				}
				gosubs[ngosubs++] = optarg;
				break;
			case 'v': variables = 1; break;
			case 'V': verbose++; break;
			case 'h': usage(argv[0], stdout); return 0;
			case '?':
			default: usage(argv[0], stderr); return 1;
		}
	
	srand(time(NULL));
	w_init_stdlib();
	
	if(!bfile) {
		if(optind < argc) {
			file = fopen(argv[optind], "r");
			if(!file) {
				w_error("unable to open %s", argv[optind]);
				return 1;
			}
			if(!w_compile_file(&bytecodes, file)) {
				w_error("unable to compile");
				fclose(file);
				return 1;
			}
			fclose(file);
		} else {
			usage(argv[0], stderr);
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
		w_show_info(&bytecodes, stdout);
	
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
	
	if(verbose) printf("===========\n");
	if(execute) {
		if(!w_execute(&runtime)) {
			w_error("%u: executing failed :(", w_current_line(&runtime));
			return 1;
		}
	}
	
	for(i = 0; i < ngosubs; i++) {
		int res;
		if(verbose) printf("gosub %s:\n", gosubs[i]);
		res = w_gosub(&runtime, gosubs[i]);
		if(res < 0) {
			w_error("no subroutine named `%s`", gosubs[i]);			
		} else if(!res) {
			w_error("%u: error in subroutine `%s`", w_current_line(&runtime), gosubs[i]);
			return 1;
		}
	}
	if(verbose) printf(" ~ fin ~\n");
	
	if(variables) {
		/* gc_strings(&runtime); */
		printf("-------\nvariables:\n");
		w_show_variables(&runtime, stdout);
	}
		
	return 0;
}