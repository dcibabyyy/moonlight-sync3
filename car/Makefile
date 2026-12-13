# SPDX-License-Identifier: GPL-3.0-or-later
# make TARGET=host|qnx OUT=dir DL=dir-with-the-libraries
# tools/build.sh calls this, for QNX inside the compiler's container.
TARGET ?= host
OUT ?= build/$(TARGET)
DL ?= third_party/src
VERSION := $(shell cat app/version.txt)

ML := $(DL)/moonlight-common-c
MBED := $(DL)/mbedtls-3.6.8
OPUS := $(DL)/opus
EXPAT := $(DL)/libexpat/expat/lib

include $(OPUS)/celt_sources.mk
include $(OPUS)/silk_sources.mk
include $(OPUS)/opus_sources.mk

ifeq ($(TARGET),qnx)
CC := arm-unknown-nto-qnx6.5.0eabi-gcc
STRIP := arm-unknown-nto-qnx6.5.0eabi-strip
ARCH := -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp -D_QNX_SOURCE -fno-strict-aliasing \
        -include tools/qnx/compat.h
NEON := -mfpu=neon
SYSLIBS := -lsocket -lm
# USB=static links the SDK's USB library in, for a car without libusbdi.so.2. Keep that
# program to yourself: the library is QNX's and may not be passed on.
ifeq ($(USB),static)
SYSLIBS += /opt/qnx650/target/qnx6/armle-v7/lib/libusbdi.a
APPDEFS += -DML_USB_STATIC
endif
else
STRIP := true
ARCH := -D_GNU_SOURCE $(SAN)
NEON :=
SYSLIBS := -lpthread -ldl -lm
endif

BASE := -std=gnu11 -O2 -g -ffunction-sections -fdata-sections $(ARCH)
NET := -DHAS_SOCKLEN_T -DHAS_POLL -DHAS_FCNTL -DHAS_GETADDRINFO -DHAS_INET_PTON -DHAS_INET_NTOP \
       -DHAS_MSGHDR_FLAGS -DNDEBUG -DUSE_MBEDTLS

ml_src := $(wildcard $(ML)/src/*.c) $(ML)/nanors/rs.c $(ML)/nanors/deps/obl/oblas_common.c \
          $(ML)/nanors/deps/obl/oblas_lite.c \
          $(addprefix $(ML)/enet/,callbacks.c compress.c host.c list.c packet.c peer.c protocol.c unix.c)
mbed_src := $(wildcard $(MBED)/library/*.c)
opus_src := $(addprefix $(OPUS)/,$(CELT_SOURCES) $(SILK_SOURCES) $(SILK_SOURCES_FLOAT) \
            $(OPUS_SOURCES) $(OPUS_SOURCES_FLOAT))
expat_src := $(addprefix $(EXPAT)/,xmlparse.c xmlrole.c xmltok.c random_dev_urandom.c xcs.c)
app_src := $(filter-out src/copy_neon.c,$(wildcard src/*.c))

ml_inc := -I$(ML)/src -I$(ML)/enet/include -I$(ML)/nanors -I$(ML)/nanors/deps \
          -I$(ML)/nanors/deps/obl -I$(MBED)/include -I$(EXPAT)
obj = $(patsubst $(1)/%.c,$(OUT)/$(2)/%.o,$(3))

ml_obj := $(call obj,$(ML),ml,$(ml_src))
mbed_obj := $(call obj,$(MBED),mbed,$(mbed_src))
opus_obj := $(call obj,$(OPUS),opus,$(opus_src))
expat_obj := $(call obj,$(EXPAT),expat,$(expat_src))
app_obj := $(call obj,src,app,$(app_src)) $(OUT)/app/copy_neon.o
libs := $(OUT)/libml.a $(OUT)/libmbed.a $(OUT)/libopus.a $(OUT)/libexpat.a

all: $(OUT)/moonlight
libs: $(libs)

# Its Mbed TLS pairing functions are empty; src/pair_crypto.c has real ones.
stubs := HashData EncryptAesEcb DecryptAesEcb ParsePemCertificate FreeCertificate GetCertSignature \
         ParsePemPrivateKey FreePrivateKey SignData VerifySignature
$(OUT)/ml/src/PlatformCrypto.o: STUBS := $(foreach f,$(stubs),-DPlt$(f)=stub_Plt$(f))

$(OUT)/ml/%.o: $(ML)/%.c
	@mkdir -p $(@D); $(CC) $(BASE) $(NET) $(ml_inc) -w $(STUBS) -c $< -o $@
$(OUT)/mbed/%.o: $(MBED)/%.c
	@mkdir -p $(@D); $(CC) $(BASE) -I$(MBED)/include -I$(MBED)/library -w -c $< -o $@
$(OUT)/opus/%.o: $(OPUS)/%.c
	@mkdir -p $(@D); $(CC) $(BASE) -DOPUS_BUILD -DVAR_ARRAYS -DHAVE_LRINT -DHAVE_LRINTF \
	    -I$(OPUS)/include -I$(OPUS)/celt -I$(OPUS)/silk -I$(OPUS)/silk/float -w -c $< -o $@
$(OUT)/expat/%.o: $(EXPAT)/%.c
	@mkdir -p $(@D); $(CC) $(BASE) -Itools/expat -I$(EXPAT) -w -c $< -o $@

$(OUT)/libml.a: $(ml_obj)
$(OUT)/libmbed.a: $(mbed_obj)
$(OUT)/libopus.a: $(opus_obj)
$(OUT)/libexpat.a: $(expat_obj)
$(OUT)/%.a:
	@rm -f $@; $(AR) rcs $@ $^

$(OUT)/app/copy_neon.o: src/copy_neon.c src/app.h
	@mkdir -p $(@D); $(CC) $(BASE) -Wall -Wextra -Werror $(NEON) -c $< -o $@
$(OUT)/app/%.o: src/%.c $(wildcard src/*.h) app/version.txt
	@mkdir -p $(@D); $(CC) $(BASE) -Wall -Wextra -Werror -DML_VERSION='"$(VERSION)"' $(APPDEFS) \
	    $(EXTRA_INC) -Ithird_party/ti-xdais -I$(ML)/src -I$(MBED)/include -I$(OPUS)/include -DUSE_MBEDTLS \
	    -c $< -o $@

$(OUT)/moonlight: $(app_obj) $(libs) $(EXTRA_LIBS)
	$(CC) $(ARCH) -o $@.full $(app_obj) $(EXTRA_LIBS) $(OUT)/libml.a $(OUT)/libmbed.a \
	    $(OUT)/libopus.a $(OUT)/libexpat.a -Wl,--gc-sections -Wl,--wrap=pthread_create $(SYSLIBS)
	cp $@.full $@; $(STRIP) $@

.PHONY: all libs
