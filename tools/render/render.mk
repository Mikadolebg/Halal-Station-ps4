# Builds the player of tools/render/*.txt (build/build.sh render).
#
#   make -f tools/render/render.mk OUT=FOLDER SOURCES="..." WEBP=... MBEDTLS=...
CFLAGS := -std=gnu11 -O2 -msse4.1 -g -Wall -Wextra -Werror -Wno-format-truncation -Icommon -Iapp -Istore -Inet -Iupdate -isystem $(WEBP)/src \
          $(shell pkg-config --cflags freetype2)
CFLAGS += -DHALAL_ROOT='"."' -DHALAL_VERSION='"$(shell cat VERSION)"' -DHALAL_BUILD=90
OBJS := $(patsubst %.c,$(OUT)/obj/%.o,$(SOURCES) tools/render/render.c) $(OUT)/obj/i18n_data.o
WEBP_OBJS := $(patsubst $(WEBP)/%.c,$(OUT)/webp/%.o,$(foreach d,dec dsp utils,$(wildcard $(WEBP)/src/$(d)/*.c)))
TLS := $(addprefix -I$(MBEDTLS)/,$(shell sed -n 's/^include: //p' net/mbedtls.dirs)) \
       -DMBEDTLS_CONFIG_FILE='"tls_config.h"' -DTF_PSA_CRYPTO_CONFIG_FILE='"tls_crypto_config.h"'
TLS_OBJS := $(patsubst $(MBEDTLS)/%.c,$(OUT)/tls/%.o, \
              $(foreach d,$(shell sed -n 's/^source: //p' net/mbedtls.dirs),$(wildcard $(MBEDTLS)/$(d)/*.c)))

$(OUT)/render: $(OBJS) $(OUT)/libparts.a
	gcc -o $@ $^ $(shell pkg-config --libs freetype2) -lm -lpthread

# What comes from others: made once.
$(OUT)/libparts.a: $(WEBP_OBJS) $(TLS_OBJS)
	rm -f $@
	ar rcs $@ $^

$(OUT)/obj/net/conn.o: CFLAGS += $(TLS)

$(OUT)/obj/i18n_data.o: $(OUT)/i18n_data.c
	@mkdir -p $(dir $@)
	gcc $(CFLAGS) -c -o $@ $<

$(OUT)/obj/%.o: %.c $(wildcard app/*.h common/*.h store/*.h net/*.h update/*.h) VERSION
	@mkdir -p $(dir $@)
	gcc $(CFLAGS) -c -o $@ $<

$(OUT)/webp/%.o: $(WEBP)/%.c
	@mkdir -p $(dir $@)
	gcc -O2 -w -msse4.1 -DWEBP_USE_THREAD -I$(WEBP) -I$(WEBP)/src -c -o $@ $<

$(OUT)/tls/%.o: $(MBEDTLS)/%.c net/tls_config.h net/tls_crypto_config.h
	@mkdir -p $(dir $@)
	gcc -std=gnu11 -O1 -w $(TLS) -Inet -c -o $@ $<
