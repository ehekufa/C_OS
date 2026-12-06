SHELL := /bin/bash

ARCHISO_PROFILE ?= profiles/cos-live
ARCHISO_WORK_DIR ?= build/archiso
ARCHISO_OUT_DIR ?= out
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
	$(MKARCHISO) -v -w "$(ARCHISO_WORK_DIR)" -o "$(ARCHISO_OUT_DIR)" "$(ARCHISO_PROFILE)"
	@ls -lh "$(ARCHISO_OUT_DIR)"/c-os-live-*-x86_64.iso

verify-iso: live-iso
	@iso="$$(find "$(ARCHISO_OUT_DIR)" -maxdepth 1 -type f -name 'c-os-live-*-x86_64.iso' -print -quit)"; \
	python3 tools/verify_archiso_image.py "$$iso"

validate:
	python3 tools/validate_archiso_profile.py "$(ARCHISO_PROFILE)"

test: validate

clean:
	rm -rf "$(ARCHISO_WORK_DIR)"
	@if [[ -d "$(ARCHISO_OUT_DIR)" ]]; then \
		find "$(ARCHISO_OUT_DIR)" -maxdepth 1 -type f -name 'c-os-live-*-x86_64.iso' -delete; \
		rmdir "$(ARCHISO_OUT_DIR)" 2>/dev/null || true; \
	fi
