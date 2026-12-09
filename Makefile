CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter

EZ_SRC := src/main.c src/util.c src/lexer.c src/parser.c src/check.c src/codegen.c
EZ_OBJ := $(EZ_SRC:src/%.c=build/%.o)
RUNTIME := runtime/ezrt.h runtime/ezrt.c

all: ez

build:
	@mkdir -p build

build/embed: tools/embed.c | build
	$(CC) $(CFLAGS) -o $@ $<

build/embedded.h: build/embed $(RUNTIME)
	./build/embed $(RUNTIME) > $@

build/embed_lessons: tools/embed_lessons.c | build
	$(CC) $(CFLAGS) -o $@ $<

build/lessons.h: build/embed_lessons docs/lessons/manifest.tsv $(wildcard docs/lessons/*.md) | build
	./build/embed_lessons docs/lessons/manifest.tsv docs/lessons > $@.tmp.$$$$ && mv $@.tmp.$$$$ $@

build/%.o: src/%.c src/ez.h build/embedded.h build/lessons.h | build
	$(CC) $(CFLAGS) -Ibuild -Isrc -c -o $@ $<

ez: $(EZ_OBJ)
	$(CC) $(CFLAGS) -o $@ $(EZ_OBJ) -lm

test: ez
	./tests/run.sh

bench: ez
	./bench/run.sh

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share/ez-lang
DESTDIR ?=

install: ez
	install -d "$(DESTDIR)$(BINDIR)"
	install -m 755 ez "$(DESTDIR)$(BINDIR)/ez"
	install -d "$(DESTDIR)$(DATADIR)/examples"
	install -m 644 examples/*.ez "$(DESTDIR)$(DATADIR)/examples/"
	install -m 644 LICENSE "$(DESTDIR)$(DATADIR)/LICENSE"
	install -m 644 README.md "$(DESTDIR)$(DATADIR)/README.md"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/ez"
	rm -rf "$(DESTDIR)$(DATADIR)"

clean:
	rm -rf build ez

.PHONY: all test bench install uninstall clean
