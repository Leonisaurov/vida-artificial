CC ?= cc
CPPFLAGS += -Iinclude
CFLAGS ?= -O2 -g
CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
CORE = src/core/rng.c src/core/world.c src/core/track.c src/core/scenario.c src/io/save.c src/graphics/view.c src/graphics/camera.c
PC = src/pc/pc_energy.c src/pc/pc.c src/pc/pc_rules.c src/pc/pc_transport.c src/pc/pc_metrics.c src/pc/pc_save.c
ALT = src/alt/alt_energy.c src/alt/alt.c src/alt/alt_rules.c src/alt/alt_transport.c src/alt/alt_metrics.c src/alt/alt_observe.c src/alt/alt_save.c src/alt/alt_trace.c
BUILD ?= build
SDL3 := $(shell pkg-config --exists 'sdl3 >= 3.2' 2>/dev/null && echo yes)
SDL3_TTF := $(shell pkg-config --exists 'sdl3-ttf' 2>/dev/null && echo yes)
ifeq ($(SDL3),yes)
UI = src/graphics/ui.c
UIFLAGS = -DLIFE_SDL $(shell pkg-config --cflags sdl3)
UILIBS = $(shell pkg-config --libs sdl3)
ifeq ($(SDL3_TTF),yes)
UIFLAGS += -DLIFE_TTF $(shell pkg-config --cflags sdl3-ttf)
UILIBS += $(shell pkg-config --libs sdl3-ttf)
endif
endif
.PHONY: all test sanitize clean
ALT_UI = $(if $(filter yes,$(SDL3)),$(BUILD)/alt-ui)
all: $(BUILD)/life-sim $(BUILD)/alt-sim $(BUILD)/alt-search $(BUILD)/pc-sim $(BUILD)/alt-tests $(BUILD)/pc-tests $(ALT_UI) $(BUILD)/life-tests $(BUILD)/view-tests $(BUILD)/camera-tests $(BUILD)/proto17
$(BUILD):
	mkdir -p $@
$(BUILD)/life-sim: $(CORE) src/cli/main.c $(UI) include/life.h include/life_track.h include/life_view.h include/life_scenario.h include/life_camera.h src/core/internal.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(UIFLAGS) $(CORE) src/cli/main.c $(UI) $(LDFLAGS) $(UILIBS) -lm -o $@
$(BUILD)/alt-sim: $(ALT) src/cli/alt_main.c include/alt.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ALT) src/cli/alt_main.c $(LDFLAGS) -lm -o $@
$(BUILD)/alt-search: $(ALT) src/cli/alt_search.c include/alt.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ALT) src/cli/alt_search.c $(LDFLAGS) -lm -o $@
$(BUILD)/pc-sim: $(PC) src/cli/pc_main.c include/pc.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PC) src/cli/pc_main.c $(LDFLAGS) -lm -o $@
$(BUILD)/pc-tests: $(PC) tests/test_pc.c include/pc.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PC) tests/test_pc.c $(LDFLAGS) -lm -o $@
$(BUILD)/alt-ui: $(ALT) src/graphics/alt_ui.c src/graphics/camera.c include/alt.h include/life_camera.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(UIFLAGS) $(ALT) src/graphics/alt_ui.c src/graphics/camera.c $(LDFLAGS) $(UILIBS) -lm -o $@
$(BUILD)/proto17: experiments/proto17/proto17.c | $(BUILD)
	$(CC) $(CFLAGS) $< -o $@
$(BUILD)/life-tests: $(CORE) tests/test_life.c include/life.h include/life_track.h include/life_view.h include/life_scenario.h include/life_camera.h src/core/internal.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) tests/test_life.c $(LDFLAGS) -lm -o $@
$(BUILD)/alt-tests: $(ALT) tests/test_alt.c include/alt.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ALT) tests/test_alt.c $(LDFLAGS) -lm -o $@
$(BUILD)/view-tests: $(CORE) tests/test_view.c include/life_view.h include/life.h include/life_camera.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) tests/test_view.c $(LDFLAGS) -lm -o $@
$(BUILD)/camera-tests: $(CORE) tests/test_camera.c include/life_camera.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) tests/test_camera.c $(LDFLAGS) -lm -o $@
test: $(BUILD)/life-tests $(BUILD)/alt-tests $(BUILD)/pc-tests $(BUILD)/view-tests $(BUILD)/camera-tests
	$(BUILD)/life-tests
	$(BUILD)/alt-tests
	$(BUILD)/pc-tests
	$(BUILD)/view-tests
	$(BUILD)/camera-tests
sanitize:
	$(MAKE) BUILD=build-sanitize CFLAGS='-O1 -g -std=c17 -Wall -Wextra -Wpedantic -fsanitize=address,undefined -fno-omit-frame-pointer' LDFLAGS='-fsanitize=address,undefined' test
clean:
	rm -rf $(BUILD)
