# PS4 build of Halal Station: out/eboot.bin, the param.sfo and the packages.
# Run through build/build.sh, inside the Nix shell that provides
# OO_PS4_TOOLCHAIN, clang 8, ld.lld and PkgTool.Core.

TOOLCHAIN := $(OO_PS4_TOOLCHAIN)
OUT       := out
PKG       := IV0000-HLST00001_00-HALALSTATION0000.pkg

CC := clang
LD := ld.lld

# 0.9.3, and 93 for what versions are compared by (update/manifest.h).
VERSION := $(shell cat VERSION)
BUILD   := $(shell sed 's/\.//g; s/^0*//' VERSION)

# clang -cc1, as the OpenOrbis samples use it, with position-independent
# code for the PIE link, for the PS4's CPU (Jaguar). -cc1 gets none of the
# options the clang driver adds for -O2: the vectorisers are asked for here
# (the blending loops rely on them).
CFLAGS := -cc1 -triple x86_64-pc-freebsd-elf -target-cpu btver2 -munwind-tables -fuse-init-array -emit-obj \
          -mrelocation-model pic -pic-level 2 -pic-is-pie -O2 -vectorize-loops -vectorize-slp \
          -Wall -Wextra -DHALAL_PS4 -isystem $(TOOLCHAIN)/include -Icommon -Iapp -Istore -Inet -Iupdate
CFLAGS += -DHALAL_VERSION='"$(VERSION)"' -DHALAL_BUILD=$(BUILD)
LFLAGS := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib
# musl's allocator, made safe across libkernel's threads (common/heap_lock.c).
LFLAGS += --wrap=malloc --wrap=calloc --wrap=realloc --wrap=free
LIBS   := -lc -lkernel -lSceSysmodule -lSceSystemService -lSceUserService -lScePad -lSceVideoOut -lSceFreeType -lSceNet
# The console's installer is not in this list: its libraries are looked for
# when an app is installed (store/installer_ps4.c). A program that names a
# library, or asks for rights, that the console refuses never starts.

# Signed as Mushaf and Rules of Medinah are: the rights to install others
# are taken while it runs (common/identity.c).
PAID := 0x3800000000000011

# The texts of every language (i18n/), turned into tables at build time, and
# Mozilla's roots (CACERT=..., from build/build.sh): the servers trusted.
I18N_DATA := $(OUT)/gen/i18n_data.c
CA_BUNDLE := $(OUT)/gen/ca_bundle.c
SOURCES   := $(wildcard app/*.c common/*.c common/libjbc/*.c store/*.c net/*.c update/*.c) $(I18N_DATA) $(CA_BUNDLE)
OBJS      := $(patsubst %.c,$(OUT)/obj/%.o,$(SOURCES))
# Every object is rebuilt when any header changes: a few seconds, and no
# object keeps a stale constant.
HEADERS   := $(wildcard app/*.h common/*.h common/libjbc/*.h store/*.h net/*.h update/*.h) VERSION

# Mbed TLS, unpacked by build/build.sh (MBEDTLS=...), for net/conn.c. Its
# objects are linked as a library: only those the app uses are kept.
MBEDTLS_FLAGS := $(addprefix -I$(MBEDTLS)/,$(shell sed -n 's/^include: //p' net/mbedtls.dirs)) \
                 -DMBEDTLS_CONFIG_FILE='"tls_config.h"' -DTF_PSA_CRYPTO_CONFIG_FILE='"tls_crypto_config.h"'
MBEDTLS_OBJS  := $(patsubst $(MBEDTLS)/%.c,$(OUT)/obj/mbedtls/%.o, \
                   $(foreach d,$(shell sed -n 's/^source: //p' net/mbedtls.dirs),$(wildcard $(MBEDTLS)/$(d)/*.c)))

# libwebp's decoder (WEBP=...), for app/sprite.c, with the SSE4.1 code the
# PS4's CPU runs. WEBP_USE_THREAD: its tables are made once, whatever the
# thread.
WEBP_OBJS := $(patsubst $(WEBP)/%.c,$(OUT)/obj/webp/%.o, \
               $(filter-out %_avx2.c %_neon.c %_msa.c %_mips32.c %_mips_dsp_r2.c, \
                 $(foreach d,dec dsp utils,$(wildcard $(WEBP)/src/$(d)/*.c))))

.PHONY: light complete clean
light: $(OUT)/light/$(PKG) $(OUT)/Halal-Station.update
complete: $(OUT)/complete/$(PKG)

$(OUT)/obj/%.o: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $<

# libjbc is kept as published: its two known warnings are not ours to fix.
$(OUT)/obj/common/libjbc/%.o: CFLAGS += -Wno-unused-parameter -Wno-sign-compare

$(OUT)/obj/app/sprite.o: CFLAGS += -isystem $(WEBP)/src
$(addprefix $(OUT)/obj/app/,maker.o paint.o sprite.o waves.o): CFLAGS += -isystem $(CLANG_HEADERS)
$(OUT)/obj/net/conn.o: CFLAGS += $(MBEDTLS_FLAGS)

# Mbed TLS and libwebp as published, their warnings left to their authors.
# They need the compiler's own headers (cpuid.h, wmmintrin.h), which clang
# -cc1 does not add: build/shell.nix gives their folder in CLANG_HEADERS.
$(OUT)/obj/mbedtls/%.o: $(MBEDTLS)/%.c net/tls_config.h net/tls_crypto_config.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w $(MBEDTLS_FLAGS) -isystem $(CLANG_HEADERS) -o $@ $<

$(OUT)/obj/webp/%.o: $(WEBP)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -DWEBP_USE_THREAD -I$(WEBP) -I$(WEBP)/src -isystem $(CLANG_HEADERS) -o $@ $<

$(CA_BUNDLE): $(CACERT) tools/embed.py
	@mkdir -p $(dir $@)
	python3 tools/embed.py $(CACERT) $@ ca_bundle

# Made again when a source may use a new key: the build stops on a key
# English lacks.
$(I18N_DATA): $(wildcard i18n/*.json) tools/i18n.py $(wildcard app/*.c)
	@mkdir -p $(dir $@)
	python3 tools/i18n.py c $@

$(OUT)/eboot.bin: $(OBJS) $(MBEDTLS_OBJS) $(WEBP_OBJS)
	$(LD) -o $(OUT)/app.elf $(OBJS) --start-lib $(MBEDTLS_OBJS) $(WEBP_OBJS) --end-lib $(LFLAGS) $(LIBS) $(TOOLCHAIN)/lib/crt1.o
	$(TOOLCHAIN)/bin/linux/create-fself -in=$(OUT)/app.elf -out=$(OUT)/app.oelf -eboot=$@ --paid $(PAID)

$(OUT)/param.sfo: tools/make_sfo.py VERSION
	@mkdir -p $(OUT)
	python3 tools/make_sfo.py $@

# The pictures of the app, and the catalog as it was that day with its own.
ART := $(wildcard art/*.webp art/*.ttf art/*.font)
$(OUT)/art.bin: $(ART) tools/archive.py
	@mkdir -p $(OUT)
	python3 tools/archive.py $@ $(ART)

$(OUT)/catalog.bin: catalog/catalog.json $(wildcard catalog/images/*.webp) tools/archive.py
	@mkdir -p $(OUT)
	python3 tools/archive.py $@ catalog/catalog.json $(wildcard catalog/images/*.webp)

# What the version is made of, piece by piece, and the pieces: with them on
# its page of releases, the consoles update themselves (tools/update.py).
DATA    := $(OUT)/art.bin $(OUT)/catalog.bin
UPDATED := eboot.bin=$(OUT)/eboot.bin $(foreach f,$(DATA),$(notdir $(f))=$(f))
$(OUT)/manifest $(OUT)/Halal-Station.update: $(OUT)/eboot.bin $(DATA) tools/update.py VERSION
	python3 tools/update.py $(if $(filter %manifest,$@),manifest,pack) $@ $(UPDATED)

# Modules every OpenOrbis package carries, taken from the toolchain.
$(OUT)/sce_module/%.prx:
	@mkdir -p $(dir $@)
	cp $(TOOLCHAIN)/src/modules/$*/$*.prx $@

$(OUT)/right.sprx:
	@mkdir -p $(OUT)
	cp $(TOOLCHAIN)/src/modules/right/right.sprx $@

# Both editions are the same app, under the same content ID: one is
# installed over the other. PkgTool refuses to overwrite a package.
PARTS := $(wildcard pkg/sce_sys/*.png) $(DATA) $(OUT)/eboot.bin $(OUT)/manifest $(OUT)/param.sfo $(OUT)/sce_module/libc.prx \
         $(OUT)/sce_module/libSceFios2.prx $(OUT)/right.sprx

$(OUT)/light/$(PKG): pkg/pkg.gp4 $(PARTS)
	@mkdir -p $(dir $@)
	rm -f $@
	PkgTool.Core pkg_build pkg/pkg.gp4 $(dir $@)

# The project file of the complete one is that of the light one, and the
# packages.
pkg/complete.gp4: pkg/pkg.gp4 tools/packages.py data/packages/list
	python3 tools/packages.py project $< $@

$(OUT)/complete/$(PKG): pkg/complete.gp4 $(PARTS) $(wildcard data/packages/*)
	@mkdir -p $(dir $@)
	rm -f $@
	PkgTool.Core pkg_build pkg/complete.gp4 $(dir $@)

clean:
	rm -rf $(OUT)
