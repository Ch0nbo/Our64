# PC tests for the player's portable parts. make -C tests
CC	?=	cc
CFLAGS	:=	-std=gnu11 -O1 -g -Wall -Wextra -I../player/source
BUILD	:=	build
TESTS	:=	test_saves test_states test_input test_prompt test_notices test_pause test_library test_setup test_tpak test_rsp_lle test_gb_tower test_usbfs test_covers test_lwp_heap test_gameopt test_fixes test_speed test_update test_si_timing test_mk64_pace test_frame_pace test_romzip test_cheats test_cheats_m32 test_cheatstate test_cheatstate_m32 test_cheatsearch test_cheatsearch_m32 test_cheats_ui test_cheats_ui_m32

.PHONY: all clean shots
all: $(addprefix $(BUILD)/,$(TESTS))
	@for t in $(TESTS); do echo "$$t:"; $(BUILD)/$$t || exit 1; done

# The JIT code heap (bench/source/lwp_heap.c), its coreinit calls on malloc (stub/).
$(BUILD)/test_lwp_heap: test_lwp_heap.c ../bench/source/lwp_heap.c stub/coreinit/memexpheap.h stub/wut_types.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast -Istub -I../bench/shim -o $@ test_lwp_heap.c

$(BUILD)/test_saves: test_saves.c ../player/source/saves.c ../player/source/saves.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_saves.c ../player/source/saves.c

$(BUILD)/test_states: test_states.c ../player/source/states.c ../player/source/states.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_states.c ../player/source/states.c -lz

$(BUILD)/test_input: test_input.c ../player/source/input.c ../player/source/input.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_input.c ../player/source/input.c -lm

$(BUILD)/test_prompt: test_prompt.c ../player/source/prompt.c ../player/source/prompt.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_prompt.c ../player/source/prompt.c

$(BUILD)/test_notices: test_notices.c ../player/source/notices.c ../player/source/notices.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_notices.c ../player/source/notices.c

$(BUILD)/test_pause: test_pause.c ../player/source/pause.c ../player/source/pause.h ../player/source/prompt.c ../player/source/states.h ../player/source/theme.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_pause.c ../player/source/pause.c ../player/source/prompt.c ../player/source/theme.c -lm

$(BUILD)/test_library: test_library.c ../player/source/library.c ../player/source/library.h ../player/source/prompt.c ../player/source/saves.c ../player/source/gamedb.c ../player/source/theme.c ../player/source/romzip.c ../player/source/romzip.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_library.c ../player/source/library.c ../player/source/prompt.c ../player/source/saves.c ../player/source/gamedb.c ../player/source/theme.c ../player/source/romzip.c -lm -lz

$(BUILD)/test_setup: test_setup.c ../player/source/setup.c ../player/source/setup.h ../player/source/input.c ../player/source/prompt.c ../player/source/pause.c ../player/source/theme.c ../player/source/update.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_setup.c ../player/source/setup.c ../player/source/input.c ../player/source/prompt.c ../player/source/pause.c ../player/source/theme.c ../player/source/update.c -lm -lz

$(BUILD)/test_tpak: test_tpak.c ../player/source/tpak.c ../player/source/tpak.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -I../third_party/minilzo -o $@ test_tpak.c ../player/source/tpak.c ../third_party/minilzo/minilzo.c

$(BUILD)/test_covers: test_covers.c ../player/source/covers.c ../player/source/covers.h ../player/source/covertitles.c ../player/source/covertitles_find.c ../player/source/covertitles.h ../player/source/covercodes.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_covers.c ../player/source/covers.c ../player/source/covertitles.c ../player/source/covertitles_find.c ../player/source/covercodes.c

$(BUILD)/test_gameopt: test_gameopt.c ../player/source/gameopt.c ../player/source/gameopt.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_gameopt.c ../player/source/gameopt.c

$(BUILD)/test_update: test_update.c ../player/source/update.c ../player/source/update.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_update.c ../player/source/update.c -lz

$(BUILD)/test_romzip: test_romzip.c ../player/source/romzip.c ../player/source/romzip.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_romzip.c ../player/source/romzip.c -lz

# cheats.c's realloc is test_cheats.c's test_realloc, which fails when asked to.
# test_cheats_m32: the same with a 32-bit long, as on the Wii U, and UBSan.
# CHEATS_TXT: the bundled list and Our64's own list, read by test_cheats.c.
CHEATS_M32 := -m32 -fsanitize=undefined -fno-sanitize-recover
CHEATS_DB  := $(CURDIR)/../third_party/mupencheat/mupencheat.txt
CHEATS_OWN := $(CURDIR)/../third_party/mupencheat/our64cheat.txt
CHEATS_TXT := -DOUR64_CHEATDB_TXT='"$(CHEATS_DB)"' -DOUR64_OWNCHEATS_TXT='"$(CHEATS_OWN)"'
$(BUILD)/test_cheats: test_cheats.c ../player/source/cheats.c ../player/source/cheats.h $(CHEATS_DB) $(CHEATS_OWN)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -Drealloc=test_realloc -c -o $(BUILD)/cheats.o ../player/source/cheats.c
	$(CC) $(CFLAGS) $(CHEATS_TXT) -o $@ test_cheats.c $(BUILD)/cheats.o

$(BUILD)/test_cheats_m32: test_cheats.c ../player/source/cheats.c ../player/source/cheats.h $(CHEATS_DB) $(CHEATS_OWN)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CHEATS_M32) -Drealloc=test_realloc -c -o $(BUILD)/cheats_m32.o ../player/source/cheats.c
	$(CC) $(CFLAGS) $(CHEATS_M32) $(CHEATS_TXT) -o $@ test_cheats.c $(BUILD)/cheats_m32.o

# test_cheatstate_m32: a 32-bit long, as on the Wii U, and UBSan (CHEATS_M32).
$(BUILD)/test_cheatstate: test_cheatstate.c ../player/source/cheatstate.c ../player/source/cheatstate.h ../player/source/cheats.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_cheatstate.c ../player/source/cheatstate.c

$(BUILD)/test_cheatstate_m32: test_cheatstate.c ../player/source/cheatstate.c ../player/source/cheatstate.h ../player/source/cheats.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CHEATS_M32) -o $@ test_cheatstate.c ../player/source/cheatstate.c

# cheatsearch.c's CSEARCH_MALLOC and CSEARCH_FREE are test_cheatsearch.c's
# test_malloc and test_free (failing when asked to, counting what is held);
# _m32 as above.
CSEARCH_HOOKS := -DCSEARCH_MALLOC=test_malloc -DCSEARCH_FREE=test_free
$(BUILD)/test_cheatsearch: test_cheatsearch.c ../player/source/cheatsearch.c ../player/source/cheatsearch.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CSEARCH_HOOKS) -c -o $(BUILD)/cheatsearch.o ../player/source/cheatsearch.c
	$(CC) $(CFLAGS) -o $@ test_cheatsearch.c $(BUILD)/cheatsearch.o

$(BUILD)/test_cheatsearch_m32: test_cheatsearch.c ../player/source/cheatsearch.c ../player/source/cheatsearch.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CHEATS_M32) $(CSEARCH_HOOKS) -c -o $(BUILD)/cheatsearch_m32.o ../player/source/cheatsearch.c
	$(CC) $(CFLAGS) $(CHEATS_M32) -o $@ test_cheatsearch.c $(BUILD)/cheatsearch_m32.o

# The Cheats page's logic; pause.c for the confirm's exit_ask_ and pause_button_rect;
# cheats.c for Make a code's next name, code line and name check;
# _m32 as above.
CHEATS_UI_SRC := ../player/source/cheats_ui.c ../player/source/cheats.c ../player/source/pause.c ../player/source/prompt.c ../player/source/theme.c
$(BUILD)/test_cheats_ui: test_cheats_ui.c $(CHEATS_UI_SRC) ../player/source/cheats_ui.h ../player/source/cheats.h ../player/source/cheatsearch.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_cheats_ui.c $(CHEATS_UI_SRC) -lm

$(BUILD)/test_cheats_ui_m32: test_cheats_ui.c $(CHEATS_UI_SRC) ../player/source/cheats_ui.h ../player/source/cheats.h ../player/source/cheatsearch.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CHEATS_M32) -o $@ test_cheats_ui.c $(CHEATS_UI_SRC) -lm

FIXES_SRC := ../player/source/fixes.c ../player/source/gamedb.c ../player/source/covertitles.c ../player/source/covertitles_find.c ../player/source/covercodes.c
$(BUILD)/test_fixes: test_fixes.c $(FIXES_SRC) ../player/source/fixes.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_fixes.c $(FIXES_SRC)

$(BUILD)/test_speed: test_speed.c ../player/source/speed.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_speed.c

$(BUILD)/test_si_timing: test_si_timing.c ../player/source/si_timing.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_si_timing.c

$(BUILD)/test_mk64_pace: test_mk64_pace.c ../player/source/mk64_pace.h ../player/source/frame_pace.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_mk64_pace.c

$(BUILD)/test_frame_pace: test_frame_pace.c ../player/source/frame_pace.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_frame_pace.c

# cxd4 (vendored) at -O2, as in the player; its own warnings off.
CXD4	:=	../third_party/cxd4
CXD4_SRC :=	su.c vu/vu.c vu/multiply.c vu/add.c vu/select.c vu/logical.c vu/divide.c
$(BUILD)/test_rsp_lle: test_rsp_lle.c ../player/source/rsp_lle.c ../player/source/rsp_lle.h $(addprefix $(CXD4)/,$(CXD4_SRC))
	@mkdir -p $(BUILD)/cxd4/vu
	@for f in $(CXD4_SRC); do $(CC) -std=gnu11 -O2 -g -w -c $(CXD4)/$$f -o $(BUILD)/cxd4/$${f%.c}.o || exit 1; done
	$(CC) $(CFLAGS) -O2 -I$(CXD4) -o $@ test_rsp_lle.c ../player/source/rsp_lle.c $(addprefix $(BUILD)/cxd4/,$(CXD4_SRC:.c=.o))

# The GB Tower's program in C against cxd4 (built by the rule above).
$(BUILD)/test_gb_tower: test_gb_tower.c ../player/source/gb_tower_hle.c ../player/source/gb_tower_hle.h $(BUILD)/test_rsp_lle
	$(CC) $(CFLAGS) -O2 -I$(CXD4) -o $@ test_gb_tower.c ../player/source/gb_tower_hle.c ../player/source/rsp_lle.c \
		$(addprefix $(BUILD)/cxd4/,$(CXD4_SRC:.c=.o))

# USB drives (usbfs.c) on disk images. test_usbfs and FatFs get ASan and UBSan:
# the images include broken volumes. make_disk makes the images with a
# read-write FatFs: its own copies of the sources beside tests/fatfs_rw/ffconf.h
# (ff.h includes "ffconf.h" from its own folder first, so -I cannot swap it).
FATFS	:=	../third_party/fatfs
FATFS_SRC :=	ff.c ff.h diskio.h ffunicode.c
SAN	:=	-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
USBFS_IMGS :=	$(BUILD)/usbfs-images
$(BUILD)/fatfs_ro/%.o: $(FATFS)/%.c $(addprefix $(FATFS)/,$(FATFS_SRC) ffconf.h)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O1 -g -w $(SAN) -c $< -o $@

$(BUILD)/make_disk: make_disk.c usbfs_diskio_file.c fatfs_rw/ffconf.h $(addprefix $(FATFS)/,$(FATFS_SRC))
	@mkdir -p $(BUILD)/fatfs_rw
	cp $(addprefix $(FATFS)/,$(FATFS_SRC)) fatfs_rw/ffconf.h $(BUILD)/fatfs_rw/
	$(CC) -std=gnu11 -O1 -g -w -c $(BUILD)/fatfs_rw/ff.c -o $(BUILD)/fatfs_rw/ff.o
	$(CC) -std=gnu11 -O1 -g -w -c $(BUILD)/fatfs_rw/ffunicode.c -o $(BUILD)/fatfs_rw/ffunicode.o
	$(CC) $(CFLAGS) -I$(BUILD)/fatfs_rw -o $@ make_disk.c usbfs_diskio_file.c $(BUILD)/fatfs_rw/ff.o $(BUILD)/fatfs_rw/ffunicode.o

$(USBFS_IMGS): $(BUILD)/make_disk
	$(BUILD)/make_disk $(BUILD)
	@touch $@

$(BUILD)/test_usbfs: test_usbfs.c usbfs_diskio_file.c ../player/source/usbfs.c ../player/source/usbfs.h \
		$(BUILD)/fatfs_ro/ff.o $(BUILD)/fatfs_ro/ffunicode.o $(USBFS_IMGS)
	$(CC) $(CFLAGS) $(SAN) -I$(FATFS) -o $@ test_usbfs.c usbfs_diskio_file.c ../player/source/usbfs.c \
		$(BUILD)/fatfs_ro/ff.o $(BUILD)/fatfs_ro/ffunicode.o

# Every screen drawn on the PC with the console's drawing code and font: results/shots.
LIBGUI	:=	../third_party/libgui/source
SHOTS_GUI :=	libgui/GuiGeometry libgui/GuiPaint libgui/GuiTextRenderer libgui/GuiMeshCache drivers/Mutex
SHOTS_C	:=	pause.c prompt.c setup.c input.c library.c notices.c saves.c gamedb.c states.c theme.c covers.c covertitles.c covertitles_find.c covercodes.c fixes.c update.c romzip.c cheats_ui.c cheats.c cheatsearch.c
SHOTS_FLAGS :=	-O1 -g -I../player/source -I$(LIBGUI) -I$(LIBGUI)/libgui $(shell pkg-config --cflags freetype2 libpng)
$(BUILD)/ui_shots: ui_shots.cpp ../player/source/ui_draw.cpp ../player/source/ui_draw.h ../player/source/ui.h \
		$(addprefix ../player/source/,$(SHOTS_C)) $(addprefix $(LIBGUI)/,$(addsuffix .cpp,$(SHOTS_GUI)))
	@mkdir -p $(BUILD)/shots
	@for f in $(SHOTS_C); do $(CC) -std=gnu11 $(SHOTS_FLAGS) -w -c ../player/source/$$f -o $(BUILD)/shots/$${f%.c}.o || exit 1; done
	@for f in $(SHOTS_GUI); do o=$(BUILD)/shots/$$(basename $$f).o; [ $$o -nt $(LIBGUI)/$$f.cpp ] || \
		$(CXX) -std=gnu++17 $(SHOTS_FLAGS) -w -c $(LIBGUI)/$$f.cpp -o $$o || exit 1; done
	$(CXX) -std=gnu++17 $(SHOTS_FLAGS) -Wall -o $@ ui_shots.cpp ../player/source/ui_draw.cpp $(BUILD)/shots/*.o \
		$(shell pkg-config --libs freetype2 libpng libturbojpeg) -lz -lm

shots: $(BUILD)/ui_shots
	$(BUILD)/ui_shots
	$(BUILD)/ui_shots --theme comrade --out ../results/shots/comrade

clean:
	rm -rf $(BUILD)
