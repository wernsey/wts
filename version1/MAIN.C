#include <stdio.h>
#include "basic.h"

#include "getopt.h"

/* declared in doslib.c */
int register_dos_funs( void );

static void usage(const char *name, FILE *f) {
	/* Why, yes, I did have fun with figlets. */
	fprintf(f, " ______ _______        ______               __       \n");
	fprintf(f, "|   __ \\   |   |______|   __ \\.---.-.-----.|__|.----.\n");
	fprintf(f, "|   __ <       |______|   __ <|  _  |__ --||  ||  __|\n");
	fprintf(f, "|______/___|___|      |______/|___._|_____||__||____|\n\n");
	fprintf(f, "Usage: %s [options] infile\n", name);
	fprintf(f, "Where [options] can be:\n");
	fprintf(f, " -b bfile : Read bytecode from `bfile` rather than compiling\n");
	fprintf(f, " -c cfile : write compiled bytecode to `cfile`\n");
	fprintf(f, " -d       : decompile the bytecode\n");
	fprintf(f, " -E       : don't execute the bbytecode\n");
	fprintf(f, " -i       : show information about the bytecode\n");
	fprintf(f, " -v       : show the contents of the variables after executing\n");
	fprintf(f, " -V       : verbose output\n");
	fprintf(f, " -h       : displays this message\n");
}

int main(int argc, char *argv[]) {
	int i, c;
	
	int decompile = 0, execute = 1, info = 0, variables = 0, verbose = 0;
	char *bfile = NULL, *cfile = NULL;

	struct B_bytecode bytecodes;
	struct B_runtime runtime;
	
	while ((c = getopt(argc, argv, "b:c:dEivVh")) != -1)
		switch (c) {
			case 'b': bfile = optarg; break;
			case 'c': cfile = optarg; break;
			case 'd': decompile = 1; break;
			case 'E': execute = 0; break;
			case 'i': info = 1; break;
			case 'v': variables = 1; break;
			case 'V': verbose++; break;
			case 'h': usage(argv[0], stdout); return 0;
			case '?':
			default: usage(argv[0], stderr); return 1;
		}

	srand(time(NULL));

	if(!b_register_std_funs()) return 1;
	if(!register_dos_funs()) return 1;
	
	if(!bfile)	{
		if(optind < argc) {
			FILE *file = fopen(argv[optind], "r");
			if(!file) {
				b_error("unable to open %s", argv[optind]);
				return 1;
			}
			if(!b_compile_file(&bytecodes, file)) {
				b_error("unable to compile");
				return 1;
			}
			fclose(file);
			if(verbose) printf("* bytecode compiled\n");
		} else {
			usage(argv[0], stderr);
			return 1;
		}
	} else {	
		if(!b_load_bytecode(&bytecodes, bfile)) {
			b_error("unable to load bytecode from %s", bfile);
			return 1;
		}
		if(verbose) printf("* bytecode loaded from %s\n", bfile);
	}

	if(info)
		b_show_info(&bytecodes, stdout);
	
	if(cfile) {
		if(!b_save_bytecode(&bytecodes, cfile)) {
			b_error("unable to write bytecode to %s", cfile);
			return 1;
		} 
		if(verbose) printf("* bytecode written to %s\n", cfile);
	} 
	
	if(decompile) {
		if(!b_decompile(&bytecodes, stdout)) {
			b_error("unable to decompile");
			return 1;
		}
	}
	
	if(execute) {	
		b_init_runtime(&runtime, &bytecodes);

		if(!b_eval(&runtime)) {
			b_error("unable to execute");
			return 1;
		}
		
		if(variables) {
			/* gc_strings(&runtime); */
			printf("-------\nvariables:\n");
			b_show_variables(&runtime, stdout);
		}
	}

	return 0;
}