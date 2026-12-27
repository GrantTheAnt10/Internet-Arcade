# make -j4 test   sanitizer build of the rule tests and fuzzing, optimised build for the level solutions and long histories
# make bench      timings
OUT ?= /tmp/grainfall
WARN = -std=gnu11 -ffp-contract=off -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation
SRC = test.c ../Engine/sand.c
DEP = $(SRC) inside.c ../Engine/sand.h ../Engine/levels.inc ../Engine/stuff.inc ../Engine/events.inc ../Engine/drive.inc ../Engine/town.inc ../Engine/people.inc ../Engine/townsave.inc ../Engine/folkart.inc
INSIDE = slots edge blame graves crowd trade climb revolt doors stuff plague heat events drive sky review lively ruins brigade hang growing lasting wild
PARTS = conservation rules fuzz people clans tempers oldscenes sizes hang war1 war2 city0 city1 city2 city3 city4 city5 city6 city7 city8 city9
LONG = ages1 ages2 ages3 war3 war4 war5 hour1 hour2 hour3 hour4 hour5
LEVELS = 1 2 3 4 5 6 7 8 9 10 11 12

test: $(PARTS:%=part-%) $(INSIDE:%=inside-%) $(LONG:%=long-%) $(LEVELS:%=level-%)
part-%: $(OUT)/safe
	$(OUT)/safe $*
inside-%: $(OUT)/inside
	$(OUT)/inside $*
level-%: $(OUT)/fast
	$(OUT)/fast $*
long-%: $(OUT)/fast
	$(OUT)/fast $*
bench: $(OUT)/fast
	$(OUT)/fast bench

$(OUT)/safe: $(DEP)
	mkdir -p $(OUT)
	$(CC) $(WARN) -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined $(SRC) -lm -o $@
$(OUT)/inside: $(DEP)
	mkdir -p $(OUT)
	$(CC) $(WARN) -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined inside.c -lm -o $@
$(OUT)/fast: $(DEP)
	mkdir -p $(OUT)
	$(CC) $(WARN) -O3 $(SRC) -lm -o $@
.PHONY: test bench
