# Unit tests: `make check` (from the repository root: `make -C tests check`)
# The daemons' sources are compiled with main() renamed so tests can call their functions.
CC      ?= gcc
CFLAGS  ?= -O0 -g -Wall
DEFS     = -DVERSION_STR='"test"' -DCONFIG_LIBNL30
NL       = $(shell pkg-config --cflags --libs libnl-3.0 libnl-genl-3.0) -lnl-route-3
SRC      = ../src
TESTS    = test_wmasterd test_welled test_gelled test_framing
E2E      = test_stream_e2e wmasterd_bin gelled_ctrl_bin

check: $(TESTS) $(E2E)
	@fail=0; for t in $(TESTS); do echo "== $$t"; ./$$t || fail=1; done; \
	echo "== stream end to end"; ./stream_e2e.sh ./wmasterd_bin ./test_stream_e2e ./gelled_ctrl_bin || fail=1; exit $$fail

test_wmasterd: test_wmasterd.c $(SRC)/wmasterd.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -w -Dmain=wmasterd_main -c -o wmasterd.o $(SRC)/wmasterd.c
	$(CC) $(CFLAGS) $(DEFS) -c -o framing.o $(SRC)/framing.c
	$(CC) $(CFLAGS) $(DEFS) -I$(SRC) -c -o hexdump.o $(SRC)/hexdump.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $< wmasterd.o framing.o hexdump.o -lm -lpthread

test_welled: test_welled.c $(SRC)/welled.c $(SRC)/nodes.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -w -Dmain=welled_main $(shell pkg-config --cflags libnl-3.0) -c -o welled.o $(SRC)/welled.c
	$(CC) $(CFLAGS) $(DEFS) -w -c -o nodes.o $(SRC)/nodes.c $(shell pkg-config --cflags libnl-3.0)
	$(CC) $(CFLAGS) $(DEFS) -c -o framing.o $(SRC)/framing.c
	$(CC) $(CFLAGS) $(DEFS) -I$(SRC) -c -o wmclient.o $(SRC)/wmclient.c
	$(CC) $(CFLAGS) $(DEFS) -I$(SRC) -c -o hexdump.o $(SRC)/hexdump.c
	$(CC) $(CFLAGS) $(DEFS) $(shell pkg-config --cflags libnl-3.0) -o $@ $< welled.o nodes.o framing.o wmclient.o hexdump.o $(NL) -lm -lpthread

test_gelled: test_gelled.c $(SRC)/gelled.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -w -Dmain=gelled_main -c -o gelled.o $(SRC)/gelled.c
	$(CC) $(CFLAGS) $(DEFS) -c -o framing.o $(SRC)/framing.c
	$(CC) $(CFLAGS) $(DEFS) -I$(SRC) -c -o wmclient.o $(SRC)/wmclient.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $< gelled.o framing.o wmclient.o -lpng -lcurl -lm -lpthread

test_framing: test_framing.c $(SRC)/framing.c $(SRC)/framing.h minitest.h
	$(CC) $(CFLAGS) -Wextra -o $@ test_framing.c $(SRC)/framing.c

test_stream_e2e: test_stream_e2e.c $(SRC)/framing.c minitest.h
	$(CC) $(CFLAGS) $(DEFS) -o $@ test_stream_e2e.c $(SRC)/framing.c

# the real daemon, for the end-to-end test
wmasterd_bin: $(SRC)/wmasterd.c $(SRC)/framing.c $(SRC)/hexdump.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $(SRC)/wmasterd.c $(SRC)/framing.c $(SRC)/hexdump.c -lm -lpthread

# the real gelled-ctrl, for the end-to-end test
gelled_ctrl_bin: $(SRC)/gelled-ctrl.c $(SRC)/framing.c $(SRC)/hexdump.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $(SRC)/gelled-ctrl.c $(SRC)/framing.c $(SRC)/hexdump.c $(shell pkg-config --cflags --libs glib-2.0)

clean:
	rm -f $(TESTS) $(E2E) *.o

.PHONY: check clean
