# Збірка з терміналу (альтернатива Xcode):  make && ./build/Lab5
FREERTOS_KERNEL ?= $(HOME)/FreeRTOS/FreeRTOS/Source
BIN      := build/Lab5
CFLAGS   := -g -O0 -Wall $(EXTRA) -Isrc -I$(FREERTOS_KERNEL) -I$(FREERTOS_KERNEL)/include \
            -I$(FREERTOS_KERNEL)/portable/ThirdParty/GCC/Posix \
            -I$(FREERTOS_KERNEL)/portable/ThirdParty/GCC/Posix/utils
SRC      := src/main.c src/freertos_kernel.c

$(BIN): $(SRC) src/FreeRTOSConfig.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SRC) -pthread -o $@

run: $(BIN)
	./$(BIN)

clean:
	rm -rf build

.PHONY: run clean
