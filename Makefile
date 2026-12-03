# Convenience targets; everything runs inside the podman build image.
IMAGE ?= docker.io/library/archlinux:latest
BUILD ?= dxf2gds-build

.PHONY: all image shell build test gui screenshots clean

all: build

image:
	-podman run -d --name $(BUILD) -v "$(CURDIR)":/work -w /work $(IMAGE) sleep infinity
	podman exec $(BUILD) pacman -Sy --noconfirm --needed mingw-w64-gcc wine \
	  xorg-server-xvfb imagemagick xdotool python-numpy python-pip
	-podman exec $(BUILD) pip install --break-system-packages --no-deps gdstk

shell:
	podman exec -it $(BUILD) bash

build:
	podman exec $(BUILD) bash /work/build.sh

test:
	python3 tests/run_tests.py

gui:
	podman exec $(BUILD) bash /work/tests/gui_test.sh

screenshots:
	podman exec $(BUILD) bash /work/tests/gui_hero.sh

clean:
	rm -rf dist tests/out tests/fixtures
