CMAKE ?= cmake
PRESET ?= CECHWN
JOBS ?= 4
CACHE_FILE := build/$(PRESET)/CMakeCache.txt

.PHONY: all build configure clean

all: build

configure:
	$(CMAKE) --preset $(PRESET)

build: $(CACHE_FILE)
	$(CMAKE) --build --preset $(PRESET) --parallel $(JOBS)

$(CACHE_FILE):
	$(CMAKE) --preset $(PRESET)

clean:
	$(CMAKE) --build --preset $(PRESET) --target clean
