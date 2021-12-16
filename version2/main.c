#include <stdio.h>

#include "basic.h"

int main(int argc, char *argv[]) {
	FILE *file;
		
	struct B_bytecode bytecodes;
	struct B_runtime runtime;
	
	if(argc < 2) {
		fprintf(stderr, "usage: %s file.bas", argv[0]);
		return 1;
	}
	
	file = fopen(argv[1], "r");
	if(!file) {
		b_error("unable to open %s", argv[1]);
		return 1;
	}
	
	if(!b_compile_file(&bytecodes, file)) {
		b_error("unable to compile");
		fclose(file);
		return 1;
	}
	fclose(file);
	
	b_show_info(&bytecodes, stdout);
	
	if(!b_execute(&bytecodes, &runtime)) {
		return 1;
	}
		
	return 0;
}