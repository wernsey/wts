ifeq ($(COMPILER),clang)
CC=clang
else
CC=gcc
endif

thisfile = $(word $(words $(MAKEFILE_LIST)),$(MAKEFILE_LIST))

CFLAGS=-Wall -Wextra -std=c89
LDFLAGS=

# Add your source files here:
SOURCES=wts.c main.c getopt.c io.c
OBJECTS=$(SOURCES:.c=.o)

EXECUTABLE=wts

ifeq ($(OS),Windows_NT)
  EXECUTABLE:=$(EXECUTABLE).exe
endif

ifeq ($(BUILD),debug)
# Debug
CFLAGS += -O0 -g
LDFLAGS +=
else
# Release mode
CFLAGS +=-O2 -DNDEBUG
LDFLAGS += -s
endif

all: $(EXECUTABLE) docs

debug:
	@make -f $(thisfile) BUILD=debug

$(EXECUTABLE): $(OBJECTS)
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

.c.o:
	$(CC) $(CFLAGS) -c $< -o $@

wts.o: wts.c wts.h
main.o: main.c getopt.h wts.h
getopt.o: getopt.c
io.o: io.c seqio.h

docs: docs.md.html

docs.md.html : wts.h wts.c main.c io.c
	@echo Generating docs...
	@echo '<meta charset="utf-8">' > $@
	@awk '/\/\*\*/{sub(/\/\*\*[[:space:]]*/,"");incomment=1} incomment && /\*\//{incomment=0;sub(/[[:space:]]*\*\/.*/,"");print} incomment && /^[[:space:]]*\*/{sub(/^[[:space:]]*\*[[:space:]]?/,""); print}' $^ >> $@
	@echo '<!-- Markdeep: --><style class="fallback">body{visibility:hidden;white-space:pre;font-family:monospace}</style>' >> $@
	@echo '<script>markdeepOptions={tocStyle:"auto"};</script>' >> $@
	@echo '<script src="https://morgan3d.github.io/markdeep/latest/markdeep.min.js" charset="utf-8"></script>' >> $@
	@echo '<script>window.alreadyProcessedMarkdeep||(document.body.style.visibility="visible")</script>' >> $@

.PHONY : clean deps fixdos

deps:
	$(CC) -MM $(SOURCES)

# The DOS compiler has a lot of trouble with
# \n line endings, so this target fixes those
fixdos:
	unix2dos *.c *.h

clean:
	-rm -f *.o $(EXECUTABLE)
	-rm -f docs.md.html
