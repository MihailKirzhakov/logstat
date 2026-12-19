BUILD   := build
BIN     := $(BUILD)/logstat

SRC     := src/main.c src/files.c src/logparse.c src/strmap.c src/worker.c
OBJ     := $(SRC:%.c=$(BUILD)/%.o)

CC      ?= cc
CFLAGS  ?= -O2 -g
override CFLAGS   += -Wall -Wextra -Wpedantic -std=c11 -pthread
override CPPFLAGS += -D_XOPEN_SOURCE=700 -D_FILE_OFFSET_BITS=64 -MMD -MP
override LDFLAGS  += -pthread

.PHONY: all clean check

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

check: $(BIN)
	./tests/check.sh $(BIN)

clean:
	rm -rf $(BUILD)

-include $(OBJ:.o=.d)
