# JSONC Compiler - Group 10 (T10)
#
# Targets:
#   make           build build/jsonc (optimised with -O2, debug symbols with -g)
#   make test      build, then run tests/run_tests.sh over every test folder
#   make memcheck  like "make test", but every run goes through valgrind
#   make debug     clean rebuild with -O0 -g3 and Bison parser tracing compiled in
#                  (run with JSONC_TRACE=1 to see every shift and reduce)
#   make clean     remove build/
#
# All generated files (flex/bison output, objects, the binary) go into build/,
# so src/ only ever contains hand-written sources.

# Use gcc unless CC is set on the command line or in the environment
# (make's built-in default for CC is "cc", so "CC ?= gcc" would never apply).
ifeq ($(origin CC),default)
CC := gcc
endif
FLEX   ?= flex
BISON  ?= bison

BUILD  := build
TARGET := $(BUILD)/jsonc

# -O2 -g: fast code that can still be debugged; "make debug" switches to -O0
# (EXTRA_CFLAGS comes last, and the last -O wins).
# -D_POSIX_C_SOURCE: strict -std=c11 hides POSIX functions such as fileno()
# (called by the flex-generated scanner) and strdup(); GCC 14+ makes the
# resulting implicit declarations a hard error.
CFLAGS ?= -O2
CFLAGS += -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -g -Iinclude -I$(BUILD) $(EXTRA_CFLAGS)
BISONFLAGS ?=
LDLIBS     := -lm

# Hand-written C sources in src/ (anything except the .l/.y inputs).
C_SRCS   := $(wildcard src/*.c)
GEN_SRCS := $(BUILD)/parser.c $(BUILD)/lexer.c
OBJS     := $(patsubst src/%.c,$(BUILD)/%.o,$(C_SRCS)) $(GEN_SRCS:.c=.o)

.PHONY: all clean test memcheck debug

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

# Bison: produces the parser and the token header the lexer needs.
# build/parser.output describes the LALR(1) automaton: every state with its
# items and lookaheads, and the conflicts that precedence declarations solved.
$(BUILD)/parser.c: src/parser.y | $(BUILD)
	$(BISON) $(BISONFLAGS) -Wall --defines=$(BUILD)/parser.h -o $(BUILD)/parser.c \
	    --report=states,itemsets,lookaheads,solved --report-file=$(BUILD)/parser.output $<
$(BUILD)/parser.h: $(BUILD)/parser.c ;

# Flex: produces the scanner.
$(BUILD)/lexer.c: src/lexer.l | $(BUILD)
	$(FLEX) -o $@ $<

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/%.o: $(BUILD)/%.c
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

# Every object may include the generated token header, so generate it first.
$(OBJS): $(BUILD)/parser.h

$(BUILD):
	mkdir -p $@

test: $(TARGET)
	bash tests/run_tests.sh $(TARGET)

memcheck: $(TARGET)
	bash tests/run_tests.sh --memcheck $(TARGET)

debug:
	$(MAKE) clean
	$(MAKE) all EXTRA_CFLAGS="-O0 -g3 -DJSONC_DEBUG" BISONFLAGS="--debug"

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
