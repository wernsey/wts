CC ?= gcc
AWK ?= awk

EXECUTABLE ?= wts

CFLAGS=-Wall -Wextra -pedantic -I include
#CFLAGS += -std=c89
LDFLAGS=

# Add your source files here:
SOURCES=src/wts.c src/main.c src/io.c
OBJECTS=$(SOURCES:src/%.c=%.o)

.SILENT:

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
	$(MAKE) BUILD=debug --no-print-directory

$(EXECUTABLE): $(OBJECTS)
	echo $@
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

%.o: src/%.c
	echo $@
	$(CC) $(CFLAGS) -c $< -o $@

# run `make deps` to update this list
wts.o: src/wts.c include/wts.h
main.o: src/main.c include/wts.h
io.o: src/io.c include/wts.h include/seqio.h

deps: ## Generates a list of dependencies for the Makefile
	$(CC) -MM -I include $(SOURCES)

docs: wts.html README.html ## Generates documentation

wts.html : extra/d.awk include/wts.h src/wts.c src/main.c src/io.c
	echo $@
	$(AWK) -vTitle="WTS Manual" -f extra/d.awk $(filter-out extra/d.awk, $^) > $@

README.html: README.md extra/d.awk
	echo $@
	$(AWK) -f extra/d.awk -vClean=1 $< > $@

# Eh, you don't actually need the filter-out above ^^^

.PHONY : clean deps fixdos split help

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
	-rm -f wts.html
	-rm -rf splits

help: ## Displays this help message
	@grep -E '^[a-zA-Z_-]+:.*?## .*$$' $(MAKEFILE_LIST) | sort | awk 'BEGIN {FS = ":.*?## "}; {printf "\033[36m%-10s\033[0m %s\n", $$1, $$2}'
