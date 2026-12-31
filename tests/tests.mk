# Builds the host tests, for build/build.sh test:
#
#   make -f tests/tests.mk OUT=FOLDER SAN=address,undefined GEN=FOLDER SOURCES="..." TESTS="..."
#
# GEN holds the sources made from other files. The sources are compiled
# once, in a library each test takes what it needs from.
FLAGS := -std=gnu11 -g -O1 -msse4.1 -Wall -Wextra -Werror -Wno-format-truncation -fno-omit-frame-pointer -fsanitize=$(SAN) \
         -fno-sanitize-recover=undefined
INCLUDES := -DHALAL_ROOT='"root"' -Icommon -Iapp -Istore -Inet -Iupdate -Itests -isystem $(WEBP)/src \
            -DPAUSE_MS=20 -DLOOK_MS=5 -DHALAL_TESTS
HEADERS := $(wildcard app/*.h common/*.h store/*.h net/*.h update/*.h tests/*.h)
OBJS := $(patsubst %.c,$(OUT)/obj/%.o,$(SOURCES) tests/fake_font.c) $(patsubst $(GEN)/%.c,$(OUT)/gen/%.o,$(wildcard $(GEN)/*.c))
LIBRARIES := $(OUT)/libapp.a

# Mbed TLS (MBEDTLS=FOLDER), with the server the tests of net/ talk to.
OBJS += $(OUT)/obj/tests/tls_server.o
LIBRARIES += $(OUT)/libtls.a
TLS := $(addprefix -I$(MBEDTLS)/,$(shell sed -n 's/^include: //p' net/mbedtls.dirs)) \
       -DMBEDTLS_CONFIG_FILE='"tls_test_config.h"' -DTF_PSA_CRYPTO_CONFIG_FILE='"tls_test_crypto_config.h"' -Inet -Itests
TLS_OBJS := $(patsubst $(MBEDTLS)/%.c,$(OUT)/tls/%.o, \
              $(foreach d,$(shell sed -n 's/^source: //p' net/mbedtls.dirs),$(wildcard $(MBEDTLS)/$(d)/*.c)))

# libwebp's decoder (WEBP=FOLDER).
LIBRARIES += $(OUT)/libwebp.a
WEBP_OBJS := $(patsubst $(WEBP)/%.c,$(OUT)/webp/%.o,$(foreach d,dec dsp utils,$(wildcard $(WEBP)/src/$(d)/*.c)))

all: $(addprefix $(OUT)/,$(TESTS))

$(OUT)/test_%: $(OUT)/obj/tests/test_%.o $(LIBRARIES)
	gcc $(FLAGS) -o $@ $^ -lm -lpthread

$(OUT)/libapp.a: $(OBJS)
	rm -f $@
	ar rcs $@ $^

$(OUT)/libtls.a: $(TLS_OBJS)
	rm -f $@
	ar rcs $@ $^

$(OUT)/libwebp.a: $(WEBP_OBJS)
	rm -f $@
	ar rcs $@ $^

$(OUT)/webp/%.o: $(WEBP)/%.c
	@mkdir -p $(dir $@)
	gcc -O2 -w -msse4.1 -DWEBP_USE_THREAD -fno-omit-frame-pointer -fsanitize=$(SAN) -I$(WEBP) -I$(WEBP)/src -c -o $@ $<

$(OUT)/obj/net/conn.o $(OUT)/obj/tests/tls_server.o $(OUT)/obj/tests/test_http.o: INCLUDES += $(TLS)

# As published, its warnings left to its authors.
$(OUT)/tls/%.o: $(MBEDTLS)/%.c net/tls_config.h net/tls_crypto_config.h tests/tls_test_config.h tests/tls_test_crypto_config.h
	@mkdir -p $(dir $@)
	gcc -std=gnu11 -g -O1 -fno-omit-frame-pointer -fsanitize=$(SAN) -w $(TLS) -c -o $@ $<

# What works on every pixel of the screen, checked all the same.
$(addprefix $(OUT)/obj/app/,maker.o paint.o canvas.o sprite.o waves.o): FLAGS += -O2

$(OUT)/obj/%.o: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	gcc $(FLAGS) $(INCLUDES) -c -o $@ $<

$(OUT)/gen/%.o: $(GEN)/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	gcc $(FLAGS) $(INCLUDES) -c -o $@ $<

.PRECIOUS: $(OUT)/obj/tests/%.o
.PHONY: all
