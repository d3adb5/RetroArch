# Notices in the look of a style file: gfx/gfx_widgets_style.c through
# the calls gfx_widgets.c and the widgets hold, their draws recorded.
# `./gfx_widgets_style_test log` prints the unstyled draws (`log styled`
# the styled ones), to compare two versions; EXTRA_CFLAGS=-DNO_STYLE
# builds it over a version without the style.
TARGET := gfx_widgets_style_test$(EXE)

ROOT   := ../../..
LRC    := $(ROOT)/libretro-common

SOURCES := gfx_widgets_style_test.c \
           ../gfx_widgets_sanitize/stubs_retroarch.c \
           $(LRC)/queues/task_queue.c \
           $(LRC)/string/stdstring.c \
           $(LRC)/compat/compat_strl.c \
           $(LRC)/encodings/encoding_utf.c \
           $(LRC)/rthreads/rthreads.c \
           $(LRC)/rthreads/retro_eventcount.c \
           $(LRC)/file/file_path.c \
           $(LRC)/lists/string_list.c \
           $(LRC)/time/rtime.c

CFLAGS  += -Wall -std=gnu99 -Werror=declaration-after-statement -g1 -O1 \
           -DRC_CLIENT_SUPPORTS_HASH \
           -DHAVE_THREADS -DHAVE_MENU -DHAVE_GFX_WIDGETS -DHAVE_CHEEVOS \
           -DHAVE_SCREENSHOTS -I$(ROOT) -I$(LRC)/include \
           -I$(ROOT)/deps/rcheevos/include $(EXTRA_CFLAGS)
LDFLAGS += -lpthread -lm

ifneq ($(SANITIZER),)
   CFLAGS  := -fsanitize=$(SANITIZER) -fno-omit-frame-pointer $(CFLAGS)
   LDFLAGS := -fsanitize=$(SANITIZER) $(LDFLAGS)
endif

all: $(TARGET)

$(TARGET): $(SOURCES) $(ROOT)/gfx/gfx_widgets.c \
      $(wildcard $(ROOT)/gfx/gfx_widgets_style.*) \
      $(wildcard $(ROOT)/gfx/widgets/*.c)
	$(CC) $(CFLAGS) $(SOURCES) $(LDFLAGS) -o $@

check: $(TARGET)
	$(RUNNER) ./$(TARGET)

clean:
	rm -f gfx_widgets_style_test gfx_widgets_style_test.exe

.PHONY: all check clean
