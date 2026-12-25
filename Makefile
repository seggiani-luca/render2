# -- sources
LIB := lib
LIB_C := $(shell find $(LIB) -name "*.c")
SRC := src
SRC_C := $(shell find $(SRC) -name "*.c")
SRC_H := $(shell find $(SRC) -name "*.h")

# -- objects

EX := exe 
OUT := out
SRC_OUT_C := $(subst $(SRC), $(OUT), $(SRC_C:.c=.o))
LIB_OUT_C := $(subst $(LIB), $(OUT), $(LIB_C:.c=.o))

# -- tools
C := gcc
L := gcc
CFLAGS_STRICT := -Wall -Wextra -Wno-missing-braces
CFLAGS := -g -Ilib -Isrc -MMD -MP
LFLAGS := -lglfw -lGL -lm 
OFLAGS := -fsanitize=address
SUPP := LSAN_OPTIONS=suppressions=tst/lsan.supp
TABS := 12

# -- targets
all: $(EX)

run: $(EX)
	@tabs $(TABS)
	@$(SUPP) ./$(EX) $(ARGS)

debug: $(EX)
	@$(SUPP) gdb ./$(EX) $(ARGS)

asan: $(EX)
	@tabs $(TABS)
	@$(SUPP) ./$(EX) $(ARGS) 2> tst/asan.txt

$(EX): $(SRC_OUT_C) $(LIB_OUT_C)
	@echo "Linking objects ..."
	@$(L) $(SRC_OUT_C) $(LIB_OUT_C) $(LFLAGS) $(OFLAGS) -o $@

$(OUT)/%.o: $(SRC)/%.c | $(OUT)
	@echo "Compiling source $< ..."
	@mkdir -p $(dir $@)
	@$(C) $(CFLAGS) $(CFLAGS_STRICT) $(OFLAGS) -c $< -o $@

-include $(SRC_OUT_C:.o=.d)

$(OUT)/%.o: $(LIB)/%.c | $(OUT)
	@echo "Compiling lib source $< ..."
	@mkdir -p $(dir $@)
	@$(C) $(CFLAGS) $(OFLAGS) -c $< -o $@

-include $(LIB_OUT_C:.o=.d)

$(OUT):
	@mkdir -p $(OUT)

format:
	@echo "Expanding tabs ..."
	@find . -type f \( -name '*.c' -o -name '*.h' \) -exec sh -c 'expand -t 4 "$$1" > "$$1.tmp" && mv "$$1.tmp" "$$1"' _ {} \;

clean:
	@echo "Cleaning sources ..."
	@rm -rf $(OUT)
	@rm -rf $(EX)
