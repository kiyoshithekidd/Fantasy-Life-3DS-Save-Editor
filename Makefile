#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

TARGET		:=	FantasyLife_3DS_SaveEditor
BUILD		:=	build
SOURCES		:=	source
INCLUDES	:=	include
GRAPHICS	:=	gfx
ROMFS		:=	romfs
GFXBUILD	:=	$(ROMFS)/gfx

HOST_CXX	?=	g++
HOST_CXXFLAGS	:=	-std=gnu++17 -Wall -Wextra -Werror -O2 -DHOST_TEST -I$(INCLUDES)

ifeq ($(filter-out test clean,$(if $(MAKECMDGOALS),$(MAKECMDGOALS),all)),)

.PHONY: test clean

test:
	$(HOST_CXX) $(HOST_CXXFLAGS) tests/test_fantasy_life_save.cpp source/fantasy_life_save.cpp source/fantasy_life_tables.cpp source/save_backend.cpp source/sha256.cpp source/backup_manager.cpp source/ui_shell.cpp -o tests/test_runner
	./tests/test_runner

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(GFXBUILD) $(TARGET).3dsx $(TARGET).cia $(TARGET).smdh $(TARGET).elf tests/test_runner tests/test_runner.exe

else

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>devkitPro")
endif

APP_TITLE	:=	Fantasy Life Save Editor
APP_DESCRIPTION	:=	On-device 3DS save editor (M2 Backup & Restore)
APP_AUTHOR	:=	KiyoshiTheKidd
ICON		:=	icon.png

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/devkitARM/3ds_rules

ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS	:=	-g -Wall -Wextra -Werror -O2 -mword-relocations \
			-fomit-frame-pointer -ffunction-sections \
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -D__3DS__

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS	:= -lcitro2d -lcitro3d -lctru -lm

ifeq ($(strip $(CTRU)),)
export CTRU := $(DEVKITPRO)/libctru
endif

LIBDIRS	:= $(PORTLIBS) $(CTRU)

ifeq ($(IN_BUILD_DIR),)

export OUTPUT	:=	../$(TARGET)
export TOPDIR	:=	..

export VPATH	:=	$(foreach dir,$(SOURCES),../$(dir)) \
			$(foreach dir,$(GRAPHICS),../$(dir))

export DEPSDIR	:=	.

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
GFXFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))

ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export ROMFS_T3XFILES	:=	$(patsubst %.t3s, $(GFXBUILD)/%.t3x, $(GFXFILES))
export T3XHFILES		:=	$(patsubst %.t3s, $(BUILD)/%.h, $(GFXFILES))

export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I../$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I.

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(if $(NO_SMDH),,$(OUTPUT).smdh)
export APP_ICON		:=	../$(ICON)

ifeq ($(strip $(NO_SMDH)),)
	export _3DSXFLAGS += --smdh=../$(TARGET).smdh
endif

ifneq ($(ROMFS),)
	export _3DSXFLAGS += --romfs=../$(ROMFS)
endif

.PHONY: all clean test generate cia

all: $(BUILD) $(GFXBUILD) $(DEPSDIR) $(ROMFS_T3XFILES) $(T3XHFILES)
	@$(MAKE) --no-print-directory -C $(BUILD) -f ../Makefile IN_BUILD_DIR=1

$(BUILD):
	@mkdir -p $@

ifneq ($(GFXBUILD),$(BUILD))
$(GFXBUILD):
	@mkdir -p $@
endif

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

generate: $(BUILD)
	@bannertool makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" -i "$(ICON)" -o "$(BUILD)/icon.bin"
	@bannertool makebanner -i "gfx/banner.png" -a "gfx/banner.wav" -o "$(BUILD)/banner.bnr"

cia: all generate
	@$(DEVKITARM)/bin/arm-none-eabi-strip -o $(BUILD)/$(TARGET)-strip.elf $(TARGET).elf
	@makerom -f cia -o $(TARGET).cia -elf $(BUILD)/$(TARGET)-strip.elf -rsf app.rsf -icon $(BUILD)/icon.bin -banner $(BUILD)/banner.bnr -exefslogo -target t

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(GFXBUILD) $(TARGET).3dsx $(TARGET).cia $(OUTPUT).smdh $(TARGET).elf tests/test_runner tests/test_runner.exe

test:
	$(HOST_CXX) $(HOST_CXXFLAGS) tests/test_fantasy_life_save.cpp source/fantasy_life_save.cpp source/fantasy_life_tables.cpp source/save_backend.cpp source/sha256.cpp source/backup_manager.cpp source/ui_shell.cpp -o tests/test_runner
	./tests/test_runner

$(GFXBUILD)/%.t3x	$(BUILD)/%.h	:	$(GRAPHICS)/%.t3s
	@echo $(notdir $<)
	@tex3ds -i $< -H $(BUILD)/$*.h -d $(DEPSDIR)/$*.d -o $(GFXBUILD)/$*.t3x

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)

$(OUTPUT).elf	:	$(OFILES)

-include $(DEPENDS)

endif
endif
