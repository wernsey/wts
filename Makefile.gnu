CC ?= gcc

EXECUTABLE ?= wts

thisfile = $(word $(words $(MAKEFILE_LIST)),$(MAKEFILE_LIST))

CFLAGS=-Wall -Wextra -pedantic -I include
#CFLAGS += -std=c89
LDFLAGS=

# Add your source files here:
SOURCES=src/wts.c src/main.c src/io.c
OBJECTS=$(SOURCES:src/%.c=%.o)

ifeq ($(OS),Windows_NT)
  EXECUTABLE:=$(EXECUTABLE).exe
endif

ifeq ($(BUILD),debug)
# Debug
CFLAGS += -O0 -g3
LDFLAGS +=
else
# Release mode
CFLAGS +=-O2 -DNDEBUG
LDFLAGS += -s
endif

all: $(EXECUTABLE) docs ## Builds the executable and docs

debug: ## Builds a debug version
	@make -f $(thisfile) $(MAKEFLAGS) BUILD=debug --no-print-directory

$(EXECUTABLE): $(OBJECTS)
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

wts.o: src/wts.c include/wts.h
main.o: src/main.c include/wts.h
io.o: src/io.c include/wts.h include/seqio.h

docs: docs.md.html ## Generates documentation

docs.md.html : include/wts.h src/wts.c src/main.c src/io.c
	@echo $@
	@echo '<meta charset="utf-8">' > $@
	@awk '/\/\*\*/{sub(/\/\*\*[[:space:]]*/,"");incomment=1} incomment && /\*\//{incomment=0;sub(/[[:space:]]*\*\/.*/,"");print} incomment && /^[[:space:]]*\*/{sub(/^[[:space:]]*\*[[:space:]]?/,""); print}' $^ >> $@
	@echo '<!-- Markdeep: --><style class="fallback">body{visibility:hidden;white-space:pre;font-family:monospace}</style>' >> $@
	@echo '<script>markdeepOptions={tocStyle:"auto"};</script>' >> $@
	@echo '<script src="https://morgan3d.github.io/markdeep/latest/markdeep.min.js" charset="utf-8"></script>' >> $@
	@echo '<script>window.alreadyProcessedMarkdeep||(document.body.style.visibility="visible")</script>' >> $@

.PHONY : clean deps fixdos split help

deps: ## Generates a list of dependencies for the Makefile
	$(CC) -MM -I include $(SOURCES)

# The DOS compiler has a lot of trouble with
# \n line endings, so this target fixes those
fixdos: ## Replaces \n in the source with \r\n for MS-DOS
	unix2dos src/*.c include/*.h

split: src/wts.c extra/split.awk | splits ## Splits src/wts.c into separate files
	awk -f extra/split.awk src/wts.c
	cp extra/Makefile.splits splits/Makefile

splits:
	mkdir -p $@

clean:
	-rm -f *.o $(EXECUTABLE)
	-rm -f docs.md.html
	-rm -rf splits

help: ## Displays this help message
	@grep -E '^[a-zA-Z_-]+:.*?## .*$$' $(MAKEFILE_LIST) | sort | awk 'BEGIN {FS = ":.*?## "}; {printf "\033[36m%-10s\033[0m %s\n", $$1, $$2}'
