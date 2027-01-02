# SPDX-License-Identifier: GPL-2.0-only
CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -Wno-unused-parameter -I..
LDFLAGS = -ljansson -lm

LIB      = ../asr_tiny_lib.c
OC_LIB   = ../opencode_select_lib.c
DOUBLES  = test_doubles.c
HEADERS  = test_framework.h test_doubles.h ../asr_tiny_lib.h ../opencode_select_lib.h

TESTS = test_events test_beep test_convert test_runner test_property test_opencode_select test_config

all: $(TESTS)

test_events: test_events.c $(LIB) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_events.c $(LIB) $(LDFLAGS)

test_beep: test_beep.c $(LIB) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_beep.c $(LIB) $(LDFLAGS)

test_convert: test_convert.c $(LIB) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_convert.c $(LIB) $(LDFLAGS)

test_runner: test_runner.c $(LIB) $(DOUBLES) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_runner.c $(LIB) $(DOUBLES) $(LDFLAGS)

test_property: test_property.c $(LIB) $(DOUBLES) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_property.c $(LIB) $(DOUBLES) $(LDFLAGS)

test_opencode_select: test_opencode_select.c $(OC_LIB) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_opencode_select.c $(OC_LIB) $(LDFLAGS) -lcurl

test_config: test_config.c $(LIB) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_config.c $(LIB) $(LDFLAGS)

run: all
	@fail=0; \
	for t in $(TESTS); do \
	    echo "--- $$t ---"; \
	    ./$$t || fail=1; \
	done; \
	exit $$fail

clean:
	rm -f $(TESTS)

.PHONY: all run clean
