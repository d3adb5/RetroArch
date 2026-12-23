TARGET := netplay_own_password_test

CORE_DIR = ../../..
SOURCE   := $(CORE_DIR)/network/netplay/netplay_own_password.c
STRL     := $(CORE_DIR)/libretro-common/compat/compat_strl.c
INCDIRS  := -I$(CORE_DIR)/libretro-common/include -I$(CORE_DIR)

CC     ?= gcc
PYTHON ?= python3

# For e2e: a built retroarch, and the core of samples/network/netplay_e2e.
RETROARCH ?= $(CORE_DIR)/retroarch
CORE      ?=

CFLAGS += -std=gnu99 -O1 -g1 -Wall -Werror=implicit-function-declaration \
	$(INCDIRS) -DRARCH_INTERNAL -DHAVE_NETWORKING

ifneq ($(SAN),)
   SANITIZER := $(SAN)
endif
ifneq ($(SANITIZER),)
   CFLAGS  := -fsanitize=$(SANITIZER) -fno-omit-frame-pointer $(CFLAGS)
   LDFLAGS := -fsanitize=$(SANITIZER) $(LDFLAGS)
endif

all: $(TARGET)

# The shipping file is compiled into the test, with stand-ins around it.
$(TARGET): netplay_own_password_test.c $(SOURCE) $(STRL)
	$(CC) $(CFLAGS) -o $@ netplay_own_password_test.c $(STRL) $(LDFLAGS)

check: $(TARGET)
	./$(TARGET)

e2e:
	$(PYTHON) netplay_own_password_e2e.py $(RETROARCH) $(CORE)

clean:
	rm -f $(TARGET) $(TARGET).exe

.PHONY: all check e2e clean
