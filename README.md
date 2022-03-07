# WTS - What The Script!?

A very simple scripting language for simple/old computers.

## TODO

Maybe `w_debug_info` should be removed and line number information always added.

API functions that rely on `FILE*` arguments should be reconsidered so that it could be used where filesystems are unavailable:

* Functions like `w_show_info()` and `w_show_variables()` shouldn't take a `FILE*` as argument, but rather a _output function_ and `void *` so that you can have more control over where the output goes.
* Likewise, `w_compile_file()` could be supplemented by a function that takes a _input function_ and `void*` to have more control over where the input comes from.
* Ditto for `w_save_bytecode()` and `w_load_bytecode()`, although those two require `fwrite()` and `fread()` equivalents.

## Documentation

Run this Awk command to get a Markdown file:

```
$ awk '/\/\*\*/{sub(/\/\*\*[[:space:]]*/,"");incomment=1} incomment && /\*\//{incomment=0;sub(/\*\/.*/,"");print} incomment && /^[[:space:]]*\*/{sub(/^[[:space:]]*\*[[:space:]]?/,""); print}' wts.h wts.c > docs.md
```

Then you can add [Markdeep][markdeep] support by adding the following to the bottom of `docs.md` and saving the result as `docs.md.html`

```
<!-- Markdeep: --><style class="fallback">body{visibility:hidden;white-space:pre;font-family:monospace}</style><script src="markdeep.min.js" charset="utf-8"></script><script src="https://morgan3d.github.io/markdeep/latest/markdeep.min.js" charset="utf-8"></script><script>window.alreadyProcessedMarkdeep||(document.body.style.visibility="visible")</script>
```

Or you can do it all in these lines:

```
echo '<meta charset="utf-8">' > docs.md.html
awk '/\/\*\*/{sub(/\/\*\*[[:space:]]*/,"");incomment=1} incomment && /\*\//{incomment=0;sub(/\*\/.*/,"");print} incomment && /^[[:space:]]*\*/{sub(/^[[:space:]]*\*[[:space:]]?/,""); print}' wts.h wts.c >> docs.md.html
echo '<!-- Markdeep: --><style class="fallback">body{visibility:hidden;white-space:pre;font-family:monospace}</style>
<script>markdeepOptions={tocStyle:"auto"};</script>
<script src="https://morgan3d.github.io/markdeep/latest/markdeep.min.js" charset="utf-8"></script>
<script>window.alreadyProcessedMarkdeep||(document.body.style.visibility="visible")</script>' >> docs.md.html
```

[markdeep]: https://casual-effects.com/markdeep/

## See Also

* [Sneklang](https://sneklang.org/) - _Python-inspired language for embedded systems_ which is a more ambitious project than WTS.
* [C Portability Lessons from Weird Machines](https://begriffs.com/posts/2018-11-15-c-portability.html) talks about some of the issues I encountered with the 68000 when I tried to port it to Amiga.

