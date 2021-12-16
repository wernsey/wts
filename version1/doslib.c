#include <stdio.h>
#include <dos.h>
#include <conio.h>

#include "basic.h"

/*
TODO:
textcolor
textbackground
*/

static int dos_clrscr(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	clrscr();
	*acc = 0;
	return 1;
}

static int dos_gotoxy(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	int x,y;
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	if(!b_verify_args(rt, "x, y", argc, argv, "GOTOXY")) return 0;
	x = argv[0].v.n;
	y = argv[1].v.n;
	gotoxy(x, y);
	*acc = 0;
	return 1;
}

static int dos_puts(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	if(!b_verify_args(rt, "$", argc, argv, "PUTS")) return 0;
	cputs(argv[0].v.s);	
	*acc = 0;
	return 1;
}

static int dos_textcolor(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	if(!b_verify_args(rt, "n", argc, argv, "TEXTCOLOR")) return 0;
	textcolor(argv[0].v.n);
	*acc = 0;
	return 1;
}
static int dos_textbackground(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	if(!b_verify_args(rt, "n", argc, argv, "TEXTBACKGROUND")) return 0;
	textbackground(argv[0].v.n);
	*acc = 0;
	return 1;
}

static int dos_delay(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	if(!b_verify_args(rt, "m", argc, argv, "DELAY")) return 0;
	if(argv[0].v.n <= 0)
		return b_error("delay must be a positive integer");
	delay(argv[0].v.n);
	*acc = argv[0].v.n;
	return 1;
}

static int dos_kbhit(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	*acc = kbhit();
	return 1;
}

static int dos_getchS(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	sacc[0] = getch();
	sacc[1] = '\0';
	*acc = 1;
	return 1;
}

static int dos_rand(struct B_runtime *rt, b_int16 argc, struct B_variant argv[], char *sacc, b_int16 *acc) {
	(void)rt, (void)argc, (void)argv, (void)sacc, (void)acc;
	if(!b_verify_args(rt, "n", argc, argv, "RANDOM")) return 0;
	if(argv[0].v.n <= 0)
		*acc = 0;
	else
		*acc = rand() % argv[0].v.n;
	return 1;
}

int register_dos_funs( void ) {
	if(!b_register_ext_fun("CLRSCR", dos_clrscr)) return 0;
	if(!b_register_ext_fun("GOTOXY", dos_gotoxy)) return 0;
	if(!b_register_ext_fun("PUTS", dos_puts)) return 0;
	if(!b_register_ext_fun("TEXTCOLOR", dos_textcolor)) return 0;
	if(!b_register_ext_fun("TEXTBACKGROUND", dos_textbackground)) return 0;
	if(!b_register_ext_fun("DELAY", dos_delay)) return 0;
	if(!b_register_ext_fun("KBHIT", dos_kbhit)) return 0;
	if(!b_register_ext_fun("GETCH$", dos_getchS)) return 0;
	if(!b_register_ext_fun("RANDOM", dos_rand)) return 0;
	return 1;
}