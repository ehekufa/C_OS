SHELL := /bin/bash

ARCHISO_PROFILE ?= profiles/cos-live
ARCHISO_WORK_DIR ?= build/archiso
ARCHISO_OUT_DIR ?= out
RAN_BUILD_DIR ?= build/ran-live
RAN_OVERLAY_BUILDER ?= tools/build_ran_live_overlay.sh
MKARCHISO ?= mkarchiso

.PHONY: all iso live-iso verify-iso validate test clean

all: live-iso

iso: live-iso

live-iso: validate
	@command -v "$(MKARCHISO)" >/dev/null 2>&1 || { \
		echo "mkarchiso is required. Build on Arch Linux after installing the archiso package." >&2; \
		exit 127; \
	}
	@mkdir -p "$(ARCHISO_WORK_DIR)" "$(ARCHISO_OUT_DIR)"
	@find "$(ARCHISO_OUT_DIR)" -maxdepth 1 -type f -name 'c-os-live-*-x86_64.iso' -delete
	RAN_BUILD_ROOT="$(RAN_BUILD_DIR)" bash "$(RAN_OVERLAY_BUILDER)"
	$(MKARCHISO) -v -w "$(ARCHISO_WORK_DIR)" -o "$(ARCHISO_OUT_DIR)" "$(ARCHISO_PROFILE)"
	@iso="$$(find "$(ARCHISO_OUT_DIR)" -maxdepth 1 -type f -name 'c-os-live-*-x86_64.iso' -print -quit)"; \
	bytes="$$(stat -c '%s' "$$iso")"; \
	mib="$$(awk -v bytes="$$bytes" 'BEGIN { printf "%.2f", bytes / 1048576 }')"; \
	printf 'ISO size: %s bytes (%s MiB)\n' "$$bytes" "$$mib"

verify-iso: live-iso
	@iso="$$(find "$(ARCHISO_OUT_DIR)" -maxdepth 1 -type f -name 'c-os-live-*-x86_64.iso' -print -quit)"; \
	python3 tools/verify_archiso_image.py "$$iso"

validate:
	python3 tools/validate_archiso_profile.py "$(ARCHISO_PROFILE)"

test: validate

clean:
	rm -rf "$(ARCHISO_WORK_DIR)" "$(RAN_BUILD_DIR)" \
		"$(ARCHISO_PROFILE)/airootfs/opt/ran-sdk" \
		"$(ARCHISO_PROFILE)/airootfs/usr/include/raylib.h" \
		"$(ARCHISO_PROFILE)/airootfs/usr/include/rlgl.h" \
		"$(ARCHISO_PROFILE)/airootfs/usr/include/raymath.h" \
		"$(ARCHISO_PROFILE)/airootfs/usr/lib/c-os-live" \
		"$(ARCHISO_PROFILE)/airootfs/usr/lib/cmake/raylib" \
		"$(ARCHISO_PROFILE)/airootfs/usr/lib/pkgconfig/raylib.pc" \
		"$(ARCHISO_PROFILE)/airootfs/usr/share/c-os-live/ran" \
		"$(ARCHISO_PROFILE)/airootfs/usr/share/licenses/ran" \
		"$(ARCHISO_PROFILE)/airootfs/usr/share/licenses/raylib"
	@if [[ -d "$(ARCHISO_PROFILE)/airootfs/usr/lib" ]]; then \
		find "$(ARCHISO_PROFILE)/airootfs/usr/lib" -maxdepth 1 -name 'libraylib.so*' -delete; \
	fi
	@if [[ -d "$(ARCHISO_OUT_DIR)" ]]; then \
		find "$(ARCHISO_OUT_DIR)" -maxdepth 1 -type f -name 'c-os-live-*-x86_64.iso' -delete; \
		rmdir "$(ARCHISO_OUT_DIR)" 2>/dev/null || true; \
	fi
