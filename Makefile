APP := build/CodigoDaBiblia.app
BIN := $(APP)/Contents/MacOS/CodigoDaBiblia
CC := clang
CFLAGS := -std=c11 -Wall -Wextra -O2
LDFLAGS := -framework Cocoa -lobjc

all: $(BIN)

$(BIN): src/main.c src/torah_embedded.h Info.plist
	mkdir -p $(APP)/Contents/MacOS
	cp Info.plist $(APP)/Contents/Info.plist
	$(CC) $(CFLAGS) src/main.c -o $(BIN) $(LDFLAGS)

run: $(BIN)
	open $(APP)

clean:
	rm -rf build

.PHONY: all run clean
