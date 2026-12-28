# -- sources

LIB := lib
LIB_C := $(shell find $(LIB) -name "*.c")

SRC := src
SRC_C := $(shell find $(SRC) -name "*.c")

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
TABS := 16

BLENDER := blender
BLENDER_LIB := tls/brender2_lib
BLEND_DEFAULT := tls/brender2_template/brender2_template.blend

# -- arguments

ARGS ?=
SCENE ?=
BLEND_SCENE = $(or $(SCENE), $(BLEND_DEFAULT))

# -- time

BUILD_DATE := $(shell date '+%Y-%m-%d')
BUILD_TIME := $(shell date '+%H:%M:%S')

CFLAGS += -DBUILD_DATE=\"$(BUILD_DATE)\"
CFLAGS += -DBUILD_TIME=\"$(BUILD_TIME)\"

# -- targets

.PHONY: all help run editor debug asan clean format run_%

all: $(EX)

# -- help

help:
	@echo "render2 build system"
	@echo "Build:"
	@echo "  make                  Build executable"
	@echo "  make clean            Remove build artifacts"
	@echo "Run:"
	@echo "  make run              Run application"
	@echo "  make editor           Run editor"
	@echo "  make run_help         Print application help"
	@echo "  make run_version      Print application version"
	@echo "Debug:"
	@echo "  make debug            Run under GDB"
	@echo "  make asan             Run with AddressSanitizer"
	@echo "Arguments:"
	@echo "  ARGS=\"...\"            Additional arguments"
	@echo "  SCENE=...             Scene to load"

# -- execution

RUN := $(SUPP) ./$(EX)

run_%: $(EX)
	@$(RUN) --$* --scene=$(SCENE)

run: $(EX)
	@tabs $(TABS)
	@$(RUN) $(ARGS) --scene=$(SCENE)

# -- editor tools

editor: $(EX)
	@tabs $(TABS)
	@$(RUN) $(ARGS) --static --editor --gizmo=BVH_OPAQUE,BVH_TRANSPARENT --scene=$(SCENE)

# -- external tools

blender:
	@$(BLENDER) $(BLEND_SCENE)

clean_blender:
	@echo "Cleaning blender libraries ..."
	@rm -rf $(BLENDER_LIB)

# -- debugging

debug: $(EX)
	@$(SUPP) gdb --args ./$(EX) $(ARGS) --scene=$(SCENE)

asan: $(EX)
	@tabs $(TABS)
	@$(RUN) $(ARGS) --scene=$(SCENE) 2> tst/asan.txt

# -- compilation

$(EX): $(SRC_OUT_C) $(LIB_OUT_C)
	@echo "Linking objects ..."
	@$(L) $(SRC_OUT_C) $(LIB_OUT_C) $(LFLAGS) $(OFLAGS) -o $@

$(OUT)/%.o: $(SRC)/%.c | $(OUT)
	@echo "Compiling source $< ..."
	@mkdir -p $(dir $@)
	@$(C) $(CFLAGS) $(CFLAGS_STRICT) $(OFLAGS) -c $< -o $@

$(OUT)/%.o: $(LIB)/%.c | $(OUT)
	@echo "Compiling lib source $< ..."
	@mkdir -p $(dir $@)
	@$(C) $(CFLAGS) $(OFLAGS) -c $< -o $@

$(OUT):
	@mkdir -p $(OUT)

# -- dependencies

-include $(SRC_OUT_C:.o=.d)
-include $(LIB_OUT_C:.o=.d)

# -- maintenance

format:
	@echo "Expanding tabs ..."
	@find . -type f \( -name '*.c' -o -name '*.h' \) -exec sh -c 'expand -t 4 "$$1" > "$$1.tmp" && mv "$$1.tmp" "$$1"' _ {} \;

clean:
	@echo "Cleaning sources ..."
	@rm -rf $(OUT)
	@rm -rf $(EX)
