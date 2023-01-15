** WTS - What The Script!? **

A very simple scripting language for simple/old computers.

# Compiling

The core of the interpreter is in `wts.c` with the API defined in `wts.h`.

`main.c` is a program that embeds the interpreter so that it can be run
from the command-line.  It also demonstrates the features of the API
and serves as a test program for all the features.

The program is written to be portable, so it should be sufficient to
copy these files into your project and compile them with your C compiler
of choice.

`Makefile.gnu` is a makefile for GNU Make that can build with either GCC
or clang.

Makefiles are provided for some other specific platforms, as described
below.

## MS-DOS

`MAKEFILE.TCC` for Borland Turbo C (v2.01).

At the top of the makefile, set the `tc_path` variable to where Turbo
C is installed. You can then use the command `make -fMAKEFILE.TCC`
to compile it (_note there's no space after the `-f`_).

`MAKEFILE.WAT` for Watcom C++ (9.0).

Run it like so: `wmake /f MAKEFILE.WAT`

I've only used both under [DOSBox][].

[DOSBox]: http://www.dosbox.com

## Amiga

`makefile.azc` is for building on Aztec C (5.0a) on an Amiga 500.

Use the command line `make -f makefile.azc` to build it.

I followed this video's instructions to get an emulated
Amiga 500 environment configured for developing with Aztec C
<https://youtu.be/UwKPB9Kz9rE>

`makefile.vbcc` is for cross-compiling with VBCC. This video
explains how to set up a VBCC environment: <https://youtu.be/vFV0oEyY92I>

# TODO

API functions that rely on `FILE*` arguments should be reconsidered so
that it could be used where filesystems are unavailable:

* There ought to be variants of the `w_save_bytecode()` and `w_load_bytecode()` 
  that take custom output functions so that you're not limited to where you can
  write and read the bytecode to.
* I'm very tempted to use something like [shoco][] to compress the string
  literals in the bytecode. It does have a problem that if you just write the
  compressed strings to the "ROM" you're going to have to decompress them 
  whenever you need them.

[shoco]: https://github.com/Ed-von-Schleck/shoco

# Documentation

The default makefile has a `docs` target. Run `make docs` to generate
`docs.md.html`.

The makefile uses Awk to extract comments formatted like `/** comment */`
from the source code, and then adds [Markdeep][] tags to the end of the
file which will format the document when viewed in a browser.

[Markdeep]: https://casual-effects.com/markdeep/

# See Also

* [Sneklang](https://sneklang.org/) - _Python-inspired language for
  embedded systems_ which is a more ambitious project than WTS.
* [C Portability Lessons from Weird Machines][weird-machines] talks
  about some of the issues I encountered with the 68000 when I tried to
  port it to Amiga.
* Bob Nystrom's [lisp2-gc](https://github.com/munificent/lisp2-gc)
  taught me how a mark-compact garbage collector works.
  * See also his [Jasic](https://github.com/munificent/jasic) BASIC
    interpreter in Java that partially inspired this one.
* <https://github.com/slviajero/tinybasic> - A small BASIC interpreter
  for embedded devices, based on the original [TinyBASIC][] from
  DrDobbs' Journal.

[weird-machines]: https://begriffs.com/posts/2018-11-15-c-portability.html
[TinyBASIC]: https://en.wikipedia.org/wiki/Tiny_BASIC
