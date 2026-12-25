# make -j4 test   sanitizer build of the rule tests and fuzzing, optimised build for the level solutions
# make bench      timings
OUT ?= /tmp/grainfall
WARN = -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation
SRC = test.c ../Engine/sand.c
DEP = $(SRC) ../Engine/sand.h ../Engine/levels.inc ../Engine/town.inc
PARTS = conservation rules fuzz people city0 city1 city2 city3 city4 city5 city6 city7 city8 city9
LEVELS = 1 2 3 4 5 6 7 8 9 10 11 12

test: $(PARTS:%=part-%) $(LEVELS:%=level-%)
part-%: $(OUT)/safe
	$(OUT)/safe $*
level-%: $(OUT)/fast
	$(OUT)/fast $*
bench: $(OUT)/fast
	$(OUT)/fast bench

$(OUT)/safe: $(DEP)
	mkdir -p $(OUT)
	$(CC) $(WARN) -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined $(SRC) -lm -o $@
$(OUT)/fast: $(DEP)
	mkdir -p $(OUT)
	$(CC) $(WARN) -O3 $(SRC) -lm -o $@
.PHONY: test bench
