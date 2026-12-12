# C_OS 1.0 — Bare-Metal x86 Build System
# Assembly (.S) + Bare-Metal Kernel (.c/.cpp) + native framebuffer GUI

CC      := gcc
CXX     := g++
LD      := ld
OBJCOPY := objcopy

ARCH ?= i386
ENABLE_MINIPYTHON ?= 1
ifneq ($(ENABLE_MINIPYTHON),0)
ifneq ($(ENABLE_MINIPYTHON),1)
$(error ENABLE_MINIPYTHON must be 0 or 1)
endif
endif
BUILD_DIR ?= $(if $(filter i386,$(ARCH)),build,build/$(ARCH))$(if $(filter 0,$(ENABLE_MINIPYTHON)),-no-minipy,)
ISO_STAGE := $(BUILD_DIR)/isodir
KERNEL    := $(BUILD_DIR)/kernel.elf
ISO       ?= $(if $(filter i386,$(ARCH)),c_os.iso,c_os-$(ARCH).iso)
ISO_MAX_BYTES ?= 300000000
ALPINE_VERSION ?= 3.25
ALPINE_BRANCH ?= $(ALPINE_VERSION)-stable
PROCESS_BOOT_TEST ?= 0
STORAGE_BOOT_TEST ?= 0
VECTRAS_BOOT_TEST ?= 0
SYSTEM_INSTALL_BOOT_TEST ?= 0
QEMU_DISK ?= $(BUILD_DIR)/c_os-data.raw
QEMU_DISK_SIZE ?= 64M
HDD_IMAGE ?= $(BUILD_DIR)/c_os-hdd.raw
HDD_IMAGE_V86 ?= $(BUILD_DIR)/c_os-hdd-v86.raw
STORAGE_BOOT_DIR := $(BUILD_DIR)/storage-boot
STORAGE_BOOT_ISO := $(STORAGE_BOOT_DIR)/storage-boot.iso
STORAGE_BOOT_DISK := $(STORAGE_BOOT_DIR)/storage-test.raw
VECTRAS_BOOT_DIR := $(BUILD_DIR)/vectras-boot
VECTRAS_BOOT_ISO := $(VECTRAS_BOOT_DIR)/vectras-boot.iso
VECTRAS_CVBI := $(BUILD_DIR)/c_os-vectras.cvbi
INSTALL_BUILD_ROOT := build/install-media
INSTALL_KERNEL_I386 := $(INSTALL_BUILD_ROOT)/kernels/i386/kernel.elf
INSTALL_KERNEL_X86_64 := $(INSTALL_BUILD_ROOT)/kernels/x86_64/kernel.elf
INSTALL_IMAGE_STAGE := $(INSTALL_BUILD_ROOT)/isodir
INSTALL_IMAGE_SOURCE := $(INSTALL_BUILD_ROOT)/c_os-installed-source.iso
INSTALL_IMAGE := $(INSTALL_BUILD_ROOT)/c_os-installed.img
SYSTEM_INSTALL_BOOT_DIR := $(BUILD_DIR)/system-install-boot
SYSTEM_INSTALL_BOOT_ISO := $(SYSTEM_INSTALL_BOOT_DIR)/system-install-boot.iso
SYSTEM_INSTALL_BOOT_DISK := $(SYSTEM_INSTALL_BOOT_DIR)/system-install-test.raw
OVMF_FIRMWARE_PAIR := $(shell \
	for code in \
		/usr/share/OVMF/OVMF_CODE.fd \
		/usr/share/OVMF/OVMF_CODE_4M.fd \
		/usr/share/OVMF/OVMF_CODE.4m.fd \
		/usr/share/qemu/OVMF_CODE.fd \
		/usr/share/qemu/OVMF_CODE_4M.fd \
		/usr/share/qemu/OVMF_CODE.4m.fd \
		/usr/share/ovmf/OVMF_CODE.fd \
		/usr/share/ovmf/OVMF_CODE_4M.fd \
		/usr/share/edk2/ovmf/OVMF_CODE.fd \
		/usr/share/edk2/ovmf/OVMF_CODE_4M.fd \
		/usr/share/edk2/x64/OVMF_CODE.fd \
		/usr/share/edk2/x64/OVMF_CODE.4m.fd; do \
		vars=$$(printf '%s\n' "$$code" | sed 's/OVMF_CODE/OVMF_VARS/'); \
		if test -f "$$code" && test -f "$$vars"; then printf '%s %s' "$$code" "$$vars"; break; fi; \
	done)
OVMF_CODE ?= $(or $(word 1,$(OVMF_FIRMWARE_PAIR)),/usr/share/OVMF/OVMF_CODE.fd)
OVMF_VARS ?= $(or $(word 2,$(OVMF_FIRMWARE_PAIR)),/usr/share/OVMF/OVMF_VARS.fd)

ifeq ($(ARCH),i386)
ARCH_FLAGS := -m32
ARCH_LINKER := linker.ld
ARCH_GRUB_CFG := iso/boot/grub/grub.cfg
ARCH_QEMU := qemu-system-i386
GUI_FP_FLAGS := -mno-sse -mno-sse2 -mno-mmx -m80387 -mfpmath=387
ARCH_ASM_SRCS := $(wildcard boot/*.S) $(wildcard kernel/core/*.S) \
                 gui/src/start_logo.S gui/src/cos_wallpaper.S \
                 gui/src/cos_icons.S gui/src/cos_ui_sprites.S
ARCH_KRN_C_SRCS := $(wildcard kernel/core/*.c) $(wildcard kernel/drivers/*.c)
else ifeq ($(ARCH),x86_64)
# Keep generated instructions at the architectural x86-64 baseline; QEMU's default CPU
# and real target systems do not necessarily provide newer BMI/AVX extensions.
ARCH_FLAGS := -m64 -march=x86-64 -mno-red-zone
ARCH_LINKER := arch/x86_64/linker.ld
ARCH_GRUB_CFG := iso/boot/grub/grub-x86_64.cfg
ARCH_QEMU := qemu-system-x86_64
GUI_FP_FLAGS := -msse2 -mno-mmx -m80387 -mfpmath=387
ARCH_ASM_SRCS := arch/x86_64/boot.S boot/fonts.S arch/x86_64/gdt_flush.S \
                 arch/x86_64/interrupt.S $(wildcard kernel/core/*.S) \
                 gui/src/start_logo.S gui/src/cos_wallpaper.S \
                 gui/src/cos_icons.S gui/src/cos_ui_sprites.S
ARCH_KRN_C_SRCS := $(filter-out kernel/core/gdt.c kernel/core/idt.c kernel/core/paging.c,\
                       $(wildcard kernel/core/*.c) $(wildcard kernel/drivers/*.c)) \
                   arch/x86_64/gdt.c arch/x86_64/idt.c arch/x86_64/paging.c
else
$(error Unsupported ARCH '$(ARCH)'; use ARCH=i386 or ARCH=x86_64)
endif

GCC_INC  := $(shell $(CC) $(ARCH_FLAGS) -print-file-name=include)
LIBGCC   := $(shell $(CC) $(ARCH_FLAGS) -print-libgcc-file-name)
ifeq ($(ARCH),x86_64)
KERNEL_SUPPORT_LIBS := $(LIBGCC)
endif

BASE_INC := -nostdinc -isystem $(GCC_INC) \
            -Ikernel/include -Ikernel/include/libc -Igui/include \
            -Ithird_party/stb -Ithird_party/lodepng -Ithird_party/lwip/src/include \
            -Ithird_party/mbedtls/include -Ithird_party/mbedtls/library \
            -Ithird_party/mjs/src -Ithird_party/mjs/src/common -Ithird_party/mjs/src/frozen \
            -Ithird_party/raylib/include

MBEDTLS_CONFIG := -DMBEDTLS_CONFIG_FILE='"mbedtls_config.h"'
BASE_FLAGS := $(ARCH_FLAGS) -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -O2 $(MBEDTLS_CONFIG)

ifeq ($(PROCESS_BOOT_TEST),1)
BASE_FLAGS += -DPROCESS_BOOT_TEST
endif

ifeq ($(STORAGE_BOOT_TEST),1)
BASE_FLAGS += -DSTORAGE_BOOT_TEST
endif

ifeq ($(VECTRAS_BOOT_TEST),1)
BASE_FLAGS += -DVECTRAS_BOOT_TEST
endif

ifeq ($(SYSTEM_INSTALL_BOOT_TEST),1)
BASE_FLAGS += -DSYSTEM_INSTALL_BOOT_TEST
endif

# Kernel core & IRQ handlers: strictly no FPU/SSE so interrupts never clobber x87 registers
KRN_FLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra $(BASE_INC)

# Native framebuffer GUI uses the initialized x87 FPU for stb_truetype glyph rasterization.
CSS_GENERATED_HEADER := $(BUILD_DIR)/gui/generated/desktop_stylesheet_generated.hpp
GUI_FLAGS   := $(BASE_FLAGS) $(GUI_FP_FLAGS) $(BASE_INC) -I$(BUILD_DIR)/gui/generated

ASFLAGS      := $(ARCH_FLAGS) -ffreestanding -nostdlib
KRN_CFLAGS   := $(KRN_FLAGS) -std=c11
KRN_CXXFLAGS := $(KRN_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics
LWIP_CFLAGS  := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra -Wno-unused-parameter $(BASE_INC) -std=c11
MBEDTLS_CFLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra -Wno-unused-parameter $(BASE_INC) -std=c11
MJS_CFLAGS   := $(GUI_FLAGS) -std=c11 -w -Ithird_party/mjs/src -Ithird_party/mjs/src/common -DCS_PLATFORM=CS_P_CUSTOM -DCOS_MJS_SANDBOX=1 -DCS_ENABLE_STDIO=0 -DMJS_ENABLE_DEBUG=0 -DMJS_EXPOSE_PRIVATE -U__unix__ -U__unix -U__linux__ -U__linux -Ulinux
WEBJS_CFLAGS := $(GUI_FLAGS) -std=c11 -w -Ithird_party/mjs/src -Ithird_party/mjs/src/common -DCS_PLATFORM=CS_P_CUSTOM -DCOS_MJS_SANDBOX=1 -DCS_ENABLE_STDIO=0 -DMJS_ENABLE_DEBUG=0 -DMJS_EXPOSE_PRIVATE -U__unix__ -U__unix -U__linux__ -U__linux -Ulinux
GUI_CFLAGS   := $(GUI_FLAGS) -std=c11 -w
GUI_CXXFLAGS := $(GUI_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics -Wall -Wextra -Wno-deprecated-declarations
ifeq ($(ENABLE_MINIPYTHON),1)
GUI_CFLAGS += -DCOS_ENABLE_MINIPYTHON
GUI_CXXFLAGS += -DCOS_ENABLE_MINIPYTHON
endif
LODEPNG_DEFS := -DLODEPNG_NO_COMPILE_PNG -DLODEPNG_NO_COMPILE_ENCODER \
                -DLODEPNG_NO_COMPILE_DISK -DLODEPNG_NO_COMPILE_ANCILLARY_CHUNKS \
                -DLODEPNG_NO_COMPILE_ERROR_TEXT

LDFLAGS := -m $(if $(filter i386,$(ARCH)),elf_i386,elf_x86_64) -nostdlib -z max-page-size=0x1000 -T $(ARCH_LINKER)
DEPFLAGS := -MMD -MP

ASM_SRCS     := $(ARCH_ASM_SRCS)
ifeq ($(PROCESS_BOOT_TEST),1)
ASM_SRCS += tests/process_smoke.S
endif
KRN_C_SRCS   := $(ARCH_KRN_C_SRCS) third_party/lodepng/lodepng.c
KRN_CPP_SRCS := $(wildcard kernel/core/*.cpp)
GUI_C_SRCS   := $(wildcard gui/src/*.c) third_party/raylib/src/rshapes.c
ifeq ($(ENABLE_MINIPYTHON),0)
GUI_C_SRCS   := $(filter-out gui/src/mini_python.c,$(GUI_C_SRCS))
endif
GUI_CPP_SRCS := gui/src/light_renderer.cpp gui/src/raylib_c_os.cpp \
                gui/src/raylib_rlgl_fb.cpp gui/src/web_page.cpp gui/src/native_browser.cpp \
                gui/src/native_apps.cpp gui/src/installer.cpp gui/src/bootsplash.cpp \
                gui/src/cos_css.cpp gui/src/desktop.cpp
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
LWIP_OBJS    := $(patsubst %.c,$(BUILD_DIR)/%.o,$(LWIP_SRCS))
MBEDTLS_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(MBEDTLS_SRCS))
MJS_OBJS     := $(patsubst %.c,$(BUILD_DIR)/%.o,$(MJS_SRCS))

OBJS := $(ASM_OBJS) $(KRN_C_OBJS) $(KRN_CPP_OBJS) $(GUI_C_OBJS) $(GUI_CPP_OBJS) $(LWIP_OBJS) $(MBEDTLS_OBJS) $(MJS_OBJS)

-include $(OBJS:.o=.d)

.PHONY: all kernel iso clean run test test-cxe test-vfs test-paging test-process test-mini-python \
        test-window-layout test-raylib-port test-light-renderer test-pe test-apk test-dex test-ata test-storage test-system-install \
        test-install-image test-hdd-image test-stdio-format test-paging-x86_64 test-vectras-cvbi \
        disk-image hdd-image hdd-image-v86 hdd-image-v86-boot-test \
        storage-boot-test process-boot-iso process-boot-test vectras-boot-iso \
        vectras-boot-test install-media system-install-boot-iso \
        system-install-boot-test check-vectras-profile vectras-cvbi \
        test-ran-minesweeper test-ran-ui-logic test-game-logic test-css-style

all: kernel

kernel: $(KERNEL)

check-vectras-profile: $(KERNEL)
	python3 tools/check_multiboot_profile.py $(KERNEL)

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(CSS_GENERATED_HEADER): gui/styles/desktop.css tools/embed_css.py
	@mkdir -p $(dir $@)
	python3 tools/embed_css.py $< $@

$(BUILD_DIR)/gui/src/cos_css.o: $(CSS_GENERATED_HEADER)

$(BUILD_DIR)/gui/src/cos_wallpaper.o: gui/assets/runtime/cos_wallpaper.rgb565
$(BUILD_DIR)/gui/src/start_logo.o: gui/assets/runtime/icons/c_os_logo_32.rgba
$(BUILD_DIR)/gui/src/cos_icons.o: gui/assets/runtime/cos_app_icons.rgba
$(BUILD_DIR)/gui/src/cos_ui_sprites.o: gui/assets/runtime/cos_ui_sprites.rgba

$(BUILD_DIR)/kernel/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KRN_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(KRN_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/arch/%.o: arch/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KRN_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/src/web_js.o: gui/src/web_js.c
	@mkdir -p $(dir $@)
	$(CC) $(WEBJS_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: gui/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GUI_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: gui/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(GUI_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/third_party/raylib/src/rshapes.o: third_party/raylib/src/rshapes.c
	@mkdir -p $(dir $@)
	$(CC) $(GUI_CFLAGS) -DEXTERNAL_CONFIG_FLAGS -DSUPPORT_MODULE_RSHAPES \
		-DSUPPORT_QUADS_DRAW_MODE $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/third_party/lodepng/lodepng.o: third_party/lodepng/lodepng.c
	@mkdir -p $(dir $@)
	$(CC) $(KRN_CFLAGS) $(LODEPNG_DEFS) -Wno-unused-function $(DEPFLAGS) -c $< -o $@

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

$(KERNEL): $(OBJS) $(ARCH_LINKER)
	@mkdir -p $(BUILD_DIR)
	$(LD) $(LDFLAGS) -o $@ $(OBJS) $(KERNEL_SUPPORT_LIBS)

iso: $(ISO)

# Alpine/Linux image build is intentionally separate from the legacy
# freestanding C_OS ISO until the new boot path has passed image and QEMU tests.
alpine-iso:
	ALPINE_VERSION="$(ALPINE_VERSION)" ALPINE_BRANCH="$(ALPINE_BRANCH)" \
		ISO_MAX_BYTES="$(ISO_MAX_BYTES)" tools/alpine/build-image.sh

linux-iso: alpine-iso

install-media:
	@test "$$(grep -Fxc 'set default=0' iso/boot/grub/install-grub.cfg || true)" = 1 || { echo "error: install GRUB config must contain exactly one 'set default=0' line"; exit 1; }
	$(MAKE) ARCH=i386 BUILD_DIR=$(INSTALL_BUILD_ROOT)/kernels/i386 \
		PROCESS_BOOT_TEST=0 STORAGE_BOOT_TEST=0 VECTRAS_BOOT_TEST=0 SYSTEM_INSTALL_BOOT_TEST=0 kernel
	$(MAKE) ARCH=x86_64 BUILD_DIR=$(INSTALL_BUILD_ROOT)/kernels/x86_64 \
		PROCESS_BOOT_TEST=0 STORAGE_BOOT_TEST=0 VECTRAS_BOOT_TEST=0 SYSTEM_INSTALL_BOOT_TEST=0 kernel
	@rm -rf $(INSTALL_IMAGE_STAGE)
	@mkdir -p $(INSTALL_IMAGE_STAGE)/boot/grub
	@test -s "$(INSTALL_KERNEL_I386)" || { echo "error: missing i386 install kernel $(INSTALL_KERNEL_I386)"; exit 1; }
	@test -s "$(INSTALL_KERNEL_X86_64)" || { echo "error: missing x86_64 install kernel $(INSTALL_KERNEL_X86_64)"; exit 1; }
	@test -s "iso/boot/grub/install-grub.cfg" || { echo "error: missing install GRUB config"; exit 1; }
	@cp -v "$(INSTALL_KERNEL_I386)" "$(INSTALL_IMAGE_STAGE)/boot/kernel-i386.elf"
	@cp -v "$(INSTALL_KERNEL_X86_64)" "$(INSTALL_IMAGE_STAGE)/boot/kernel-x86_64.elf"
	@install -v -D -m 0644 "$(CURDIR)/iso/boot/grub/install-grub.cfg" "$(CURDIR)/$(INSTALL_IMAGE_STAGE)/boot/grub/grub.cfg"
	grub-mkrescue -o $(INSTALL_IMAGE_SOURCE) $(INSTALL_IMAGE_STAGE)
	python3 tools/prepare_install_image.py --input $(INSTALL_IMAGE_SOURCE) --output $(INSTALL_IMAGE)

system-install-boot-iso:
	@command -v grub-mkrescue >/dev/null 2>&1 || { echo "Missing dependency: grub-mkrescue"; exit 1; }
	@command -v xorriso >/dev/null 2>&1 || { echo "Missing dependency: xorriso"; exit 1; }
	$(MAKE) SYSTEM_INSTALL_BOOT_TEST=1 BUILD_DIR=$(SYSTEM_INSTALL_BOOT_DIR) \
		ISO=$(SYSTEM_INSTALL_BOOT_ISO) iso

system-install-boot-test: system-install-boot-iso
	@command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo "Missing dependency: qemu-system-x86_64"; exit 1; }
	@test -f "$(OVMF_CODE)" || { echo "Missing dependency: OVMF_CODE=$(OVMF_CODE)"; exit 1; }
	@test -f "$(OVMF_VARS)" || { echo "Missing dependency: OVMF_VARS=$(OVMF_VARS)"; exit 1; }
	@mkdir -p $(SYSTEM_INSTALL_BOOT_DIR)
	rm -f $(SYSTEM_INSTALL_BOOT_DISK)
	truncate -s 128M $(SYSTEM_INSTALL_BOOT_DISK)
	python3 tests/system_install_boot_test.py \
		--iso $(SYSTEM_INSTALL_BOOT_ISO) --disk $(SYSTEM_INSTALL_BOOT_DISK) \
		--ovmf-code $(OVMF_CODE) --ovmf-vars $(OVMF_VARS)

$(ISO): $(KERNEL) $(ARCH_GRUB_CFG) tools/check_multiboot_profile.py install-media
	python3 tools/check_multiboot_profile.py $(KERNEL)
	@rm -rf $(ISO_STAGE)
	@mkdir -p $(ISO_STAGE)/boot/grub
	@cp $(KERNEL) $(ISO_STAGE)/boot/kernel.elf
	@cp $(INSTALL_IMAGE) $(ISO_STAGE)/boot/c_os-install.img
	@cp $(ARCH_GRUB_CFG) $(ISO_STAGE)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(ISO_STAGE)
	@size=$$(stat -c '%s' "$(ISO)"); \
	if [ "$$size" -gt "$(ISO_MAX_BYTES)" ]; then \
		echo "ISO size $${size} bytes exceeds the $(ISO_MAX_BYTES)-byte limit"; \
		rm -f "$(ISO)"; exit 1; \
	fi; \
	echo "ISO size: $${size} bytes (limit $(ISO_MAX_BYTES) bytes)"

vectras-cvbi: $(VECTRAS_CVBI)

$(VECTRAS_CVBI): $(ISO) tools/package_vectras_cvbi.py
	@test "$(ARCH)" = i386 || { echo "Vectras CVBI currently supports ARCH=i386 only"; exit 1; }
	@mkdir -p $(dir $@)
	python3 tools/package_vectras_cvbi.py --iso $(ISO) --output $@

PROCESS_BOOT_DIR := $(BUILD_DIR)/process-boot
PROCESS_BOOT_ISO := $(PROCESS_BOOT_DIR)/process-boot.iso
PROCESS_BOOT_QEMU_LOG := $(PROCESS_BOOT_DIR)/qemu-debug.log

process-boot-iso:
	@command -v grub-mkrescue >/dev/null 2>&1 || { echo "Missing dependency: grub-mkrescue"; exit 1; }
	@command -v xorriso >/dev/null 2>&1 || { echo "Missing dependency: xorriso"; exit 1; }
	$(MAKE) PROCESS_BOOT_TEST=1 BUILD_DIR=$(PROCESS_BOOT_DIR) ISO=$(PROCESS_BOOT_ISO) iso

process-boot-test: process-boot-iso
	@command -v $(ARCH_QEMU) >/dev/null 2>&1 || { echo "Missing dependency: $(ARCH_QEMU)"; exit 1; }
	@set +e; timeout 30s $(ARCH_QEMU) -cdrom $(PROCESS_BOOT_ISO) -m 256M \
		-vga std -display none -serial stdio -no-reboot \
		-d int,guest_errors,cpu_reset -D $(PROCESS_BOOT_QEMU_LOG) \
		-device isa-debug-exit,iobase=0xf4,iosize=0x04; status=$$?; \
	if [ $$status -eq 33 ]; then echo "$(ARCH) CPL3 boot smoke test passed"; \
	else \
		echo "$(ARCH) CPL3 boot smoke test failed (emulator exit $$status)"; \
		if [ -s $(PROCESS_BOOT_QEMU_LOG) ]; then \
			first_events=$$(grep -E ' v=[0-9a-f]+' $(PROCESS_BOOT_QEMU_LOG) | head -n 6 | tr '\n' ';'); \
			last_events=$$(grep -E ' v=[0-9a-f]+' $(PROCESS_BOOT_QEMU_LOG) | tail -n 6 | tr '\n' ';'); \
			echo "CPL3 QEMU first exception frames: $$first_events"; \
			echo "CPL3 QEMU last exception frames: $$last_events"; \
			fault_pc=$$(grep -m 1 -E ' v=06 .*cpl=0 IP=' $(PROCESS_BOOT_QEMU_LOG) | sed -nE 's/.*IP=[^:]+:([0-9a-fA-F]+).*/\1/p'); \
			if [ -n "$$fault_pc" ]; then \
				fault_address=$$((0x$$fault_pc)); \
				fault_start=$$((fault_address - 8)); fault_end=$$((fault_address + 16)); \
				symbol=$$(addr2line -e $(PROCESS_BOOT_DIR)/kernel.elf -f -C 0x$$fault_pc | tr '\n' ' '); \
				echo "CPL3 fault symbol at 0x$$fault_pc: $$symbol"; \
				instruction=$$(objdump -d -Mintel --start-address=$$fault_start --stop-address=$$fault_end $(PROCESS_BOOT_DIR)/kernel.elf | awk '/^[[:space:]]*[0-9a-f]+:/{printf "%s | ", $$0}'); \
				echo "CPL3 fault disassembly: $$instruction"; \
			fi; \
		fi; \
		exit 1; \
	fi

disk-image: $(QEMU_DISK)

$(QEMU_DISK):
	@mkdir -p $(dir $@)
	truncate -s $(QEMU_DISK_SIZE) $@

# A bootable installed-system disk. This is intentionally separate from the
# blank c_os-data.raw drive used by the live-ISO development target above.
hdd-image: $(HDD_IMAGE)

$(HDD_IMAGE): install-media tools/package_hdd_image.py tools/prepare_install_image.py
	python3 -m tools.package_hdd_image --boot-image "$(INSTALL_IMAGE)" --output "$@"

hdd-image-v86: $(HDD_IMAGE_V86)

$(HDD_IMAGE_V86): install-media tools/package_hdd_image.py tools/prepare_install_image.py
	python3 -m tools.package_hdd_image --boot-image "$(INSTALL_IMAGE)" --output "$@" --v86-compat

hdd-image-v86-boot-test: hdd-image-v86
	@command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo "Missing dependency: qemu-system-x86_64"; exit 1; }
	python3 tests/hdd_image_boot_test.py --disk "$(HDD_IMAGE_V86)"

run: $(ISO) $(QEMU_DISK)
	$(ARCH_QEMU) -cdrom $(ISO) -m 256M -vga std -serial stdio \
		-drive file=$(QEMU_DISK),format=raw,if=ide,index=0 \
		-netdev user,id=net0 -device ne2k_pci,netdev=net0

test: test-cxe test-vfs test-paging test-paging-x86_64 test-process test-mini-python test-window-layout test-raylib-port test-light-renderer test-css-style test-pe test-apk test-dex test-ata test-storage test-system-install test-install-image test-hdd-image test-stdio-format test-vectras-cvbi test-ran-minesweeper test-ran-ui-logic test-game-logic

test-cxe:
	python3 -m unittest discover -s tests -p 'test_cxe.py' -v
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 $(MBEDTLS_CONFIG) -Ikernel/include -Ikernel/include/libc -Ithird_party/mbedtls/include -Ithird_party/mbedtls/library tests/cxe_reader_test.c kernel/core/cxe.c third_party/mbedtls/library/sha256.c third_party/mbedtls/library/platform_util.c -o $(BUILD_DIR)/tests/cxe_reader_test
	$(BUILD_DIR)/tests/cxe_reader_test

test-vfs:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Ikernel/include tests/vfs_test.c kernel/core/vfs.c -o $(BUILD_DIR)/tests/vfs_test
	$(BUILD_DIR)/tests/vfs_test

test-paging:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -DPAGING_TEST -Ikernel/include tests/paging_test.c kernel/core/paging.c -o $(BUILD_DIR)/tests/paging_test
	$(BUILD_DIR)/tests/paging_test

test-paging-x86_64:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -no-pie -DPAGING_TEST -Ikernel/include \
		tests/paging_x86_64_test.c arch/x86_64/paging.c \
		-o $(BUILD_DIR)/tests/paging_x86_64_test
	$(BUILD_DIR)/tests/paging_x86_64_test

test-process:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra $(MBEDTLS_CONFIG) -DPROCESS_TEST \
		-Ikernel/include \
		-Ithird_party/mbedtls/include -Ithird_party/mbedtls/library \
		tests/process_test.c kernel/core/process.c kernel/core/pe.c kernel/core/cxe.c \
		third_party/mbedtls/library/sha256.c \
		third_party/mbedtls/library/platform_util.c \
		-o $(BUILD_DIR)/tests/process_test
	$(BUILD_DIR)/tests/process_test

test-mini-python:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -DMINI_PYTHON_HOST_TEST \
		-Ikernel/include -Igui/include tests/mini_python_test.c gui/src/mini_python.c \
		-o $(BUILD_DIR)/tests/mini_python_test
	$(BUILD_DIR)/tests/mini_python_test

test-window-layout:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Ikernel/include -Igui/include \
		tests/window_layout_test.c -o $(BUILD_DIR)/tests/window_layout_test
	$(BUILD_DIR)/tests/window_layout_test

test-raylib-port:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -w -DEXTERNAL_CONFIG_FLAGS -DSUPPORT_MODULE_RSHAPES \
		-DSUPPORT_QUADS_DRAW_MODE \
		-Ithird_party/raylib/include -Ikernel/include -Igui/include \
		-c third_party/raylib/src/rshapes.c -o $(BUILD_DIR)/tests/rshapes.o
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror \
		-Ithird_party/raylib/include -Ikernel/include -Igui/include \
		tests/raylib_port_test.cpp gui/src/raylib_c_os.cpp \
		gui/src/raylib_rlgl_fb.cpp $(BUILD_DIR)/tests/rshapes.o \
		-o $(BUILD_DIR)/tests/raylib_port_test
	$(BUILD_DIR)/tests/raylib_port_test
	@echo "Raylib framebuffer port tests passed"

test-light-renderer:
	@mkdir -p $(BUILD_DIR)/tests
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror \
		-ffunction-sections -fdata-sections \
		-Ikernel/include/libc -Ikernel/include -Igui/include \
		-Ithird_party/stb -Ithird_party/raylib/include \
		gui/src/light_renderer.cpp tests/light_renderer_test.cpp boot/fonts.S \
		-Wl,--gc-sections -lm -o $(BUILD_DIR)/tests/light_renderer_test
	$(BUILD_DIR)/tests/light_renderer_test

test-css-style: $(CSS_GENERATED_HEADER)
	@mkdir -p $(BUILD_DIR)/tests
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror \
		-Ikernel/include -Igui/include -I$(BUILD_DIR)/gui/generated \
		tests/css_style_test.cpp gui/src/cos_css.cpp \
		-o $(BUILD_DIR)/tests/css_style_test
	$(BUILD_DIR)/tests/css_style_test

test-pe:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Ikernel/include tests/pe_test.c kernel/core/pe.c -o $(BUILD_DIR)/tests/pe_test
	$(BUILD_DIR)/tests/pe_test

test-apk:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Wno-unused-function $(LODEPNG_DEFS) \
		-Ikernel/include -Igui/include -Ithird_party/lodepng \
		tests/apk_test.c kernel/core/apk.c third_party/lodepng/lodepng.c \
		-o $(BUILD_DIR)/tests/apk_test
	$(BUILD_DIR)/tests/apk_test

test-dex:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra $(MBEDTLS_CONFIG) \
		-Ikernel/include -Ithird_party/mbedtls/include -Ithird_party/mbedtls/library \
		tests/dex_test.c kernel/core/dex.c third_party/mbedtls/library/sha1.c \
		third_party/mbedtls/library/platform_util.c -o $(BUILD_DIR)/tests/dex_test
	$(BUILD_DIR)/tests/dex_test

test-ata:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -DATA_PIO_TEST -Ikernel/include \
		tests/ata_pio_test.c kernel/drivers/ata.c -o $(BUILD_DIR)/tests/ata_pio_test
	$(BUILD_DIR)/tests/ata_pio_test

test-storage:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Ikernel/include \
		tests/storage_test.c kernel/core/storage.c kernel/core/system_install.c \
		kernel/core/vfs.c -o $(BUILD_DIR)/tests/storage_test
	$(BUILD_DIR)/tests/storage_test

test-system-install:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -no-pie -Ikernel/include \
		tests/system_install_test.c kernel/core/system_install.c \
		-o $(BUILD_DIR)/tests/system_install_test
	$(BUILD_DIR)/tests/system_install_test
	python3 -m unittest discover -s tests -p 'test_system_install_boot.py' -v

test-stdio-format:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -fno-builtin \
		-Dsnprintf=cos_snprintf -Dvsnprintf=cos_vsnprintf -Dsprintf=cos_sprintf \
		-c gui/src/stdio_format.c -o $(BUILD_DIR)/tests/stdio_format.o
	$(CC) -std=c11 -O2 -Wall -Wextra -fno-builtin tests/stdio_format_test.c \
		$(BUILD_DIR)/tests/stdio_format.o -o $(BUILD_DIR)/tests/stdio_format_test
	$(BUILD_DIR)/tests/stdio_format_test

test-ran-minesweeper:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Wno-unused-function -Igui/include -Ikernel/include \
		tests/ran_minesweeper_test.c gui/src/ran_minesweeper.c \
		kernel/core/ran_runtime.c -o $(BUILD_DIR)/tests/ran_minesweeper_test
	$(BUILD_DIR)/tests/ran_minesweeper_test

test-ran-ui-logic:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Wno-unused-function \
		-Igui/include -Ikernel/include tests/ran_ui_logic_test.c \
		gui/src/ran_ui_logic.c kernel/core/ran_runtime.c \
		-o $(BUILD_DIR)/tests/ran_ui_logic_test
	$(BUILD_DIR)/tests/ran_ui_logic_test

test-game-logic:
	@mkdir -p $(BUILD_DIR)/tests
	$(CC) -std=c11 -O2 -Wall -Wextra -Igui/include \
		tests/game_logic_test.c gui/src/cos_game_logic.c \
		-o $(BUILD_DIR)/tests/game_logic_test
	$(BUILD_DIR)/tests/game_logic_test

test-vectras-cvbi:
	python3 -m unittest discover -s tests -p 'test_vectras_cvbi.py' -v

test-install-image:
	python3 -m unittest discover -s tests -p 'test_install_image.py' -v

test-hdd-image:
	python3 -m unittest discover -s tests -p 'test_package_hdd_image.py' -v

storage-boot-test:
	@test "$(ARCH)" = i386 || { echo "storage-boot-test currently supports ARCH=i386 only"; exit 1; }
	@command -v grub-mkrescue >/dev/null 2>&1 || { echo "Missing dependency: grub-mkrescue"; exit 1; }
	@command -v xorriso >/dev/null 2>&1 || { echo "Missing dependency: xorriso"; exit 1; }
	@command -v qemu-system-i386 >/dev/null 2>&1 || { echo "Missing dependency: qemu-system-i386"; exit 1; }
	$(MAKE) STORAGE_BOOT_TEST=1 BUILD_DIR=$(STORAGE_BOOT_DIR) ISO=$(STORAGE_BOOT_ISO) iso
	@mkdir -p $(STORAGE_BOOT_DIR)
	rm -f $(STORAGE_BOOT_DISK)
	truncate -s 64M $(STORAGE_BOOT_DISK)
	bash tools/storage_boot_test.sh "$(STORAGE_BOOT_ISO)" "$(STORAGE_BOOT_DISK)"

vectras-boot-iso:
	@test "$(ARCH)" = i386 || { echo "Vectras boot profile currently supports ARCH=i386 only"; exit 1; }
	@command -v grub-mkrescue >/dev/null 2>&1 || { echo "Missing dependency: grub-mkrescue"; exit 1; }
	@command -v xorriso >/dev/null 2>&1 || { echo "Missing dependency: xorriso"; exit 1; }
	$(MAKE) VECTRAS_BOOT_TEST=1 BUILD_DIR=$(VECTRAS_BOOT_DIR) ISO=$(VECTRAS_BOOT_ISO) iso

vectras-boot-test: vectras-boot-iso
	@command -v qemu-system-i386 >/dev/null 2>&1 || { echo "Missing dependency: qemu-system-i386"; exit 1; }
	python3 tests/vectras_boot_smoke.py --iso "$(VECTRAS_BOOT_ISO)" $(if $(strip $(VECTRAS_BIOS)),--bios "$(VECTRAS_BIOS)")

clean:
	rm -rf $(BUILD_DIR) $(ISO)
