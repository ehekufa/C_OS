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
            -Ithird_party/lvgl -Ithird_party/lvgl/include -Ithird_party/lvgl/src -Ithird_party/plutovg/include

BASE_FLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -O2 -DLV_CONF_INCLUDE_SIMPLE

# Kernel core & IRQ handlers: strictly no FPU/SSE so interrupts never clobber x87 registers
KRN_FLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -mno-80387 -Wall -Wextra $(BASE_INC)

# GUI, LVGL v9.6.0 & PlutoVG v1.3.3: hardware x87 387 FPU enabled (boot/boot.S runs fninit)
GUI_DEFS  := -DLV_CONF_INCLUDE_SIMPLE -DPLUTOVG_BUILD_STATIC -DPLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD
GUI_FLAGS := $(BASE_FLAGS) -mno-sse -mno-sse2 -mno-mmx -m80387 -mfpmath=387 $(GUI_DEFS) $(BASE_INC)

ASFLAGS      := -m32 -ffreestanding -nostdlib
KRN_CFLAGS   := $(KRN_FLAGS) -std=c11
KRN_CXXFLAGS := $(KRN_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics
GUI_CFLAGS   := $(GUI_FLAGS) -std=c11 -w
GUI_CXXFLAGS := $(GUI_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics -Wall -Wextra -Wno-deprecated-declarations

LDFLAGS := -m elf_i386 -nostdlib -z max-page-size=0x1000 -T linker.ld
DEPFLAGS := -MMD -MP

ASM_SRCS     := $(wildcard boot/*.S)
KRN_C_SRCS   := $(wildcard kernel/core/*.c) $(wildcard kernel/drivers/*.c)
KRN_CPP_SRCS := $(wildcard kernel/core/*.cpp)
GUI_C_SRCS   := $(wildcard gui/src/*.c)
GUI_CPP_SRCS := $(wildcard gui/src/*.cpp)
PLUTO_SRCS   := $(wildcard third_party/plutovg/source/*.c)
LVGL_SRCS    := $(shell find third_party/lvgl/src -name '*.c')

ASM_OBJS     := $(patsubst %.S,$(BUILD_DIR)/%.o,$(ASM_SRCS))
KRN_C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(KRN_C_SRCS))
KRN_CPP_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(KRN_CPP_SRCS))
GUI_C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(GUI_C_SRCS))
GUI_CPP_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(GUI_CPP_SRCS))
PLUTO_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(PLUTO_SRCS))
LVGL_OBJS    := $(patsubst %.c,$(BUILD_DIR)/%.o,$(LVGL_SRCS))

OBJS := $(ASM_OBJS) $(KRN_C_OBJS) $(KRN_CPP_OBJS) $(GUI_C_OBJS) $(GUI_CPP_OBJS) $(PLUTO_OBJS) $(LVGL_OBJS)

-include $(OBJS:.o=.d)

.PHONY: all kernel iso clean run

all: kernel

kernel: $(KERNEL)

$(BUILD_DIR)/boot/%.o: boot/%.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KRN_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(KRN_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: gui/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GUI_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/gui/%.o: gui/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(GUI_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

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
	qemu-system-i386 -cdrom $(ISO) -m 256M -vga std -serial stdio

clean:
	rm -rf $(BUILD_DIR) $(ISO)
