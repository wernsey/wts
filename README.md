# WTS - What The Script!?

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

> [!WARNING]
> If you have trouble compiling under DOS, it might be the case that
> the line endings have been converted to carriage returns rather than
> carriage return-linefeed pairs when the code was committed to git.
>
> `Makefile.gnu` has a `fixdos` target to convert carriage returns to
> fix the line endings in the source files using the `unix2dos` program.
>
> Run `make -fMakefile.gnu fixdos` to fix it.

[DOSBox]: http://www.dosbox.com

## Amiga

`makefile.vbcc` is for cross-compiling with [VBCC][]. This video
explains how to set up a VBCC environment: <https://youtu.be/vFV0oEyY92I>

At some point it did compile natively in a Amiga 500 environment with Aztec C,
based on instructions in [this video](https://youtu.be/UwKPB9Kz9rE), but that
is now deprecated.

> [!WARNING]
> The `make -f makefile.vbcc debug` build doesn't work anymore. When I try to
> run it in an emulated A500 there's a _stack overflow_ error. I suspect the
> debug build makes the runtime's stack just too big.

[VBCC]: http://sun.hasenbraten.de/vbcc/

# Documentation

The default makefile has a `docs` target. Run `make docs` to generate
`docs.md.html`.

The makefile uses Awk to extract comments formatted like `/** comment */`
from the source code, and then converts it to HTML.

# See Also

* [Sneklang](https://sneklang.org/) - _Python-inspired language for embedded systems_ which
  is a more ambitious project than WTS.
* [C Portability Lessons from Weird Machines][weird-machines] talks
  about some of the issues I encountered with the 68000 when I tried to
  port it to Amiga.
* Bob Nystrom's [lisp2-gc](https://github.com/munificent/lisp2-gc)
  taught me how a mark-compact garbage collector works.
  * See also his [Jasic](https://github.com/munificent/jasic) BASIC
    interpreter in Java that partially inspired this one.
  * He also taught me about Pratt parsing. See below.
* <https://github.com/slviajero/tinybasic> - A small BASIC interpreter
  for embedded devices, based on the original [TinyBASIC][] from
  DrDobbs' Journal.
* Some other small BASIC interpreters
  * <https://codeberg.org/matthilde/mbasic>
  * <https://gist.github.com/pmachapman/661f0fff9814231fde48> -
     The comments say it's from "C Power User's Guide" by Herbert Schildt, 1988.
     I found the book on [the Internet Archive](https://archive.org/details/cpowerusersguide00schi_0/mode/2up).
     The sourcecode is also [here](https://github.com/generalram/cpowerusers/blob/master/CHAP7.C)
* Some resources on Pratt parsers:
  * [Pratt Parsers: Expression Parsing Made Easy ](https://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/) by Munificent
  * He also talks about it in [chapter 17 of Crafting Interpreters](https://craftinginterpreters.com/compiling-expressions.html#a-pratt-parser)
  * <https://dev.to/jrop/pratt-parsing> - has a lot of pseudo code and uses
    the same terminology that Pratt used in his original paper.
  * <https://langdev.stackexchange.com/a/3275> - very thorough explanation.
    Would upvote if I was signed in
  * [Demystifying Pratt Parsers](https://martin.janiczek.cz/2023/07/03/demystifying-pratt-parsers.html)
    Example code in Elm, but nice diagrams
  * [Simple but Powerful Pratt Parsing](https://matklad.github.io/2020/04/13/simple-but-powerful-pratt-parsing.html),
    in Rust, but I wont hold that against it.
  * [On Recursive Descent and Pratt Parsing](https://chidiwilliams.com/posts/on-recursive-descent-and-pratt-parsing)
    also has a concise implementation
  * [Top-Down operator precedence (Pratt) parsing](https://eli.thegreenplace.net/2010/01/02/top-down-operator-precedence-parsing)
    on Eli Bendersky's blog
  * The Fredrik Lundh article he cites is now here:
    [Simple Top-Down Parsing in Python](https://11l-lang.org/archive/simple-top-down-parsing/)

[weird-machines]: https://begriffs.com/posts/2018-11-15-c-portability.html
[TinyBASIC]: https://en.wikipedia.org/wiki/Tiny_BASIC
