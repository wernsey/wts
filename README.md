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

The default `Makefile` can build with either GCC or clang.

Makefiles are provided for some other specific platforms, as described
below.

## MS-DOS

`MAKEFILE.TCC` for Borland Turbo C (v2.01).

At the top of the makefile, set the `tc_path` variable to where Turbo
C is installed. You can then use the command `make -fMAKEFILE.TCC`
to compile it (_note there's no space after the `-f`_).

I've only used it under [DOSBox][].

[DOSBox]: http://www.dosbox.com

## Amiga

`makefile.azc` is for building on Aztec C (5.0a) on an Amiga 500.

Use the command line `make -f makefile.azc` to buid it.

I followed this video's instructions to get an emulated
Amiga 500 environment configured for developing with Aztec C
<https://youtu.be/UwKPB9Kz9rE>

# TODO

Maybe `w_debug_info` could be removed and line number information always
added. WTS currently allows you to omit it because the line numbers add
quite a bit of overhead to the compiled bytecode.

You should be able to call `w_gosub()` recursively. At the moment you
can't because it sets the stack pointer to 0 when it starts.

API functions that rely on `FILE*` arguments should be reconsidered so
that it could be used where filesystems are unavailable:

* Functions like `w_show_info()` and `w_show_variables()` shouldn't
  take a `FILE*` as argument, but rather an _output function_ and `void *`
  so that you can have more control over where the output goes.
* Likewise, `w_compile_file()` could be supplemented by a function that
  takes a _input function_ and `void*` to have more control over where
  the input comes from.
* Ditto for `w_save_bytecode()` and `w_load_bytecode()`, although those
  two require `fwrite()` and `fread()` equivalents.

The **caveat** of `w_as_string()` could maybe be eliminated by changing
the implementation like so:

```c
const char *w_as_string(W_runtime *rt, W_value *val, char buffer[32]) {
	if(val->type == WV_NUM) {
		snprintf(buffer, sizeof buffer, "%d", val->v.n);
		return buffer;
	}
	return CHAR_PTR(val->v.sp);
}
```

Don't do it too hastily: There might be other cases where a garbage collection
could move the string around in the RAM that I haven't considered yet, like
a call to `w_return_string()` (though I think in that case you'd already have
consumed your string).

(If I were to do this, I ought to remove the conversion from `w_as_number()`
as well, so that the value stays a string, but I just return the `atoi()`-ed
value of it.)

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

[weird-machines]: https://begriffs.com/posts/2018-11-15-c-portability.html

