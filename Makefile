# C_OS 25.10 "Questing Quokka" — Bare-Metal x86 Build System
# Pure Assembly (.S) + Freestanding C (.c) + Freestanding C++ (.cpp)

CC      := gcc
CXX     := g++
LD      := ld
OBJCOPY := objcopy

BUILD_DIR := build
ISO_STAGE := $(BUILD_DIR)/isodir
KERNEL    := $(BUILD_DIR)/kernel.elf
ISO       := c_os.iso

INCLUDES := -Ikernel/include -Igui/include

COMMON_FLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic \
                -mno-sse -mno-sse2 -mno-mmx -mno-80387 -O2 -Wall -Wextra $(INCLUDES)

ASFLAGS  := -m32 -ffreestanding -nostdlib
CFLAGS   := $(COMMON_FLAGS) -std=c11
CXXFLAGS := $(COMMON_FLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics
LDFLAGS  := -m elf_i386 -nostdlib -z max-page-size=0x1000 -T linker.ld

ASM_SRCS := $(wildcard boot/*.S)
C_SRCS   := $(wildcard kernel/core/*.c) $(wildcard kernel/drivers/*.c)
CPP_SRCS := $(wildcard kernel/core/*.cpp) $(wildcard gui/src/*.cpp)

ASM_OBJS := $(patsubst %.S,$(BUILD_DIR)/%.o,$(ASM_SRCS))
C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS))
CPP_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CPP_SRCS))

OBJS := $(ASM_OBJS) $(C_OBJS) $(CPP_OBJS)

.PHONY: all kernel iso clean run

all: kernel

kernel: $(KERNEL)

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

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
