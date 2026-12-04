# C_OS 25.10 "Questing Quokka" — Bare-Metal x86 Build System
# Assembly (.S) + Bare-Metal Kernel (.c/.cpp) + LVGL v9.6.0 + PlutoVG v1.3.3

CC      := gcc
CXX     := g++
LD      := ld
OBJCOPY := objcopy

BUILD_DIR := build
ISO_STAGE := $(BUILD_DIR)/isodir
KERNEL    := $(BUILD_DIR)/kernel.elf
ISO       := c_os.iso

GCC_INC  := $(shell $(CC) -m32 -print-file-name=include)
LIBGCC   := $(shell $(CC) -m32 -print-libgcc-file-name)

BASE_INC := -nostdinc -isystem $(GCC_INC) \
            -Ikernel/include -Ikernel/include/libc -Igui/include \
            -Ithird_party/lvgl -Ithird_party/lvgl/include -Ithird_party/lvgl/src \
            -Ithird_party/plutovg/include -Ithird_party/lwip/src/include \
            -Ithird_party/mbedtls/include -Ithird_party/mbedtls/library \
            -Ithird_party/mjs/src -Ithird_party/mjs/src/common -Ithird_party/mjs/src/frozen

MBEDTLS_CONFIG := -DMBEDTLS_CONFIG_FILE='"mbedtls_config.h"'
BASE_FLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -O2 -DLV_CONF_INCLUDE_SIMPLE $(MBEDTLS_CONFIG)

# Kernel core & IRQ handlers: strictly no FPU/SSE so interrupts never clobber x87 registers
KRN_FLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra $(BASE_INC)

# GUI, LVGL v9.6.0 & PlutoVG v1.3.3: hardware x87 387 FPU enabled (boot/boot.S runs fninit)
GUI_DEFS  := -DLV_CONF_INCLUDE_SIMPLE -DPLUTOVG_BUILD_STATIC -DPLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD
GUI_FLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -m80387 -mfpmath=387 $(GUI_DEFS) $(BASE_INC)

ASFLAGS      := -m32 -ffreestanding -nostdlib
KRN_CFLAGS   := $(KRN_FLAGS) -std=c11
KRN_CXXFLAGS := $(KRN_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics
LWIP_CFLAGS  := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra -Wno-unused-parameter $(BASE_INC) -std=c11
MBEDTLS_CFLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra -Wno-unused-parameter $(BASE_INC) -std=c11
MJS_CFLAGS   := $(GUI_FLAGS) -std=c11 -w -Ithird_party/mjs/src -Ithird_party/mjs/src/common -DCS_PLATFORM=CS_P_CUSTOM -DCOS_MJS_SANDBOX=1 -DCS_ENABLE_STDIO=0 -DMJS_ENABLE_DEBUG=0 -DMJS_EXPOSE_PRIVATE -U__unix__ -U__unix -U__linux__ -U__linux -Ulinux
WEBJS_CFLAGS := $(GUI_FLAGS) -std=c11 -w -Ithird_party/mjs/src -Ithird_party/mjs/src/common -DCS_PLATFORM=CS_P_CUSTOM -DCOS_MJS_SANDBOX=1 -DCS_ENABLE_STDIO=0 -DMJS_ENABLE_DEBUG=0 -DMJS_EXPOSE_PRIVATE -U__unix__ -U__unix -U__linux__ -U__linux -Ulinux
GUI_CFLAGS   := $(GUI_FLAGS) -std=c11 -w
GUI_CXXFLAGS := $(GUI_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics -Wall -Wextra -Wno-deprecated-declarations

LDFLAGS := -m elf_i386 -nostdlib -z max-page-size=0x1000 -T linker.ld
DEPFLAGS := -MMD -MP

ASM_SRCS     := $(wildcard boot/*.S) $(wildcard kernel/core/*.S)
KRN_C_SRCS   := $(wildcard kernel/core/*.c) $(wildcard kernel/drivers/*.c)
KRN_CPP_SRCS := $(wildcard kernel/core/*.cpp)
GUI_C_SRCS   := $(wildcard gui/src/*.c)
GUI_CPP_SRCS := $(wildcard gui/src/*.cpp)
PLUTO_SRCS   := $(wildcard third_party/plutovg/source/*.c)
LVGL_SRCS    := $(shell find third_party/lvgl/src -name '*.c')
LWIP_SRCS    := \
    third_party/lwip/src/core/def.c \
    third_party/lwip/src/core/dns.c \
    third_party/lwip/src/core/inet_chksum.c \
    third_party/lwip/src/core/init.c \
    third_party/lwip/src/core/ip.c \
    third_party/lwip/src/core/mem.c \
    third_party/lwip/src/core/memp.c \
    third_party/lwip/src/core/netif.c \
    third_party/lwip/src/core/pbuf.c \
    third_party/lwip/src/core/stats.c \
    third_party/lwip/src/core/sys.c \
    third_party/lwip/src/core/tcp.c \
    third_party/lwip/src/core/tcp_in.c \
    third_party/lwip/src/core/tcp_out.c \
    third_party/lwip/src/core/timeouts.c \
    third_party/lwip/src/core/udp.c \
    third_party/lwip/src/core/altcp.c \
    third_party/lwip/src/core/altcp_alloc.c \
    third_party/lwip/src/core/altcp_tcp.c \
    third_party/lwip/src/apps/altcp_tls/altcp_tls_mbedtls.c \
    third_party/lwip/src/apps/altcp_tls/altcp_tls_mbedtls_mem.c \
    third_party/lwip/src/core/ipv4/dhcp.c \
    third_party/lwip/src/core/ipv4/etharp.c \
    third_party/lwip/src/core/ipv4/icmp.c \
    third_party/lwip/src/core/ipv4/ip4.c \
    third_party/lwip/src/core/ipv4/ip4_addr.c \
    third_party/lwip/src/core/ipv4/ip4_frag.c \
    third_party/lwip/src/netif/ethernet.c

MBEDTLS_SRCS := \
    third_party/mbedtls/library/aes.c \
    third_party/mbedtls/library/asn1parse.c \
    third_party/mbedtls/library/asn1write.c \
    third_party/mbedtls/library/base64.c \
    third_party/mbedtls/library/bignum.c \
    third_party/mbedtls/library/constant_time.c \
    third_party/mbedtls/library/cipher.c \
    third_party/mbedtls/library/cipher_wrap.c \
    third_party/mbedtls/library/chacha20.c \
    third_party/mbedtls/library/chachapoly.c \
    third_party/mbedtls/library/ctr_drbg.c \
    third_party/mbedtls/library/ecdh.c \
    third_party/mbedtls/library/ecdsa.c \
    third_party/mbedtls/library/ecp.c \
    third_party/mbedtls/library/ecp_curves.c \
    third_party/mbedtls/library/entropy.c \
    third_party/mbedtls/library/entropy_poll.c \
    third_party/mbedtls/library/gcm.c \
    third_party/mbedtls/library/md.c \
    third_party/mbedtls/library/oid.c \
    third_party/mbedtls/library/pem.c \
    third_party/mbedtls/library/pk.c \
    third_party/mbedtls/library/pk_wrap.c \
    third_party/mbedtls/library/pkparse.c \
    third_party/mbedtls/library/platform.c \
    third_party/mbedtls/library/platform_util.c \
    third_party/mbedtls/library/poly1305.c \
    third_party/mbedtls/library/rsa.c \
    third_party/mbedtls/library/rsa_internal.c \
    third_party/mbedtls/library/sha1.c \
    third_party/mbedtls/library/sha256.c \
    third_party/mbedtls/library/sha512.c \
    third_party/mbedtls/library/ssl_ciphersuites.c \
    third_party/mbedtls/library/ssl_cli.c \
    third_party/mbedtls/library/ssl_msg.c \
    third_party/mbedtls/library/ssl_tls.c \
    third_party/mbedtls/library/x509.c \
    third_party/mbedtls/library/x509_crt.c

MJS_SRCS := \
    third_party/mjs/src/common/cs_dbg.c \
    third_party/mjs/src/common/cs_file.c \
    third_party/mjs/src/common/cs_varint.c \
    third_party/mjs/src/common/mbuf.c \
    third_party/mjs/src/common/mg_str.c \
    third_party/mjs/src/common/str_util.c \
    third_party/mjs/src/frozen/frozen.c \
    third_party/mjs/src/ffi/ffi.c \
    third_party/mjs/src/mjs_array.c \
    third_party/mjs/src/mjs_bcode.c \
    third_party/mjs/src/mjs_builtin.c \
    third_party/mjs/src/mjs_conversion.c \
    third_party/mjs/src/mjs_core.c \
    third_party/mjs/src/mjs_dataview.c \
    third_party/mjs/src/mjs_exec.c \
    third_party/mjs/src/mjs_ffi.c \
    third_party/mjs/src/mjs_gc.c \
    third_party/mjs/src/mjs_json.c \
    third_party/mjs/src/mjs_object.c \
    third_party/mjs/src/mjs_parser.c \
    third_party/mjs/src/mjs_primitive.c \
    third_party/mjs/src/mjs_string.c \
    third_party/mjs/src/mjs_tok.c \
    third_party/mjs/src/mjs_util.c

ASM_OBJS     := $(patsubst %.S,$(BUILD_DIR)/%.o,$(ASM_SRCS))
KRN_C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(KRN_C_SRCS))
KRN_CPP_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(KRN_CPP_SRCS))
GUI_C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(GUI_C_SRCS))
GUI_CPP_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(GUI_CPP_SRCS))
PLUTO_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(PLUTO_SRCS))
LVGL_OBJS    := $(patsubst %.c,$(BUILD_DIR)/%.o,$(LVGL_SRCS))
LWIP_OBJS    := $(patsubst %.c,$(BUILD_DIR)/%.o,$(LWIP_SRCS))
MBEDTLS_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(MBEDTLS_SRCS))
MJS_OBJS     := $(patsubst %.c,$(BUILD_DIR)/%.o,$(MJS_SRCS))

OBJS := $(ASM_OBJS) $(KRN_C_OBJS) $(KRN_CPP_OBJS) $(GUI_C_OBJS) $(GUI_CPP_OBJS) $(PLUTO_OBJS) $(LVGL_OBJS) $(LWIP_OBJS) $(MBEDTLS_OBJS) $(MJS_OBJS)

-include $(OBJS:.o=.d)

.PHONY: all kernel iso clean run

all: kernel

kernel: $(KERNEL)

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KRN_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(KRN_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/src/web_js.o: gui/src/web_js.c
	@mkdir -p $(dir $@)
	$(CC) $(WEBJS_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: gui/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GUI_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: gui/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(GUI_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/third_party/lwip/%.o: third_party/lwip/%.c
	@mkdir -p $(dir $@)
	$(CC) $(LWIP_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/third_party/mbedtls/%.o: third_party/mbedtls/%.c
	@mkdir -p $(dir $@)
	$(CC) $(MBEDTLS_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/third_party/mjs/%.o: third_party/mjs/%.c
	@mkdir -p $(dir $@)
	$(CC) $(MJS_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GUI_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(KERNEL): $(OBJS) linker.ld
	@mkdir -p $(BUILD_DIR)
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

iso: $(ISO)

$(ISO): $(KERNEL) iso/boot/grub/grub.cfg
	@rm -rf $(ISO_STAGE)
	@mkdir -p $(ISO_STAGE)/boot/grub
	@cp $(KERNEL) $(ISO_STAGE)/boot/kernel.elf
	@cp iso/boot/grub/grub.cfg $(ISO_STAGE)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(ISO_STAGE)

run: $(ISO)
	qemu-system-i386 -cdrom $(ISO) -m 256M -vga std -serial stdio \
		-netdev user,id=net0 -device ne2k_pci,netdev=net0

clean:
	rm -rf $(BUILD_DIR) $(ISO)
