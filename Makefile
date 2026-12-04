# ==============================================================
# Emu16: 16-bit CPU emulator and assembler
#
#   make            build bin/emu16 and bin/emu16asm
#   make test       build and run every test
#   make demo       write all assignment output to output/
#   make dist       create dist/220_Sim16.zip for submission
#   make distcheck  unzip dist/220_Sim16.zip in a temp folder and run
#                   make, make test, and make demo there
#   make clean      remove bin/, build/, and output/
#
# Needs only a C11 compiler and make. Use another compiler with
#   make CC=gcc   or   make CC=clang
# ==============================================================

CC      = cc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -O1 -g -Iinclude -MMD -MP

BUILD   = build
OBJ     = $(BUILD)/obj
EMU     = bin/emu16
ASM     = bin/emu16asm

CORE_SRCS = src/isa_table.c \
            src/emulator/memory.c \
            src/emulator/bus.c \
            src/emulator/alu.c \
            src/emulator/cpu.c \
            src/emulator/loader.c \
            src/emulator/display.c \
            src/emulator/views.c
ASMLIB_SRCS = src/isa_table.c \
              src/assembler/lexer.c \
              src/assembler/assembler.c

obj = $(patsubst %.c,$(OBJ)/%.o,$(1))

CORE_OBJS   = $(call obj,$(CORE_SRCS))
ASMLIB_OBJS = $(call obj,$(ASMLIB_SRCS))
BOTH_OBJS   = $(sort $(CORE_OBJS) $(ASMLIB_OBJS))

TESTS = bin/test_alu bin/test_memory bin/test_cpu bin/test_assembler \
        bin/test_display bin/test_programs

.DEFAULT_GOAL := all
.PHONY: all test demo dist distcheck sanitize docker-check clean

all: $(EMU) $(ASM)

$(EMU): $(CORE_OBJS) $(call obj,src/main.c)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $^

$(ASM): $(ASMLIB_OBJS) $(call obj,src/assembler/asm_main.c)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $^

$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

-include $(shell find $(OBJ) -name '*.d' 2>/dev/null)

# ── Tests ─────────────────────────────────────────────────────
bin/test_alu: $(call obj,tests/test_alu.c src/emulator/alu.c)
bin/test_memory: $(call obj,tests/test_memory.c src/emulator/memory.c src/emulator/bus.c)
bin/test_cpu: $(call obj,tests/test_cpu.c) $(CORE_OBJS)
bin/test_assembler: $(call obj,tests/test_assembler.c) $(ASMLIB_OBJS)
bin/test_display: $(call obj,tests/test_display.c) $(CORE_OBJS)
bin/test_programs: $(call obj,tests/test_programs.c) $(BOTH_OBJS)

$(TESTS):
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $^

C_EXPECT = "add:      a = 5, b = 7, sum = 12" \
           "multiply: a = 6, b = 7, product = 42" \
           "recursive multiply: 6 x 3 = 18"

test: all $(TESTS)
	@mkdir -p $(BUILD)/test
	@echo ""; status=0; \
	for t in $(TESTS); do ./$$t || status=1; done; \
	$(CC) -std=c11 -Wall -Wextra -Werror -o $(BUILD)/test/add-c examples/cpu_design/add.c && \
	$(CC) -std=c11 -Wall -Wextra -Werror -o $(BUILD)/test/multiply-c examples/cpu_design/multiply.c && \
	$(CC) -std=c11 -Wall -Wextra -Werror -o $(BUILD)/test/rmul-c \
	    examples/program_layout/main.c examples/program_layout/recursive_multiply.c || status=1; \
	out=$$($(BUILD)/test/add-c; $(BUILD)/test/multiply-c; $(BUILD)/test/rmul-c); \
	ok=1; for want in $(C_EXPECT); do \
	    echo "$$out" | grep -qxF "$$want" || { echo "  FAIL  C program output missing: $$want"; ok=0; }; \
	done; \
	if [ $$ok -eq 1 ]; then echo "C originals         3/3    print 12, 42, 18"; else status=1; fi; \
	echo ""; \
	if [ $$status -eq 0 ]; then echo "ALL TESTS PASSED"; \
	else echo "SOME TESTS FAILED"; fi; \
	exit $$status

# ── Assignment output ─────────────────────────────────────────
CPU_DIR    = examples/cpu_design
LAYOUT_DIR = examples/program_layout
DATA3      = --ram 0x0000:6

demo: all
	@mkdir -p output $(BUILD)/examples $(BUILD)/c
	./$(EMU) isa > output/isa.txt
	./$(ASM) -l $(CPU_DIR)/add.asm      $(BUILD)/examples/add.bin      > output/add-listing.txt
	./$(ASM) -l $(CPU_DIR)/multiply.asm $(BUILD)/examples/multiply.bin > output/multiply-listing.txt
	./$(ASM) -l $(CPU_DIR)/power.asm    $(BUILD)/examples/power.bin    > output/power-listing.txt
	./$(ASM) -l $(LAYOUT_DIR)/recursive_multiply.asm $(BUILD)/examples/recursive_multiply.bin \
	    > output/recursive_multiply-listing.txt
	./$(EMU) step $(CPU_DIR)/add.mc $(DATA3) \
	    --name 0x0000=a --name 0x0002=b --name 0x0004=sum > output/add-steps.txt
	./$(EMU) step $(CPU_DIR)/multiply.mc $(DATA3) \
	    --name 0x0000=a --name 0x0002=b --name 0x0004=product > output/multiply-steps.txt
	./$(EMU) step $(CPU_DIR)/power.mc --ram 0x0000:2 \
	    --name 0x0000=result > output/power-steps.txt
	./$(EMU) layout $(LAYOUT_DIR)/recursive_multiply.mc --call multiply --args 2 \
	    --name 0x0000=result > output/recursive_multiply-layout.txt
	$(CC) -std=c11 -Wall -Wextra -o $(BUILD)/c/add      $(CPU_DIR)/add.c
	$(CC) -std=c11 -Wall -Wextra -o $(BUILD)/c/multiply $(CPU_DIR)/multiply.c
	$(CC) -std=c11 -Wall -Wextra -o $(BUILD)/c/recursive_multiply \
	    $(LAYOUT_DIR)/main.c $(LAYOUT_DIR)/recursive_multiply.c
	@{ echo "Host C programs (the originals before hand translation):"; \
	   ./$(BUILD)/c/add; ./$(BUILD)/c/multiply; ./$(BUILD)/c/recursive_multiply; \
	} > output/c-programs.txt
	@echo ""
	@echo "Wrote output/: isa.txt, add-steps.txt, multiply-steps.txt, power-steps.txt,"
	@echo "recursive_multiply-layout.txt, c-programs.txt, and *-listing.txt"

# ── Submission zip ────────────────────────────────────────────
DIST_NAME  = 220_Sim16
DIST_ITEMS = README.md Makefile .gitignore include src tests examples docs

dist:
	@rm -rf $(BUILD)/dist && mkdir -p $(BUILD)/dist/$(DIST_NAME) dist
	cp -R $(DIST_ITEMS) $(BUILD)/dist/$(DIST_NAME)/
	rm -rf $(BUILD)/dist/$(DIST_NAME)/docs/report
	find $(BUILD)/dist/$(DIST_NAME) \( -name '.DS_Store' -o -name '*.o' -o -name '*.d' \) -delete
	rm -f dist/$(DIST_NAME).zip
	cd $(BUILD)/dist && zip -qr ../../dist/$(DIST_NAME).zip $(DIST_NAME)
	@echo "Created dist/$(DIST_NAME).zip"

distcheck: dist
	rm -rf $(BUILD)/distcheck && mkdir -p $(BUILD)/distcheck
	cd $(BUILD)/distcheck && unzip -q ../../dist/$(DIST_NAME).zip
	$(MAKE) -C $(BUILD)/distcheck/$(DIST_NAME) all test demo
	@echo "distcheck passed: the zip builds, tests, and produces output from a clean copy"

# ── Memory checks (optional, for the team) ────────────────────
# sanitize: rebuild with AddressSanitizer + UndefinedBehaviorSanitizer and
#           run all tests and the demo. Any memory error stops with a report.
#           Works on Linux. On macOS 26 the Apple clang 17 ASan runtime hangs
#           before main() starts, so use docker-check there.
# docker-check: run build, tests, sanitizers, and Valgrind in a Linux
#           container (needs Docker).
SAN_FLAGS = -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

sanitize:
	@if [ "$$(uname)" = Darwin ]; then \
	    echo "make sanitize: the macOS AddressSanitizer runtime hangs before main()"; \
	    echo "on this toolchain. Run 'make docker-check' instead (needs Docker)."; \
	    exit 1; fi
	$(MAKE) clean
	ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1 \
	    $(MAKE) test demo CFLAGS="$(CFLAGS) $(SAN_FLAGS)"
	$(MAKE) clean
	@echo "sanitize passed: no memory or undefined-behavior errors"

DOCKER_IMAGE = gcc:14

docker-check:
	docker run --rm -v "$(CURDIR)":/src:ro $(DOCKER_IMAGE) sh -c '\
	    set -e; cp -R /src /work; cd /work; rm -rf bin build output dist; \
	    apt-get update -qq >/dev/null && apt-get install -y -qq valgrind zip unzip >/dev/null; \
	    gcc --version | head -1; \
	    make CC=gcc test; \
	    make CC=gcc sanitize; \
	    make CC=gcc all bin/test_programs; \
	    for p in examples/cpu_design/add.mc examples/cpu_design/multiply.mc \
	             examples/cpu_design/power.mc examples/program_layout/recursive_multiply.mc; do \
	        valgrind -q --error-exitcode=9 --leak-check=full ./bin/emu16 step $$p > /dev/null; \
	        valgrind -q --error-exitcode=9 --leak-check=full ./bin/emu16 layout $$p > /dev/null; \
	    done; \
	    valgrind -q --error-exitcode=9 --leak-check=full ./bin/emu16asm \
	        examples/program_layout/recursive_multiply.asm build/recursive_multiply.bin > /dev/null; \
	    valgrind -q --error-exitcode=9 --leak-check=full ./bin/test_programs > /dev/null; \
	    echo "valgrind: no errors"; \
	    make CC=gcc distcheck; \
	    echo "docker-check passed"'

clean:
	rm -rf bin $(BUILD) output
