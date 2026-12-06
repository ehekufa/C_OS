SHELL := /bin/bash

BUILDROOT_SCRIPT := tools/build_buildroot.sh
BUILDROOT_PROFILE ?= source
BUILDROOT_OUTPUT_DIR ?= $(abspath build/buildroot-output-$(BUILDROOT_PROFILE))
BUILDROOT_OUTPUT := $(BUILDROOT_OUTPUT_DIR)
ISO := out/c-os-live-x86_64.iso
XORRISO := $(BUILDROOT_OUTPUT)/host/bin/xorriso
export BUILDROOT_PROFILE BUILDROOT_OUTPUT_DIR

.PHONY: all iso build gcc-package verify-iso bundle validate test ran-test clean distclean

all: verify-iso

iso: build

build: validate
	bash "$(BUILDROOT_SCRIPT)" iso

gcc-package: validate
	bash "$(BUILDROOT_SCRIPT)" sdk

verify-iso: build
	python3 tools/verify_c_os_iso.py "$(ISO)" --xorriso "$(XORRISO)"

# Build the ISO and optional SDK in one Buildroot pass, then run the ISO checks.
bundle: validate
	bash "$(BUILDROOT_SCRIPT)" sdk
	python3 tools/verify_c_os_iso.py "$(ISO)" --xorriso "$(XORRISO)"

validate:
	python3 tools/validate_c_os.py

# Build and exercise the pinned Ran SDK and its C FFI example without building Linux.
ran-test:
	bash tools/build_ran_sdk.sh

test: validate
	bash tools/test_cos_gui.sh
	bash tools/test_release_signatures.sh

clean:
	rm -rf "$(BUILDROOT_OUTPUT)" build/buildroot-output-source build/buildroot-output-fast build/ran-sdk-build out

distclean: clean
	rm -rf build/buildroot-source-2026.11 build/buildroot-2026.11.tar.gz \
		build/buildroot-dl-source build/buildroot-dl-fast \
		build/ccache-source build/ccache-fast
