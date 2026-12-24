# frontend/drivers/android_retroid.c, the Retroid fork's part of the
# Android frontend, against stand-ins for Java and the frontend. The JNI
# helpers it borrows are taken out of platform_unix.c at build time.
include ../../sample_objdir.mk

TARGET   := android_retroid_test$(EXE)
CORE_DIR := ../../..
LRC      := $(CORE_DIR)/libretro-common
SOURCE   := $(CORE_DIR)/frontend/drivers/android_retroid.c
PLATFORM := $(CORE_DIR)/frontend/drivers/platform_unix.c
EXTRACT  := ../android_second_surface/extract.awk

SOURCES := android_retroid_test.c \
           $(LRC)/compat/compat_strl.c
OBJS    := $(call sample_objs,$(SOURCES:.c=.o))
CFLAGS  += -std=gnu99 -Wall -Werror=declaration-after-statement \
           -Werror=implicit-function-declaration -g1 -O1 \
           -I$(CORE_DIR)/tools/platform_stubs/android -I$(LRC)/include \
           -I$(CORE_DIR) -I$(CORE_DIR)/deps/rcheevos/include -I. \
           -DRARCH_INTERNAL -DHAVE_MENU -DHAVE_NETWORKING -DHAVE_CHEEVOS

ifneq ($(SANITIZER),)
   CFLAGS  := -fsanitize=$(SANITIZER) -fno-omit-frame-pointer $(CFLAGS)
   LDFLAGS := -fsanitize=$(SANITIZER) $(LDFLAGS)
endif

all: $(TARGET)

android_env_driver.h: $(EXTRACT) $(PLATFORM)
	awk -v FUNCS=android_env_exception,android_env_jstring_copy,android_env_string_extra \
	   -f $(EXTRACT) $(PLATFORM) > $@.tmp
	mv $@.tmp $@

android_retroid_test.o: android_retroid_test.c android_env_driver.h $(SOURCE)
	$(CC) -c -o $@ $< $(CFLAGS)

$(SAMPLE_OBJDIR)/%.o: $$(call sample_src,$$*).c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS)

$(TARGET): $(OBJS)
	$(CC) -o $@ $^ $(LDFLAGS)

check: all
	$(RUNNER) ./$(TARGET)

clean:
	@sample_objdir="$(SAMPLE_OBJDIR)"; rm -rf "$${sample_objdir:?}"
	rm -f android_retroid_test android_retroid_test.exe \
	      android_retroid_test.o android_env_driver.h \
	      android_env_driver.h.tmp

.PHONY: all check clean
