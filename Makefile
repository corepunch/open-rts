.DEFAULT_GOAL := all

DC_SIGHT_GEN_SOURCES := $(sort $(shell find tools/dc_sight_gen -name '*.c'))
build/dc_sight_gen: $(DC_SIGHT_GEN_SOURCES)
	@mkdir -p build
	$(CC) $(CFLAGS) $^ -o $@

CC ?= cc
AR ?= ar
PKG_CONFIG ?= pkg-config
CMAKE ?= $(firstword $(wildcard reference/packages/cmake-*/CMake.app/Contents/bin/cmake) cmake)
PLATFORM ?= sdl

RF_FONT_SOURCES := $(sort $(shell find tools/rf_font -name '*.c'))
RF_TERRAIN_SOURCES := $(sort $(shell find tools/rf_terrain -name '*.c'))
.PHONY: rustfront-fonts
rustfront-fonts: build/rf_font
	$<

build/rf_font: $(RF_FONT_SOURCES)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ $$($(PKG_CONFIG) --cflags --libs freetype2) -o $@

# Android uses the NDK and the same per-game source directories through CMake.
# ANDROID_TASK can select one game, e.g. assembleDarkColonyDebug.
ANDROID_TASK ?= assembleDebug
.PHONY: android
android:
	cd android && ./gradlew $(ANDROID_TASK)

# -ffp-contract=off: forbid fused multiply-add so the remaining float math (render,
# audio, HUD, path geometry) rounds identically on x86 and Apple Silicon. Never use
# -ffast-math. The simulation itself uses the integer helpers in include/fixed.h.
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2 -g -ffp-contract=off
CPPFLAGS += -Iinclude -Itests
# Keep native world pixels while enlarging the HUD and menus.
NATIVE_WORLD ?= 1
ifeq ($(NATIVE_WORLD),1)
CPPFLAGS += -DRTS_NATIVE_WORLD
endif
DEPFLAGS = -MMD -MP
ifeq ($(PLATFORM),embedded)
SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl2 2>/dev/null || echo -Ithird_party/SDL/include)
else ifneq ($(filter-out android opend2k-build opend2k opend2k-check,$(or $(MAKECMDGOALS),all)),)
SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl2)
SDL_LIBS := $(shell $(PKG_CONFIG) --libs sdl2)
endif

build/rf_terrain: $(RF_TERRAIN_SOURCES)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $^ $(SDL_LIBS) -lm -o $@

BUILD_DIR := build
# A separate output tree prevents switching MOVIES from reusing objects
# compiled without the optional decoder (or vice versa).
RTS_MOVIES ?= $(MOVIES)
RTS_MOVIES_FFMPEG ?= $(MOVIES_FFMPEG)
ifeq ($(RTS_MOVIES_FFMPEG),1)
BUILD_DIR := build/movies-ffmpeg
MOVIE_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags libavformat libavcodec libavutil)
MOVIE_LIBS ?= $(shell $(PKG_CONFIG) --libs libavformat libavcodec libavutil)
DC_MOVIE_FLAGS := -DRTS_MOVIES -DRTS_MOVIES_FFMPEG $(MOVIE_CFLAGS)
DC_MOVIE_LIBS := $(MOVIE_LIBS)
else ifeq ($(RTS_MOVIES),1)
BUILD_DIR := build/movies
DC_MOVIE_FLAGS := -DRTS_MOVIES
PVDEC := third_party/pvdec
MOVIE_CPP := interface/movie/builtin.cpp $(sort $(wildcard $(PVDEC)/src/*.cpp))
DC_MOVIE_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/codec/%.o,$(MOVIE_CPP))

$(BUILD_DIR)/codec/%.o: %.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter-out -std=%,$(CFLAGS)) -std=c++17 -fno-exceptions -fno-rtti -fPIC $(DEPFLAGS) \
	    -DRTS_MOVIES -Iinterface/movie/compat -I$(PVDEC)/include -I$(PVDEC)/src -c $< -o $@
-include $(DC_MOVIE_OBJS:.o=.d)
endif
ifneq ($(filter 1,$(RTS_MOVIES) $(RTS_MOVIES_FFMPEG)),)
SMK_FLAGS := -DRTS_SMACKER
VBC_FLAGS := -DRTS_VBC
VQA_FLAGS := -DRTS_VQA
else
# StarCraft also uses Smacker for menu sprites. The movie reader includes
# the decoder directly when cutscenes are enabled.
SC_GLUE_SOURCES := $(sort $(shell find third_party/libsmacker -name '*.c'))
endif
BIN_DIR   := $(BUILD_DIR)/bin

ANIM_EXTRACT_TARGET    := $(BUILD_DIR)/anim_extract
DC_INFO_CONV_TARGET    := $(BUILD_DIR)/dc_info_conv
DR_INFO_GEN_TARGET     := $(BUILD_DIR)/dr_info_gen
DR_UNITS_EXTRACT_TARGET := $(BUILD_DIR)/dr_units_extract
SL_UNITS_EXTRACT_TARGET := $(BUILD_DIR)/7legion_units_extract
SL_INFO_GEN_TARGET     := $(BUILD_DIR)/7legion_info_gen
KKND_INFO_GEN_TARGET   := $(BUILD_DIR)/kknd_info_gen
DC_GAMESTAT_GEN_TARGET := $(BUILD_DIR)/dc_gamestat_gen
DC_SPR_EXTRACT_TARGET  := $(BUILD_DIR)/dc_spr_extract
DC_FIN_EXTRACT_TARGET  := $(BUILD_DIR)/dc_fin_extract
DC_LAYOUT_TEST_TARGET  := $(BIN_DIR)/test_dark_colony_sprite_layout
MODEL_COMMAND_TEST_SOURCE := tests/cross-game/test_model_commands.c

DATA_DIR         := data
DARK_REIGN_ROOT  := $(DATA_DIR)/REIGN/dark
DARK_COLONY_ROOT := $(DATA_DIR)/DCOLONY
SEVENTH_LEGION_ROOT := $(DATA_DIR)/7LEGION
KKND_ROOT        := $(DATA_DIR)/KKND
DUNE2000_ROOT    ?= $(DATA_DIR)/DUNE2000/Dune_2000_Long_Live_The_Fighters/Dune_2000
OPEND2K_SOURCE   ?= reference/opend2k
OPEND2K_BUILD    ?= $(BUILD_DIR)/opend2k
OPEND2K_JOBS     ?= 4

# ── per-game engine sources (shared by all game binaries) ────────────────────
ENGINE_SOURCES := $(sort $(shell find driver render hud interface play game sound -name '*.c'))

# ── game-specific sources ────────────────────────────────────────────────────
DR_GAME_SOURCES   := $(sort $(shell find games/dark-reign  -name '*.c'))
DC_GAME_SOURCES   := $(sort $(shell find games/dark-colony -name '*.c'))
SL_GAME_SOURCES   := $(sort $(shell find games/7legion     -name '*.c'))
KKND_GAME_SOURCES := $(sort $(shell find games/kknd        -name '*.c'))
SC_GAME_SOURCES   := $(sort $(shell find games/starcraft -name '*.c')) $(SC_GLUE_SOURCES)
W2_GAME_SOURCES   := $(sort $(shell find games/warcraft-2   -name '*.c'))
Z_GAME_SOURCES    := $(sort $(shell find games/z            -name '*.c'))
RF_GAME_SOURCES   := $(sort $(shell find games/rustfront    -name '*.c'))
D2K_GAME_SOURCES  := $(sort $(shell find games/dune2000    -name '*.c'))

# ── model engine sources (headless: no SDL display entry point or HUD) ───────
MODEL_ENGINE_SOURCES := $(sort $(shell find game driver play render hud sound -name '*.c' ! -name 'd_main.c'))

# ── tool sources ─────────────────────────────────────────────────────────────
ANIM_EXTRACT_SOURCE    := tools/anim_extract.c
DC_INFO_CONV_SOURCES   := $(sort $(shell find tools/dc_info_conv -name '*.c'))
DR_INFO_GEN_SOURCE     := tools/dr_info_gen.c
SL_INFO_GEN_SOURCE     := tools/7legion_info_gen.c
KKND_INFO_GEN_SOURCE   := tools/kknd_info_gen.c
DC_GAMESTAT_GEN_SOURCE := tools/dc_gamestat_gen.c
DC_FIN_EXTRACT_SOURCE  := tools/dc_fin_extract.c

DC_LAYOUT_TEST_SOURCE := tests/test_dark_colony_sprite_layout.c

.PHONY: all run mission-1 mission-2 test test-soak test-dark-colony test-dark-reign test-7legion test-kknd \
        test-warcraft-2 test-headless test-model-commands test-ai test-layout test-loaders dark-reign dark-colony \
        dark-colony-human02 dark-colony-human03 dark-colony-info dark-colony-gamestat 7legion kknd warcraft-2 z \
		kknd-check anim-extract dc-info-conv dr-info-gen dr-units-extract dark-reign-units 7legion-units 7legion-info-gen kknd-info-gen test-info-gen \
		dark-reign-info 7legion-info kknd-info dc-spr-extract dc-fin-extract dune2000 opend2k-build opend2k opend2k-check clean help

TEST_RUNNER := $(BUILD_DIR)/test_runner
TEST_RUNNER_SOURCES := $(sort $(shell find tools/test_runner -name '*.c'))
TEST_JOBS ?= 8
TEST_BUDGET ?= 5
SOAK_BUDGET ?= 600
$(TEST_RUNNER): $(TEST_RUNNER_SOURCES)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@

# Only Warcraft II test processes use the expansion when installed.
# Present the CD's PUDS/MULTI maps alongside the loose maps without
# changing either installation. A loose map takes priority by name.
WAR2_TEST_ROOT ?= $(wildcard data/WAR2X)
RUN_W2_TESTS = $(TEST_RUNNER)
ifneq ($(strip $(WAR2_TEST_ROOT)),)
export WAR2_TEST_ROOT
RUN_W2_TESTS = set -eu; \
	root=$$(cd "$$WAR2_TEST_ROOT" && pwd -P); \
	dir=$$(mktemp -d "$(BUILD_DIR)/war2-tests.XXXXXX"); \
	trap 'find "$$dir" -type l -delete; rmdir "$$dir/data/WAR2" "$$dir/data" "$$dir"' EXIT; \
	mkdir -p "$$dir/data/WAR2"; \
	for src in "$$root"/DATA "$$root"/*.PUD "$$root"/PUDS/MULTI/*.PUD; do \
		test -e "$$src" || continue; \
		test ! -e "$$dir/data/WAR2/$${src\#\#*/}" || continue; \
		ln -s "$$src" "$$dir/data/WAR2/"; \
	done; \
	ln -s "$(CURDIR)/build" "$$dir/build"; \
	ln -s "$(CURDIR)/reference" "$$dir/reference"; \
	$(TEST_RUNNER) -C "$(BIN_DIR)/tests/warcraft-2/" "$$dir"
endif

# ── per-game binary rule template ────────────────────────────────────────────
# $(1) = binary name (e.g. dark-colony)
# $(2) = game-specific source list
# $(3) = game directory name (e.g. DarkColony)
# $(4) = game-specific preprocessor flags
# $(5) = optional decoder objects
# $(6) = optional decoder libraries for SDL executables

ifeq ($(PLATFORM),embedded)
EMBED_SOURCES := $(sort $(shell find platform/embedded -name '*.c'))
define GAME_TARGET
EMBED_GAMES += $(1)
EMBED_OBJS_$(1) := $$(patsubst %.c,$(BUILD_DIR)/embedded/$(1)/%.o,$$(ENGINE_SOURCES) $$(EMBED_SOURCES) $(2)) $(5)
.PHONY: $(1)
$(1): $(BUILD_DIR)/lib/libopen-rts-$(1).a

# Resolve each game's strong overrides of weak engine hooks before archiving.
$(BUILD_DIR)/lib/libopen-rts-$(1).a: $$(EMBED_OBJS_$(1))
	@mkdir -p $$(dir $$@)
	$(CC) $(CFLAGS) -r -nostdlib $$^ -o $(BUILD_DIR)/embedded/$(1).o
	$(AR) rcs $$@ $(BUILD_DIR)/embedded/$(1).o

$(BUILD_DIR)/embedded/$(1)/%.o: %.c Makefile
	@mkdir -p $$(dir $$@)
	$(CC) $(CPPFLAGS) -DRTS_EMBEDDED $(4) -I./games/$(3) $(CFLAGS) -fPIC $(DEPFLAGS) $(SDL_CFLAGS) -c $$< -o $$@

-include $$(EMBED_OBJS_$(1):.o=.d)
endef
else ifeq ($(PLATFORM),sdl)
define GAME_TARGET

ALL_SRCS_$(1) := $$(ENGINE_SOURCES) $(2)
ALL_OBJS_$(1) := $$(patsubst %.c,$(BUILD_DIR)/$(1)/%.o,$$(ALL_SRCS_$(1))) $(5)
ALL_DEPS_$(1) := $$(ALL_OBJS_$(1):.o=.d)

$(BIN_DIR)/$(1): $$(ALL_OBJS_$(1)) | $(BIN_DIR)
	$(CC) $$^ -o $$@ $(SDL_LIBS) $(6) -lm

$(BIN_DIR)/cinematic-$(1): $$(CINEMATIC_SOURCES) $$(filter-out $(BUILD_DIR)/$(1)/driver/d_main.o,$$(ALL_OBJS_$(1)))
	@mkdir -p $$(dir $$@)
	$(CC) $(CPPFLAGS) $(4) -I./games/$(3) $(CFLAGS) $(SDL_CFLAGS) $$$$($(PKG_CONFIG) --cflags freetype2) $$^ -o $$@ $(SDL_LIBS) $(6) $$$$($(PKG_CONFIG) --libs freetype2) -lm

$(BUILD_DIR)/$(1)/%.o: %.c Makefile
	@mkdir -p $$(dir $$@)
	$(CC) $(CPPFLAGS) $(4) -I./games/$(3) $(CFLAGS) $(DEPFLAGS) $(SDL_CFLAGS) -c $$< -o $$@

-include $$(ALL_DEPS_$(1))
endef

CINEMATIC_SOURCES := $(sort $(shell find tools/cinematic -name '*.c'))
else
$(error PLATFORM must be sdl or embedded)
endif

$(eval $(call GAME_TARGET,dark-colony,$(DC_GAME_SOURCES),dark-colony,-DRTS_WORLD_Y_UP=1 -DRTS_GAME_DARK_COLONY $(DC_MOVIE_FLAGS),$(DC_MOVIE_OBJS),$(DC_MOVIE_LIBS)))
$(eval $(call GAME_TARGET,dark-reign,$(DR_GAME_SOURCES),dark-reign,-DRTS_WORLD_Y_UP=0 -DRTS_GAME_DARK_REIGN $(SMK_FLAGS)))
$(eval $(call GAME_TARGET,7legion,$(SL_GAME_SOURCES),7legion,-DRTS_WORLD_Y_UP=0 -DRTS_GAME_7LEGION))
$(eval $(call GAME_TARGET,kknd,$(KKND_GAME_SOURCES),kknd,-DRTS_WORLD_Y_UP=0 $(VBC_FLAGS)))
$(eval $(call GAME_TARGET,warcraft-2,$(W2_GAME_SOURCES),warcraft-2,-DRTS_WORLD_Y_UP=0 -DRTS_GAME_WARCRAFT_2 $(SMK_FLAGS)))
$(eval $(call GAME_TARGET,z,$(Z_GAME_SOURCES),z,-DRTS_WORLD_Y_UP=0))
$(eval $(call GAME_TARGET,rustfront,$(RF_GAME_SOURCES),rustfront,-DRTS_WORLD_Y_UP=0))
$(eval $(call GAME_TARGET,dune2000,$(D2K_GAME_SOURCES),dune2000,-DRTS_WORLD_Y_UP=0 -DRTS_GAME_DUNE2000 $(VQA_FLAGS)))
$(eval $(call GAME_TARGET,starcraft,$(SC_GAME_SOURCES),starcraft,-DRTS_WORLD_Y_UP=0 -DRTS_GAME_STARCRAFT $(SMK_FLAGS)))

ifeq ($(PLATFORM),embedded)
all: $(EMBED_GAMES)
ifeq ($(RTS_MOVIES)$(filter 1,$(RTS_MOVIES_FFMPEG)),1)
.PHONY: dc-compare
dc-compare: $(BUILD_DIR)/dc-compare
$(BUILD_DIR)/dc-compare: tools/dc_compare.c $(BUILD_DIR)/lib/libopen-rts-dark-colony.a
	$(CC) $(CPPFLAGS) -DRTS_EMBEDDED -DRTS_WORLD_Y_UP=1 -DRTS_GAME_DARK_COLONY $(DC_MOVIE_FLAGS) -Igames/dark-colony $(CFLAGS) $(SDL_CFLAGS) $^ $(or $(SDL_LIBS),$(shell $(PKG_CONFIG) --libs sdl2)) $(DC_MOVIE_LIBS) -lm -o $@
EMBED_MOVIE_TEST_SOURCES := $(sort $(shell find tests/embedded/movie -name '*.c'))
.PHONY: test-embedded-movie
test-embedded-movie: $(BUILD_DIR)/test-embedded-movie
	$<
$(BUILD_DIR)/test-embedded-movie: $(EMBED_MOVIE_TEST_SOURCES) $(BUILD_DIR)/lib/libopen-rts-dark-colony.a
	$(CC) $(CPPFLAGS) -DRTS_EMBEDDED -DRTS_WORLD_Y_UP=1 -DRTS_GAME_DARK_COLONY $(DC_MOVIE_FLAGS) -Igames/dark-colony -Iinterface $(CFLAGS) $(SDL_CFLAGS) $^ $(or $(SDL_LIBS),$(shell $(PKG_CONFIG) --libs sdl2)) $(DC_MOVIE_LIBS) -lm -o $@
endif
help:
	@echo "make PLATFORM=embedded [$(EMBED_GAMES)]"
clean:
	rm -rf $(BUILD_DIR)/embedded $(addprefix $(BUILD_DIR)/lib/libopen-rts-,$(addsuffix .a,$(EMBED_GAMES)))
else

# Rustfront's art is generated, not retail data: this rebuilds every sprite, icon, effect and
# 8-bit sheet from the Scener prefabs (needs scener, python3 with Pillow and xmllint; see
# games/rustfront/docs/SCENER.md), then relinks the game.
.PHONY: rustfront-art balance-rustfront
# The AI-against-AI balance harness over every faction pairing (tests/rustfront/test_balance.c).
balance-rustfront: $(BIN_DIR)/tests/rustfront/test_balance
	$(BIN_DIR)/tests/rustfront/test_balance

rustfront-art:
	games/rustfront/art/build_all.sh
	$(MAKE) $(BIN_DIR)/rustfront

# Only the sounds and music (games/rustfront/docs/AUDIO.md): pure Python, about a minute.
.PHONY: rustfront-audio
rustfront-audio:
	python3 games/rustfront/art/sfx.py
	$(MAKE) $(BIN_DIR)/rustfront

all: $(BIN_DIR)/starcraft $(BIN_DIR)/dark-colony $(BIN_DIR)/dark-reign $(BIN_DIR)/7legion $(BIN_DIR)/kknd $(BIN_DIR)/warcraft-2 $(BIN_DIR)/z $(BIN_DIR)/rustfront $(BIN_DIR)/dune2000

.SECONDARY:

SHARED_MODEL_TEST_SOURCES := $(sort $(shell find tests/shared -name 'test_*.c'))
# Warcraft has its own menu and its own worker rules (the generic vent suite
# drives the engine harvester); every other shared suite applies, the
# computer player included.
W2_SHARED_TEST_SOURCES := $(sort $(shell find tests/shared -name 'test_*.c' ! -name 'test_simple_menu.c' ! -name 'test_ai_vents.c'))
# Z has no factions, purchases or computer player yet, and no recorded
# simulation hash.
Z_SHARED_TEST_SOURCES := $(sort $(shell find tests/shared -name 'test_*.c' ! -name 'test_ruleset.c' ! -name 'test_ai_game.c' ! -name 'test_tech_rows.c' ! -name 'test_determinism_fixed.c' ! -name 'test_simple_menu.c'))

# Rustfront has no recorded simulation hash yet, and has its own front end (no fallback menu).
RF_SHARED_TEST_SOURCES := $(sort $(shell find tests/shared -name 'test_*.c' ! -name 'test_determinism_fixed.c' ! -name 'test_simple_menu.c'))

define MODEL_TESTS_FOR_GAME
$(1)_TEST_SOURCES := $$(sort $$(shell find tests/$(1) -name 'test_*.c'))
$(1)_SHARED_TEST_SOURCES := $(if $(4),$(4),$(SHARED_MODEL_TEST_SOURCES))
$(1)_TEST_OBJS := $$(patsubst %.c,$(BUILD_DIR)/model-test-$(1)/%.o,$$($(1)_TEST_SOURCES))
$(1)_TEST_OBJS += $$(patsubst %.c,$(BUILD_DIR)/model-test-$(1)/%.o,$$($(1)_SHARED_TEST_SOURCES))
$(1)_TEST_ENGINE_OBJS := $$(patsubst %.c,$(BUILD_DIR)/model-test-$(1)/%.o,$(MODEL_ENGINE_SOURCES) $(2))
$(1)_LOCAL_TEST_BINS := $$(patsubst tests/$(1)/%.c,$(BIN_DIR)/tests/$(1)/%,$$($(1)_TEST_SOURCES))
$(1)_SHARED_TEST_BINS := $$(patsubst tests/shared/%.c,$(BIN_DIR)/tests/$(1)/%,$$($(1)_SHARED_TEST_SOURCES))
$(1)_TEST_BINS := $$($(1)_LOCAL_TEST_BINS) $$($(1)_SHARED_TEST_BINS)
ifneq ($$(filter $$($(1)_LOCAL_TEST_BINS),$$($(1)_SHARED_TEST_BINS)),)
$$(error $(1) test name conflicts with a shared test)
endif
$(BUILD_DIR)/model-test-$(1)/%.o: %.c Makefile
	@mkdir -p $$(dir $$@)
	$(CC) $(CPPFLAGS) $(3) -I./games/$(1) $(CFLAGS) $(DEPFLAGS) $(SDL_CFLAGS) -c $$< -o $$@
$$($(1)_LOCAL_TEST_BINS): $(BIN_DIR)/tests/$(1)/%: $(BUILD_DIR)/model-test-$(1)/tests/$(1)/%.o $$($(1)_TEST_ENGINE_OBJS) | $(BIN_DIR)
	@mkdir -p $$(dir $$@)
	$(CC) $$^ -o $$@ $(SDL_LIBS) -lm
$$($(1)_SHARED_TEST_BINS): $(BIN_DIR)/tests/$(1)/%: $(BUILD_DIR)/model-test-$(1)/tests/shared/%.o $$($(1)_TEST_ENGINE_OBJS) | $(BIN_DIR)
	@mkdir -p $$(dir $$@)
	$(CC) $$^ -o $$@ $(SDL_LIBS) -lm
test-$(1): $(TEST_RUNNER) $$(filter-out %/test_ai_skirmish %/test_ai $(if $(filter dark-colony,$(1)),%/test_ai_factions %/test_menu) $(if $(filter warcraft-2,$(1)),%/test_ai_game),$$($(1)_TEST_BINS)) $(if $(filter dark-colony,$(1)),$(BIN_DIR)/tests/dark-colony/test_menu)
	$(if $(filter warcraft-2,$(1)),$$(RUN_W2_TESTS),$(TEST_RUNNER)) -j $(TEST_JOBS) -t $(TEST_BUDGET) $$(filter-out %/test_ai_skirmish %/test_ai %/test_balance $(if $(filter dark-colony,$(1)),%/test_ai_factions %/test_menu %/test_campaign) $(if $(filter warcraft-2,$(1)),%/test_ai_game),$$($(1)_TEST_BINS)) $(if $(filter dark-colony,$(1)),$(BIN_DIR)/tests/dark-colony/test_menu@--quick $(BIN_DIR)/tests/dark-colony/test_campaign@--quick) $(if $(filter rustfront,$(1)),$(BIN_DIR)/tests/rustfront/test_balance@--quick)
-include $$($(1)_TEST_OBJS:.o=.d) $$($(1)_TEST_ENGINE_OBJS:.o=.d)
endef

$(eval $(call MODEL_TESTS_FOR_GAME,dark-colony,$(DC_GAME_SOURCES),-DRTS_WORLD_Y_UP=1 -DRTS_GAME_DARK_COLONY))
$(eval $(call MODEL_TESTS_FOR_GAME,dark-reign,$(DR_GAME_SOURCES),-DRTS_WORLD_Y_UP=0 -DRTS_GAME_DARK_REIGN))
$(eval $(call MODEL_TESTS_FOR_GAME,7legion,$(SL_GAME_SOURCES),-DRTS_WORLD_Y_UP=0 -DRTS_GAME_7LEGION))
$(eval $(call MODEL_TESTS_FOR_GAME,kknd,$(KKND_GAME_SOURCES),-DRTS_WORLD_Y_UP=0 -DRTS_GAME_KKND))
$(eval $(call MODEL_TESTS_FOR_GAME,warcraft-2,$(W2_GAME_SOURCES),-DRTS_WORLD_Y_UP=0 -DRTS_GAME_WARCRAFT_2,$(W2_SHARED_TEST_SOURCES)))
$(eval $(call MODEL_TESTS_FOR_GAME,z,$(Z_GAME_SOURCES),-DRTS_WORLD_Y_UP=0,$(Z_SHARED_TEST_SOURCES)))
$(eval $(call MODEL_TESTS_FOR_GAME,rustfront,$(RF_GAME_SOURCES),-DRTS_WORLD_Y_UP=0,$(RF_SHARED_TEST_SOURCES)))

# allow external test drivers to run each case with an isolated user directory
.PHONY: warcraft-2-checks
warcraft-2-checks: $(BIN_DIR)/warcraft-2 $(warcraft-2_TEST_BINS)
	@printf '%s\n' $(notdir $(warcraft-2_TEST_BINS)) > $(BIN_DIR)/tests/warcraft-2/tests.list

# Rustfront's campaign played for real by a bot, one mission a case (games/rustfront/docs/CAMPAIGN.md).
RF_CAMPAIGN_MISSIONS := $(foreach f,directorate clans concord,$(foreach n,1 2 3 4 5,$(f)-$(n)))
.PHONY: test-rustfront-campaign
test-rustfront-campaign: $(TEST_RUNNER) $(BIN_DIR)/tests/rustfront/test_campaign_clans
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(SOAK_BUDGET) $(foreach m,$(RF_CAMPAIGN_MISSIONS),$(BIN_DIR)/tests/rustfront/test_campaign_clans@--play=$(m))

# play campaign missions with ordinary orders, one process per route
DC_CAMPAIGN_MISSIONS := HUMAN03 HUMAN04 HUMAN05 HUMAN07 HUMAN08 HUMAN09 HUMAN10 HUMAN12 HUMAN13 HUMAN15 ALIEN03 ALIEN04 ALIEN06 ALIEN07 ALIEN08 ALIEN10 ALIEN11 ALIEN12 ALIEN13 ALIEN15 AERO01 AERO02 AERO03 AERO04 AERO05 AERO06 AERO07 AERO08 COUN01 COUN02 COUN03 COUN05 COUN06 COUN07 COUN08
.PHONY: test-dark-colony-continuity
test-dark-colony-continuity: $(TEST_RUNNER) $(BIN_DIR)/tests/dark-colony/test_campaign
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(SOAK_BUDGET) $(foreach s,HUMAN ALIEN HTRAIN ATRAIN AERO COUN,$(BIN_DIR)/tests/dark-colony/test_campaign@--series=$(s))

.PHONY: test-dark-colony-campaign
test-dark-colony-campaign: $(TEST_RUNNER) $(BIN_DIR)/tests/dark-colony/test_campaign
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(SOAK_BUDGET) $(BIN_DIR)/tests/dark-colony/test_campaign $(foreach m,$(DC_CAMPAIGN_MISSIONS),$(BIN_DIR)/tests/dark-colony/test_campaign@--play=$(m).MAP)

# The graphics lifecycle suite links the real SDL interface; model suites do not.
VIDEO_TEST_SOURCES := $(filter-out interface/i_video.c,$(sort $(shell find tests/video interface -name '*.c')))
VIDEO_CAPTURE_OBJ := $(BUILD_DIR)/model-test-dark-colony/tests/video/capture.o
VIDEO_TEST_OBJS := $(patsubst %.c,$(BUILD_DIR)/model-test-dark-colony/%.o,$(VIDEO_TEST_SOURCES)) $(VIDEO_CAPTURE_OBJ)
-include $(VIDEO_TEST_OBJS:.o=.d)
# Read the real back buffer before SDL_RenderPresent invalidates it.
$(VIDEO_CAPTURE_OBJ): interface/i_video.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) -DRTS_WORLD_Y_UP=1 -DRTS_GAME_DARK_COLONY -I./games/dark-colony $(CFLAGS) $(DEPFLAGS) $(SDL_CFLAGS) -DSDL_RenderPresent=CaptureFrame -c $< -o $@
$(BIN_DIR)/test_video_lifecycle: $(VIDEO_TEST_OBJS) $(dark-colony_TEST_ENGINE_OBJS) | $(BIN_DIR)
	$(CC) $^ -o $@ $(SDL_LIBS) -lm

# ── DC layout test ───────────────────────────────────────────────────────────
DC_LAYOUT_TEST_OBJ := $(BUILD_DIR)/model-test-dark-colony/$(DC_LAYOUT_TEST_SOURCE:.c=.o)
-include $(DC_LAYOUT_TEST_OBJ:.o=.d)

$(DC_LAYOUT_TEST_TARGET): $(DC_LAYOUT_TEST_OBJ) $(dark-colony_TEST_ENGINE_OBJS) | $(BIN_DIR)
	$(CC) $^ -o $@ $(SDL_LIBS) -lm

test-layout: $(TEST_RUNNER) $(DC_LAYOUT_TEST_TARGET)
	$(TEST_RUNNER) -j 1 -t $(TEST_BUDGET) $(DC_LAYOUT_TEST_TARGET)

# ── anim_extract and info generators ─────────────────────────────────────────
$(ANIM_EXTRACT_TARGET): $(BUILD_DIR)/tools/anim_extract.o
	$(CC) $^ -o $@

$(DC_INFO_CONV_TARGET): $(patsubst %.c,$(BUILD_DIR)/%.o,$(DC_INFO_CONV_SOURCES))
	$(CC) $^ -o $@

$(DR_INFO_GEN_TARGET): $(BUILD_DIR)/tools/dr_info_gen.o
	$(CC) $^ -o $@

$(DR_UNITS_EXTRACT_TARGET): $(BUILD_DIR)/tools/dr_units_extract.o
	$(CC) $^ -o $@

$(SL_UNITS_EXTRACT_TARGET): $(BUILD_DIR)/tools/7legion_units_extract.o
	$(CC) $^ -o $@

$(SL_INFO_GEN_TARGET): $(BUILD_DIR)/tools/7legion_info_gen.o
	$(CC) $^ -o $@

$(KKND_INFO_GEN_TARGET): $(BUILD_DIR)/tools/kknd_info_gen.o
	$(CC) $^ -o $@

$(DC_GAMESTAT_GEN_TARGET): $(BUILD_DIR)/tools/dc_gamestat_gen.o
	$(CC) $^ -o $@

$(BUILD_DIR)/tools/%.o: tools/%.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(DC_SPR_EXTRACT_TARGET): $(BUILD_DIR)/tools/dc_spr_extract.o
	$(CC) $^ -o $@ -lm

$(DC_FIN_EXTRACT_TARGET): $(BUILD_DIR)/tools/dc_fin_extract.o
	$(CC) $^ -o $@

-include $(BUILD_DIR)/tools/anim_extract.d
-include $(patsubst %.c,$(BUILD_DIR)/%.d,$(DC_INFO_CONV_SOURCES))
-include $(BUILD_DIR)/tools/dr_info_gen.d
-include $(BUILD_DIR)/tools/dr_units_extract.d
-include $(BUILD_DIR)/tools/7legion_units_extract.d
-include $(BUILD_DIR)/tools/7legion_info_gen.d
-include $(BUILD_DIR)/tools/kknd_info_gen.d
-include $(BUILD_DIR)/tools/dc_gamestat_gen.d
-include $(BUILD_DIR)/tools/dc_spr_extract.d
-include $(BUILD_DIR)/tools/dc_fin_extract.d

dc-info-conv: $(DC_INFO_CONV_TARGET)

dr-info-gen: $(DR_INFO_GEN_TARGET)

dr-units-extract: $(DR_UNITS_EXTRACT_TARGET)

dark-reign-units: $(DR_UNITS_EXTRACT_TARGET)
	$(DR_UNITS_EXTRACT_TARGET) $(DARK_REIGN_ROOT)

7legion-units: $(SL_UNITS_EXTRACT_TARGET)
	$(SL_UNITS_EXTRACT_TARGET) $(SEVENTH_LEGION_ROOT)

7legion-info-gen: $(SL_INFO_GEN_TARGET)

kknd-info-gen: $(KKND_INFO_GEN_TARGET)

dark-reign-info: $(DR_INFO_GEN_TARGET)
	$(DR_INFO_GEN_TARGET) $(DARK_REIGN_ROOT) \
	    games/dark-reign/info.h games/dark-reign/info.c
	python3 tools/dr_damage_gen.py $(DARK_REIGN_ROOT) games/dark-reign/damage_table.h

7legion-info: $(SL_INFO_GEN_TARGET)
	$(SL_INFO_GEN_TARGET) $(SEVENTH_LEGION_ROOT) \
	    games/7legion/info.h games/7legion/info.c

kknd-info: $(KKND_INFO_GEN_TARGET)
	$(KKND_INFO_GEN_TARGET) $(KKND_ROOT)/UNITS.CFG \
	    games/kknd/info.h games/kknd/info.c

# Prefer the system tool: a foreign-architecture cmp earlier in PATH
# fails with "Bad CPU type" and would fail this check for the wrong reason.
CMP := $(firstword $(wildcard /usr/bin/cmp) cmp)
test-info-gen: $(DR_INFO_GEN_TARGET) $(SL_INFO_GEN_TARGET) $(KKND_INFO_GEN_TARGET)
	@rm -rf $(BUILD_DIR)/info-check
	@mkdir -p $(BUILD_DIR)/info-check/dark-reign $(BUILD_DIR)/info-check/7legion $(BUILD_DIR)/info-check/kknd
	$(DR_INFO_GEN_TARGET) $(DARK_REIGN_ROOT) $(BUILD_DIR)/info-check/dark-reign/info.h $(BUILD_DIR)/info-check/dark-reign/info.c
	$(SL_INFO_GEN_TARGET) $(SEVENTH_LEGION_ROOT) $(BUILD_DIR)/info-check/7legion/info.h $(BUILD_DIR)/info-check/7legion/info.c
	$(KKND_INFO_GEN_TARGET) $(KKND_ROOT)/UNITS.CFG $(BUILD_DIR)/info-check/kknd/info.h $(BUILD_DIR)/info-check/kknd/info.c
	$(CMP) games/dark-reign/info.h $(BUILD_DIR)/info-check/dark-reign/info.h
	$(CMP) games/dark-reign/info.c $(BUILD_DIR)/info-check/dark-reign/info.c
	python3 tools/dr_damage_gen.py $(DARK_REIGN_ROOT) $(BUILD_DIR)/info-check/dark-reign/damage_table.h
	$(CMP) games/dark-reign/damage_table.h $(BUILD_DIR)/info-check/dark-reign/damage_table.h
	$(CMP) games/7legion/info.h $(BUILD_DIR)/info-check/7legion/info.h
	$(CMP) games/7legion/info.c $(BUILD_DIR)/info-check/7legion/info.c
	$(CMP) games/kknd/info.h $(BUILD_DIR)/info-check/kknd/info.h
	$(CMP) games/kknd/info.c $(BUILD_DIR)/info-check/kknd/info.c

# ── dark-colony-info / dark-colony-gamestat ───────────────────────────────────
dark-colony-info: $(DC_INFO_CONV_TARGET)
	$(DC_INFO_CONV_TARGET) --states $(sort $(wildcard $(DARK_COLONY_ROOT)/ANIMATE/*.FIN)) > $(BUILD_DIR)/dc-animations.txt

dark-colony-gamestat: $(DC_GAMESTAT_GEN_TARGET)
	$(DC_GAMESTAT_GEN_TARGET) $(DARK_COLONY_ROOT)/GAMESTAT games/dark-colony/gamestat.h

# ── run targets ───────────────────────────────────────────────────────────────
run: $(BIN_DIR)/dark-reign
	$(BIN_DIR)/dark-reign

mission-1: $(BIN_DIR)/dark-reign
	$(BIN_DIR)/dark-reign $(DARK_REIGN_ROOT) scenario/FIXED/M01F/M01F.SCN ucfcnst0.spr

mission-2: $(BIN_DIR)/dark-reign
	$(BIN_DIR)/dark-reign $(DARK_REIGN_ROOT) scenario/FIXED/M02F/M02F.SCN ucfcnst0.spr

dark-reign: $(BIN_DIR)/dark-reign
	$(BIN_DIR)/dark-reign $(DARK_REIGN_ROOT)

dark-colony: $(BIN_DIR)/dark-colony
ifdef map
	$(BIN_DIR)/dark-colony $(DARK_COLONY_ROOT) --map $(shell echo '$(map)' | tr '[:lower:]' '[:upper:]' | sed -E 's/^(HUMAN|ALIEN)(.*)/SCENARIO\/\1\/\1\2.MAP/')
else
	$(BIN_DIR)/dark-colony $(DARK_COLONY_ROOT)
endif

dark-colony-human02: $(BIN_DIR)/dark-colony
	$(BIN_DIR)/dark-colony $(DARK_COLONY_ROOT) SCENARIO/HUMAN/HUMAN02.MAP SPRITES/TROOPER1.SPR

dark-colony-human03: $(BIN_DIR)/dark-colony
	$(BIN_DIR)/dark-colony $(DARK_COLONY_ROOT) SCENARIO/HUMAN/HUMAN03.MAP SPRITES/TROOPER1.SPR

7legion: $(BIN_DIR)/7legion
	$(BIN_DIR)/7legion data/7LEGION

kknd: $(BIN_DIR)/kknd
	$(BIN_DIR)/kknd

warcraft-2: $(BIN_DIR)/warcraft-2
	$(BIN_DIR)/warcraft-2

dune2000: $(BIN_DIR)/dune2000
	$(BIN_DIR)/dune2000

.PHONY: test-dune2000
test-dune2000: $(BIN_DIR)/tests/dune2000/test_native_import
	env SDL_VIDEODRIVER=dummy $<

$(BIN_DIR)/tests/dune2000/test_native_import: $(BUILD_DIR)/dune2000/tests/dune2000/test_native_import.o $(filter-out $(BUILD_DIR)/dune2000/driver/d_main.o,$(ALL_OBJS_dune2000))
	@mkdir -p $(dir $@)
	$(CC) $^ -o $@ $(SDL_LIBS) -lm

opend2k-build:
	@build_dir="$(OPEND2K_BUILD)"; case "$$build_dir" in /*) ;; *) build_dir="$(CURDIR)/$$build_dir";; esac; \
	$(CMAKE) -S "$(OPEND2K_SOURCE)" -B "$$build_dir" \
		-DCMAKE_BUILD_TYPE=Release -DD2K_APP_BUNDLE=OFF -DD2K_SERVER=OFF \
		-DD2K_FETCH_SDL=OFF -DD2K_FETCH_ZLIB=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
		-DCMAKE_REQUIRE_FIND_PACKAGE_SDL3=ON \
		-DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$$build_dir/bin" \
		-DCMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE="$$build_dir/bin"
	$(CMAKE) --build "$(OPEND2K_BUILD)" --config Release --target d2k --parallel $(OPEND2K_JOBS)

# Resolve paths before changing directory; Make's abspath splits paths with spaces.
define OPEND2K_PATHS
build_dir="$(OPEND2K_BUILD)"; case "$$build_dir" in /*) ;; *) build_dir="$(CURDIR)/$$build_dir";; esac; \
data_dir="$(DUNE2000_ROOT)"; case "$$data_dir" in /*) ;; *) data_dir="$(CURDIR)/$$data_dir";; esac;
endef

opend2k: opend2k-build
	@$(OPEND2K_PATHS) cd "$(OPEND2K_SOURCE)" && "$$build_dir/bin/d2k" --data "$$data_dir" $(OPEND2K_ARGS)

opend2k-check: opend2k-build
	@$(OPEND2K_PATHS) cd "$(OPEND2K_SOURCE)" && env SDL_VIDEODRIVER=dummy "$$build_dir/bin/d2k" --user-dir "$$build_dir/check-user" --data "$$data_dir" --map A1V1.MAP --balance-probe --ticks 1000 --pilot idle
	@$(OPEND2K_PATHS) cd "$(OPEND2K_SOURCE)" && env SDL_VIDEODRIVER=dummy "$$build_dir/bin/d2k" --user-dir "$$build_dir/check-user" --data "$$data_dir" --map 4PLAY1.MAP --mp-selftest

z: $(BIN_DIR)/z
	$(BIN_DIR)/z data/Z LEVEL01/LEVEL01.MAP

.PHONY: check-warcraft-2-data
check-warcraft-2-data: $(TEST_RUNNER) $(BIN_DIR)/tests/warcraft-2/test_pud
	$(RUN_W2_TESTS) $(BIN_DIR)/tests/warcraft-2/test_pud@--check-data

kknd-check: $(BIN_DIR)/kknd
	env SDL_VIDEODRIVER=dummy $(BIN_DIR)/kknd --check

anim-extract: $(ANIM_EXTRACT_TARGET)

dc-spr-extract: $(DC_SPR_EXTRACT_TARGET)

dc-fin-extract: $(DC_FIN_EXTRACT_TARGET)

# Reject new game-identity branches in shared code.
.PHONY: check-ifdefs
check-ifdefs: $(BUILD_DIR)/check_no_game_ifdefs
	@$< $$(find driver render hud interface play game sound include -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' \))

$(BUILD_DIR)/check_no_game_ifdefs: tools/check_no_game_ifdefs.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $< -o $@

# The C catalog includes private decoders; exclude their separate objects.
LOADER_CATALOG_SOURCES := $(sort $(shell find tests -maxdepth 1 -name 'loader_catalog.c'))
LOADER_RUNNER_SOURCES := $(sort $(shell find tools/test_loaders -name '*.c'))
build/test_loaders: $(LOADER_RUNNER_SOURCES)
	@mkdir -p build
	$(CC) $(CFLAGS) $^ -o $@
define LOADER_CATALOG
$(BIN_DIR)/loader-$(1): $(LOADER_CATALOG_SOURCES) $$(filter-out %/driver/d_main.o $(BUILD_DIR)/$(1)/games/$(1)/$(3).o,$$(ALL_OBJS_$(1)))
	$(CC) $(CPPFLAGS) -I. -Igames/$(1) $(CFLAGS) $(SDL_CFLAGS) -D$(2) $(5) -DRTS_WORLD_Y_UP=$(4) -DLOADER_FIXTURES $$^ $(SDL_LIBS) -lm -o $$@
loader-catalogs: $(BIN_DIR)/loader-$(1)
test-loader-$(1): $(TEST_RUNNER) $(BIN_DIR)/loader-$(1)
	$(TEST_RUNNER) -j 1 -t $(TEST_BUDGET) $(BIN_DIR)/loader-$(1)@--fixtures
endef
$(eval $(call LOADER_CATALOG,dark-colony,DC,none,1,-DRTS_GAME_DARK_COLONY))
$(eval $(call LOADER_CATALOG,dark-reign,DR,w_spr,0))
$(eval $(call LOADER_CATALOG,7legion,SL,w_bim,0))
$(eval $(call LOADER_CATALOG,kknd,KK,w_spr,0))
LOADER_TEST_CASES := $(addprefix $(BIN_DIR)/loader-,dark-colony dark-reign 7legion kknd)
test-loaders: $(TEST_RUNNER) $(LOADER_TEST_CASES)
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(TEST_BUDGET) $(addsuffix @--fixtures,$(LOADER_TEST_CASES))

test-headless: test-dark-colony
test-ai: test-soak

NETWORK_TEST_SOURCES := $(sort $(shell find tests/network -name '*.c'))
NETWORK_TEST_OBJS := $(patsubst %.c,$(BUILD_DIR)/model-test-dark-colony/%.o,$(NETWORK_TEST_SOURCES))
-include $(NETWORK_TEST_OBJS:.o=.d)
$(BIN_DIR)/test_network: $(NETWORK_TEST_OBJS) $(dark-colony_TEST_ENGINE_OBJS) | $(BIN_DIR)
	$(CC) $^ -o $@ $(SDL_LIBS) -lm

.PHONY: test-network
NETWORK_TEST_CASES := $(addprefix $(BIN_DIR)/test_network@,--commands --session --lan-discovery --handoff \
    $(addprefix --mode-,0 1 2 3 4 5 6 7 8 9 10 11 12 13 14))
QUICK_NETWORK_TEST_CASES := $(addprefix $(BIN_DIR)/test_network@,--commands --session --lan-discovery \
    $(addprefix --mode-,3 4 6 12))
test-network: $(TEST_RUNNER) $(BIN_DIR)/test_network
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(SOAK_BUDGET) $(NETWORK_TEST_CASES)

# Use the same game flags and header dependencies as the model suites.
define MODEL_COMMAND_TEST
$(1)_COMMAND_OBJ := $(BUILD_DIR)/model-test-$(1)/$(MODEL_COMMAND_TEST_SOURCE:.c=.o)
$(BIN_DIR)/test_model_commands_$(1): $$($(1)_COMMAND_OBJ) $$($(1)_TEST_ENGINE_OBJS) | $(BIN_DIR)
	$(CC) $$^ -o $$@ $(SDL_LIBS) -lm
-include $$($(1)_COMMAND_OBJ:.o=.d)
endef
$(eval $(call MODEL_COMMAND_TEST,dark-colony))
$(eval $(call MODEL_COMMAND_TEST,dark-reign))

test-model-commands: $(TEST_RUNNER) $(BIN_DIR)/test_model_commands_dark-colony $(BIN_DIR)/test_model_commands_dark-reign
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(TEST_BUDGET) $(BIN_DIR)/test_model_commands_dark-colony $(BIN_DIR)/test_model_commands_dark-reign

help:
	@echo "Usage: make [target]"
	@echo ""
	@echo "Build:"
	@echo "  make PLATFORM=embedded [game]  - static libraries for embedded hosts"
	@echo "  all                  Build all seven game binaries (default)"
	@echo "  android              Build Android debug APKs (requires SDK and JDK)"
	@echo "  clean                Remove build directory"
	@echo ""
	@echo "Run games:"
	@echo "  run                  Dark Reign (multiplayer map)"
	@echo "  dark-reign           Dark Reign (Freedom Guard Mission 01)"
	@echo "  mission-1            Dark Reign campaign mission 1"
	@echo "  mission-2            Dark Reign campaign mission 2"
	@echo "  dark-colony          Dark Colony (default: HUMAN01)"
	@echo "  dark-colony map=X    Dark Colony scenario (e.g. human02, alien03)"
	@echo "  dark-colony-human02  Dark Colony HUMAN02 scenario"
	@echo "  7legion              7th Legion"
	@echo "  kknd                 KKnD"
	@echo "  warcraft-2           Warcraft II (data/WAR2/ALAMO.PUD)"
	@echo "  dune2000             Dune 2000 (Data/Maps/2play1.map)"
	@echo "  opend2k-build        Build the separate OpenD2K engine (requires CMake and SDL3)"
	@echo "  opend2k              Run OpenD2K with Dune 2000 data"
	@echo "  z                    Z (data/Z/LEVEL01)"
	@echo ""
	@echo "Tools:"
	@echo "  dc-info-conv         Build the FIN/SPR inspector and state exporter"
	@echo "  dc-fin-extract       Extract a Dark Colony FIN file as JSON"
	@echo "  dark-reign-info      Regenerate Dark Reign info.c and info.h"
	@echo "  dark-reign-units     Print retail Dark Reign UNITS.TXT stats"
	@echo "  7legion-units        Print retail 7th Legion unit stats (legion.exe + stuff.dat)"
	@echo "  7legion-info         Regenerate 7th Legion info.c and info.h"
	@echo "  kknd-info            Regenerate KKnD info.c and info.h"
	@echo ""
	@echo "Test / check:"
	@echo "  opend2k-check        Run OpenD2K headless campaign and multiplayer checks"
	@echo "  test-dune2000       Verify native map selection, placement, sprites, and movement"
	@echo "  test                 Run quick headless tests in parallel (5s per test)"
	@echo "  test-soak            Run full-game AI, menu animation and network stress tests"
	@echo "  test-info-gen        Verify generated info.c and info.h files are current"
	@echo "  kknd-check           Headless smoke check for KKnD"
	@echo "  test-starcraft       Native asset, menu, HUD, portrait and movement checks"
	@echo "  test-sc-spells       Headless spell timing without sprite sheets"
	@echo "  test-sc-traces       Compare headless events with OpenBW and save replay"
	@echo "  starcraft            Original StarCraft menu and first Terran map"
	@echo "  starcraft-unpack     Extract local ISO and all installer/game MPQ entries"
	@echo "  starcraft-maps       Extract installed SCM/SCX maps for multiplayer"
	@echo "  test-warcraft-2      Worker, native HUD and PUD tests (needs data/WAR2)"
	@echo "  check-warcraft-2-data  Check CD 2X archives and maps (optional WAR2_TEST_ROOT)"
	@echo ""
	@echo "Smoke tests (headless):"
	@echo "  env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check"
	@echo "  env SDL_VIDEODRIVER=dummy build/bin/dark-reign --check"
	@echo "  env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check"
	@echo "  env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /tmp/dc.bmp"
	@echo ""
	@echo "Tools:"
	@echo "  anim-extract         Build the anim_extract tool"
	@echo "  dc-spr-extract       Build the dc_spr_extract tool (SPR → BMP sheets)"
	@echo "  dark-colony-info     Export raw FIN state rows to build/dc-animations.txt"
	@echo "  dark-colony-gamestat Regenerate Dark Colony gamestat.h from game data"

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)


# Per-game GAME_TARGET and MODEL_TESTS_FOR_GAME templates include their own
# .d files; no global find needed.

# One-time OpenKrush economy and sidebar import; runtime uses committed C rows.
KKND_RULES_IMPORT_SOURCES := $(sort $(shell find tools/kknd_rules_import -name '*.c'))
build/kknd_rules_import: $(KKND_RULES_IMPORT_SOURCES)
	@mkdir -p build
	$(CC) $(CFLAGS) $^ -o $@

# StarCraft: native assets are unpacked locally; no MPQ dependency at runtime.
.PHONY: starcraft starcraft-catalog starcraft-unpack starcraft-maps
starcraft: $(BIN_DIR)/starcraft starcraft-maps
	$(BIN_DIR)/starcraft
starcraft-catalog: $(BIN_DIR)/starcraft
	$(BIN_DIR)/starcraft --map catalog
SC_IMPORT_SOURCES := $(sort $(shell find tools/sc_import -name '*.c'))
SC_CATALOG_SOURCES := $(sort $(shell find tools/sc_catalog -name '*.c'))
build/stormlib/libstorm.a: reference/StormLib/CMakeLists.txt
	$(CMAKE) -S reference/StormLib -B build/stormlib -DSTORM_SKIP_INSTALL=ON -DCMAKE_BUILD_TYPE=Release
	$(CMAKE) --build build/stormlib --parallel
build/sc_import: $(SC_IMPORT_SOURCES) build/stormlib/libstorm.a
	$(CC) $(CFLAGS) -Ireference/StormLib/src -c $(SC_IMPORT_SOURCES) -o build/sc_import.o
	$(CXX) build/sc_import.o build/stormlib/libstorm.a -lz -lbz2 -o $@
build/sc_catalog: $(SC_CATALOG_SOURCES)
	@mkdir -p build
	$(CC) $(CFLAGS) $^ -o $@
starcraft-unpack: build/sc_import
	mkdir -p data/STARCRAFT/disc
	bsdtar -xf data/STARCRAFT/StarCraft.iso -C data/STARCRAFT/disc
	(cat reference/stargus/mpqlist.txt; printf '\nfiles\\stardat.mpq\nfiles\\broodat.mpq\n'; sed 's/^/files\\/' reference/stargus/mpqlist.txt) > build/sc-listfile.txt
	build/sc_import data/STARCRAFT/disc/INSTALL.EXE data/STARCRAFT/install build/sc-listfile.txt
	build/sc_import data/STARCRAFT/install/files/stardat.mpq data/STARCRAFT/native reference/stargus/mpqlist.txt
	$(MAKE) starcraft-maps

starcraft-maps: build/sc_import
	build/sc_import --maps data/STARCRAFT/install/multimaps data/STARCRAFT/maps

SC_TEST_SOURCES := $(sort $(shell find tests/starcraft -name 'test_*.c'))
SC_TEST_BINS := $(patsubst tests/starcraft/%.c,$(BIN_DIR)/tests/starcraft/%,$(SC_TEST_SOURCES))
SC_TEST_OBJS := $(filter-out $(BUILD_DIR)/starcraft/driver/d_main.o,$(ALL_OBJS_starcraft))
SC_TEST_LIB := $(BUILD_DIR)/libstarcraft_test.a
# Pull in the game hooks even when engine objects supply weak defaults.
ifeq ($(shell uname -s),Darwin)
SC_TEST_LINK := -Wl,-force_load,$(SC_TEST_LIB)
else
SC_TEST_LINK := -Wl,--whole-archive $(SC_TEST_LIB) -Wl,--no-whole-archive
endif
$(SC_TEST_LIB): $(SC_TEST_OBJS) Makefile
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcs $@ $(SC_TEST_OBJS)
$(BUILD_DIR)/starcraft/tests/%.o: tests/starcraft/%.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) -DRTS_WORLD_Y_UP=0 -DRTS_GAME_STARCRAFT -I./games/starcraft $(CFLAGS) $(DEPFLAGS) $(SDL_CFLAGS) -c $< -o $@
$(BIN_DIR)/tests/starcraft/%: $(BUILD_DIR)/starcraft/tests/%.o $(SC_TEST_LIB)
	@mkdir -p $(dir $@)
	$(CC) $< $(SC_TEST_LINK) -o $@ $(SDL_LIBS) -lm
-include $(wildcard $(BUILD_DIR)/starcraft/tests/*.d)
.PHONY: test-sc-traces
test-sc-traces: $(TEST_RUNNER) $(BIN_DIR)/tests/starcraft/test_trace_format $(BIN_DIR)/tests/starcraft/test_trace
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(TEST_RUNNER) -j 2 -t $(TEST_BUDGET) $(filter-out $(TEST_RUNNER),$^)

.PHONY: test-sc-spells
test-sc-spells: $(BIN_DIR)/tests/starcraft/test_iscript
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $< --headless-spells

.PHONY: test-starcraft
test-starcraft: $(TEST_RUNNER) $(filter-out %/test_ai,$(SC_TEST_BINS)) starcraft-maps
	$(TEST_RUNNER) -j $(TEST_JOBS) -t $(TEST_BUDGET) $(filter-out %/test_ai,$(SC_TEST_BINS))

.PHONY: test-cinematic
test-cinematic: $(BIN_DIR)/cinematic-starcraft $(BIN_DIR)/starcraft
	@set -e; export SDL_VIDEODRIVER=dummy; \
	replay_dir=$$(mktemp -d); trap 'rm -f "$$replay_dir/scene.ortsdemo" "$$replay_dir/truncated.ortsdemo"; rmdir "$$replay_dir"' EXIT; \
	$< --record data/STARCRAFT 'data/STARCRAFT/maps/(4)tarsonis orbital.scm/staredit/scenario.chk' cinematics/zero-manifest.cue "$$replay_dir/scene.ortsdemo"; \
	$< --verify-demo data/STARCRAFT "$$replay_dir/scene.ortsdemo"; \
	$(BIN_DIR)/starcraft --demo-check "$$replay_dir/scene.ortsdemo"; \
	sz=$$(wc -c < "$$replay_dir/scene.ortsdemo"); \
	dd if="$$replay_dir/scene.ortsdemo" of="$$replay_dir/truncated.ortsdemo" bs=1 count=$$((sz - 1)) 2>/dev/null; \
	if $(BIN_DIR)/starcraft --demo-check "$$replay_dir/truncated.ortsdemo"; then exit 1; fi

.PHONY: starcraft-attract
starcraft-attract: $(BIN_DIR)/cinematic-starcraft
	SDL_VIDEODRIVER=dummy $< --record data/STARCRAFT 'data/STARCRAFT/maps/(4)tarsonis orbital.scm/staredit/scenario.chk' cinematics/starcraft-attract.cue $(BUILD_DIR)/starcraft-attract.ortsdemo
	cp $(BUILD_DIR)/starcraft-attract.ortsdemo data/STARCRAFT/demo1.ortsdemo

QUICK_TEST_BINS := $(filter-out %/test_ai_skirmish %/test_ai_factions %/test_menu,$(dark-colony_TEST_BINS)) \
    $(dark-reign_TEST_BINS) $(7legion_TEST_BINS) $(kknd_TEST_BINS) \
    $(filter-out %/test_ai %/test_ai_game,$(warcraft-2_TEST_BINS)) $(filter-out %/test_ai,$(SC_TEST_BINS)) \
    $(filter-out %/test_ai,$(z_TEST_BINS)) $(rustfront_TEST_BINS) $(BIN_DIR)/tests/dark-colony/test_menu \
    $(BIN_DIR)/test_network $(BIN_DIR)/test_model_commands_dark-colony \
    $(BIN_DIR)/test_model_commands_dark-reign $(DC_LAYOUT_TEST_TARGET)
QUICK_TEST_CASES := $(filter-out $(BIN_DIR)/test_network $(BIN_DIR)/tests/dark-colony/test_menu $(BIN_DIR)/tests/dark-colony/test_campaign $(BIN_DIR)/tests/rustfront/test_balance,$(QUICK_TEST_BINS)) \
    $(BIN_DIR)/tests/dark-colony/test_menu@--quick $(BIN_DIR)/tests/dark-colony/test_campaign@--quick \
    $(BIN_DIR)/tests/rustfront/test_balance@--quick $(QUICK_NETWORK_TEST_CASES)
SOAK_TEST_BINS := $(BIN_DIR)/tests/dark-colony/test_ai_skirmish $(BIN_DIR)/tests/dark-colony/test_campaign \
    $(BIN_DIR)/tests/dark-colony/test_ai_factions $(BIN_DIR)/tests/dark-colony/test_menu \
    $(BIN_DIR)/tests/starcraft/test_ai $(BIN_DIR)/tests/warcraft-2/test_ai \
    $(BIN_DIR)/tests/warcraft-2/test_ai_game $(BIN_DIR)/tests/z/test_ai $(BIN_DIR)/tests/rustfront/test_balance $(BIN_DIR)/test_network
SOAK_TEST_CASES := $(filter-out $(BIN_DIR)/test_network,$(SOAK_TEST_BINS)) $(NETWORK_TEST_CASES)
test: check-ifdefs test-info-gen test-loaders $(TEST_RUNNER) $(QUICK_TEST_BINS) starcraft-maps
	$(RUN_W2_TESTS) -j $(TEST_JOBS) -t $(TEST_BUDGET) $(QUICK_TEST_CASES)
test-soak: $(TEST_RUNNER) $(SOAK_TEST_BINS) starcraft-maps
	$(RUN_W2_TESTS) -j $(TEST_JOBS) -t $(SOAK_BUDGET) $(SOAK_TEST_CASES)
endif
