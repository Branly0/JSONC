# JSONC Compiler - Group 10 (T10)
#
# Targets:
#   make         build build/jsonc
#   make test    build, then run tests/run_tests.sh over tests/valid and tests/invalid
#   make debug   clean rebuild with -O0 -g3 and Bison parser tracing compiled in
#   make clean   remove build/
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

# -D_POSIX_C_SOURCE: strict -std=c11 hides POSIX functions such as fileno()
# (called by the flex-generated scanner) and strdup(); GCC 14+ makes the
# resulting implicit declarations a hard error.
CFLAGS ?= -O0
CFLAGS += -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -g -Iinclude -I$(BUILD) $(EXTRA_CFLAGS)
BISONFLAGS ?=

# Hand-written C sources in src/ (anything except the .l/.y inputs).
C_SRCS   := $(wildcard src/*.c)
GEN_SRCS := $(BUILD)/parser.c $(BUILD)/lexer.c
OBJS     := $(patsubst src/%.c,$(BUILD)/%.o,$(C_SRCS)) $(GEN_SRCS:.c=.o)


.PHONY: all clean test debug unit

all: $(TARGET)

unit: $(BUILD)/test_ast $(BUILD)/check_ast $(BUILD)/test_lexer
	./$(BUILD)/test_ast > $(BUILD)/test_ast.actual
	./$(BUILD)/check_ast
	bash tests/unit/test_lexer.sh

$(BUILD)/test_ast: tests/unit/test_ast.c $(BUILD)/ast.o | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $^

$(BUILD)/check_ast: tests/unit/check_ast.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $<

$(BUILD)/test_lexer: tests/unit/test_lexer.c $(BUILD)/lexer.o $(BUILD)/parser.o $(BUILD)/ast.o | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $^


$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

# Bison: produces the parser and the token header the lexer needs.
$(BUILD)/parser.c: src/parser.y | $(BUILD)
	$(BISON) $(BISONFLAGS) -Wall --defines=$(BUILD)/parser.h -o $(BUILD)/parser.c $<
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

debug:
	$(MAKE) clean
	$(MAKE) all EXTRA_CFLAGS="-g3 -DJSONC_DEBUG" BISONFLAGS="--debug"

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
