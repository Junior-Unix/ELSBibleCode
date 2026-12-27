APP := build/ELSBibleCode.app
BIN := $(APP)/Contents/MacOS/ELSBibleCode
CC := clang
CFLAGS := -std=c11 -Wall -Wextra -O2 -pthread
LDFLAGS := -framework Cocoa -lobjc

all: $(BIN)

$(BIN): src/main.c src/torah_embedded.h src/dictionary.h src/constants_digits.h Info.plist assets/AppIcon.icns
	mkdir -p $(APP)/Contents/MacOS $(APP)/Contents/Resources
	cp Info.plist $(APP)/Contents/Info.plist
	cp assets/AppIcon.icns $(APP)/Contents/Resources/AppIcon.icns
	$(CC) $(CFLAGS) src/main.c -o $(BIN) $(LDFLAGS) && codesign --force --deep --sign - $(APP) && touch $(APP)

run: $(BIN)
	open $(APP)

clean:
	rm -rf build

.PHONY: all run clean
