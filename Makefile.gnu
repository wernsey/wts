CC ?= gcc

EXECUTABLE ?= wts

thisfile = $(word $(words $(MAKEFILE_LIST)),$(MAKEFILE_LIST))

CFLAGS=-Wall -Wextra -pedantic -I include
LDFLAGS=

#CFLAGS += -std=c89

# Add your source files here:
SOURCES=src/wts.c src/main.c src/io.c

ifeq ($(OS),Windows_NT)
  EXECUTABLE:=$(EXECUTABLE).exe
endif

OBJECTS=$(SOURCES:.c=.o)

ifeq ($(BUILD),debug)
# Debug
CFLAGS += -O0 -g3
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

src/wts.o: src/wts.c include/wts.h
src/main.o: src/main.c include/getopt.h include/wts.h
src/getopt.o: src/getopt.c
src/io.o: src/io.c include/seqio.h

docs: docs.md.html

docs.md.html : include/wts.h src/wts.c src/main.c src/io.c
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
	-rm -f src/*.o $(EXECUTABLE)
	-rm -f docs.md.html
