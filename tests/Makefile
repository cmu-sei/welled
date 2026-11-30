# Unit tests: `make check` (from the repository root: `make -C tests check`)
# The daemons' sources are compiled with main() renamed so tests can call their functions.
CC      ?= gcc
CFLAGS  ?= -O0 -g -Wall
DEFS     = -DVERSION_STR='"test"' -DCONFIG_LIBNL30
NL       = $(shell pkg-config --cflags --libs libnl-3.0 libnl-genl-3.0) -lnl-route-3
SRC      = ../src
TESTS    = test_wmasterd test_welled test_gelled test_framing

check: $(TESTS)
	@fail=0; for t in $(TESTS); do echo "== $$t"; ./$$t || fail=1; done; exit $$fail

test_wmasterd: test_wmasterd.c $(SRC)/wmasterd.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -w -Dmain=wmasterd_main -c -o wmasterd.o $(SRC)/wmasterd.c
	$(CC) $(CFLAGS) $(DEFS) -c -o framing.o $(SRC)/framing.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $< wmasterd.o framing.o -lm -lpthread

test_welled: test_welled.c $(SRC)/welled.c $(SRC)/nodes.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -w -Dmain=welled_main $(shell pkg-config --cflags libnl-3.0) -c -o welled.o $(SRC)/welled.c
	$(CC) $(CFLAGS) $(DEFS) -w -c -o nodes.o $(SRC)/nodes.c $(shell pkg-config --cflags libnl-3.0)
	$(CC) $(CFLAGS) $(DEFS) -c -o framing.o $(SRC)/framing.c
	$(CC) $(CFLAGS) $(DEFS) $(shell pkg-config --cflags libnl-3.0) -o $@ $< welled.o nodes.o framing.o $(NL) -lm -lpthread

test_gelled: test_gelled.c $(SRC)/gelled.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -w -Dmain=gelled_main -c -o gelled.o $(SRC)/gelled.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $< gelled.o -lpng -lcurl -lm -lpthread

test_framing: test_framing.c $(SRC)/framing.c $(SRC)/framing.h minitest.h
	$(CC) $(CFLAGS) -Wextra -o $@ test_framing.c $(SRC)/framing.c

clean:
	rm -f $(TESTS) *.o

.PHONY: check clean
