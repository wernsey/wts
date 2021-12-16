# BH-BASIC (v2)

## Runtime memory layout


       +-------------------+ MAX_RAM
       |                   |
       |                   |
       |    Working Mem    |
       |                   |
       |                   |
       +--------|----------+ Work_top
       |        v          |
       |                   |
       |                   |
       |     Free          |
       |                   |
       |                   |
       |        ^          |
       +--------|----------+ Stack_top
       |                   |
       |                   |
       |     Stacks        |
       |                   |
       |                   |
       +-------------------+ Stack_base
       |                   |
       |                   |
       |    Variables      |
       |                   |
       +-------------------+ 0x0000

### Working memory

The _Working Memory_ area is for intermediate results of string expressions.

For example, if `A$` is `"hello"` and `B$` is `"world"` then the statement

    LET C$ = A$ + " " + B$

would need space to store the result of the first concatenation (`"hello "`) and then
the second concatenation (`"hello world"`) before that is copied into `C$`'s storage.

Space in the working memory area can be allocated by simply subtracting the number of
bytes from `Work_top`.

The working memory can be cleared at the end of each statement by simply resetting
`Work_top` to `MAX_RAM`. That is what the `I_EOS` (_end-of-statement_) instruction is for.

### Stack space

**Scratch all of the below: I think it will be simpler to just have the stacks separate in a `B_Runtime struct`**

_(although, having the arithmetic stack in the runtime memory may have some benefits...)_

I need these stacks:

 * The main stack for doing arithmetic and where function parameters are pushed.
 * one for storing the return address for `GOSUB`s (the _GOSUB Stack_), and
 * one for storing the return address for `FOR ... NEXT` statements (the _FOR Stack_).
   * (unfortunately for these old school BASICs you need a stack because you might have a FOR, then a GOTO somewhere and then a NEXT and have no idea where you came from if you try to compile around it)

My current plan is to have the FOR and GOSUB stacks at the bottom of the stack space, with fixed sizes. These sizes will determine the maximum number of nested gosubs and for loops; I think 8 should be enough - if you're going to have more nested loops than those it might be a good idea to reconsider your design. The arithmetic stack can be above them and can grow as large as the Free space allows in principle.

(In theory, if the FOR or GOSUB stacks become full, you can make them larger by doing a `memmove()` of the stacks above them, but I won't do it for the initial versions)

If `Work_top` and `Stack_top` cross, then you are out of memory and it's a runtime error.
You'll have to simplify your program, or if possible, increase `MAX_RAM`.

