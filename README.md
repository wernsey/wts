# WTS - What The Script!?

A very simple scripting language for simple/old computers.

## TODO

Maybe `w_debug_info` should be removed and line number information always added.

## Documentation

Run this Awk command to get a Markdown file:

```
$ awk '/\/\*\*/{sub(/\/\*\*[[:space:]]*/,"");incomment=1} incomment && /\*\//{incomment=0;sub(/\*\/.*/,"");print} incomment && /^[[:space:]]*\*/{sub(/^[[:space:]]*\*[[:space:]]*/,""); print}' wts.h > docs.md
```

Then you can add [Markdeep][markdeep] support by adding the following to the bottom of `docs.md` and saving the result as `docs.md.html`

```
<!-- Markdeep: --><style class="fallback">body{visibility:hidden;white-space:pre;font-family:monospace}</style><script src="markdeep.min.js" charset="utf-8"></script><script src="https://morgan3d.github.io/markdeep/latest/markdeep.min.js" charset="utf-8"></script><script>window.alreadyProcessedMarkdeep||(document.body.style.visibility="visible")</script>
```

[markdeep]: https://casual-effects.com/markdeep/

## See Also

* [Sneklang](https://sneklang.org/) - _Python-inspired language for embedded systems_ which is a more ambitious project than WTS.
* [C Portability Lessons from Weird Machines](https://begriffs.com/posts/2018-11-15-c-portability.html) talks about some of the issues I encountered with the 68000 when I tried to port it to Amiga.

