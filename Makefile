# Shortcuts for everything you do with this project. Start with `make help`.

# PlatformIO from Homebrew/pipx if present, otherwise the copy that the VS Code extension installs.
PIO := $(shell command -v pio 2>/dev/null || ls $(HOME)/.platformio/penv/bin/pio 2>/dev/null || echo pio)
CLANG_FORMAT ?= clang-format
CLANG_FORMAT_MAJOR := 23
SOURCES := $(shell find src lib test include -name '*.cpp' -o -name '*.h' | grep -v secrets.h)

# Serial port of the board. Found automatically; override with e.g. `make flash PORT=/dev/cu.usbserial-110`.
PORT ?=

.DEFAULT_GOAL := help
.PHONY: help setup test sim sim-build sim-test screenshots build build-toi build-hwtest ports flash flash-hwtest monitor erase \
        mock-server mock-test format format-check check clean need-pio

help: ## List all commands
	@echo "MySpeedPuzzling stopwatch - available commands:"
	@echo
	@grep -hE '^[a-z-]+:.*## ' $(MAKEFILE_LIST) | awk -F':.*## ' '{printf "  make %-14s %s\n", $$1, $$2}'
	@echo
	@echo "First time here? Read docs/FIRST-FLASH.md."

setup: ## Install the tools (PlatformIO, clang-format) with Homebrew, or check that they are there
	@./scripts/setup.sh

need-pio:
	@command -v "$(PIO)" >/dev/null 2>&1 || { echo "PlatformIO is not installed. Run: make setup"; exit 1; }

test: need-pio ## Run the unit tests on this computer
	@"$(PIO)" test -e native

sim: sim-build ## Run the stopwatch simulator in this terminal
	@./.pio/build/sim/program $(ARGS)

sim-build: need-pio
	@"$(PIO)" run -s -e sim

sim-test: sim-build ## Simulate a power loss and check that the session is recovered
	@python3 scripts/sim_smoke_test.py ./.pio/build/sim/program

screenshots: sim-build ## Regenerate the pictures in docs/images
	@python3 scripts/screenshots.py ./.pio/build/sim/program docs/images

build: build-toi build-hwtest ## Build both firmwares (stopwatch and hardware test)

build-toi: need-pio
	@"$(PIO)" run -e toi

build-hwtest: need-pio
	@"$(PIO)" run -e hwtest

ports: ## List serial ports and show which one is the board
	@./scripts/find-port.sh --explain

flash-hwtest: need-pio ## Flash the hardware test (do this first)
	@port=$$(./scripts/find-port.sh "$(PORT)") && "$(PIO)" run -e hwtest -t upload --upload-port "$$port"

flash: need-pio ## Flash the stopwatch
	@port=$$(./scripts/find-port.sh "$(PORT)") && "$(PIO)" run -e toi -t upload --upload-port "$$port"

monitor: need-pio ## Show what the board prints (quit with Ctrl+C)
	@port=$$(./scripts/find-port.sh "$(PORT)") && "$(PIO)" device monitor -e toi --port "$$port"

erase: need-pio ## Erase the whole flash, including stored results (asks first)
	@port=$$(./scripts/find-port.sh "$(PORT)") || exit 1; \
	echo "This erases EVERYTHING on the board: firmware, settings and all stored results,"; \
	echo "including results that were not synced yet. It cannot be undone."; \
	printf "Type 'erase' to continue: "; read answer; \
	if [ "$$answer" = "erase" ]; then "$(PIO)" run -e toi -t erase --upload-port "$$port"; \
	else echo "Nothing was erased."; exit 1; fi

mock-server: ## Run a local sync server for testing (quit with Ctrl+C)
	@python3 tools/mock_server.py $(ARGS)

mock-test: sim-build ## Sync the simulator with the mock server and check the result
	@python3 scripts/sync_e2e_test.py ./.pio/build/sim/program

format: ## Format the source code
	@$(CLANG_FORMAT) -i $(SOURCES)

# Other major versions format slightly differently, so the check would fail for no good reason.
format-check: ## Check the source code formatting
	@command -v $(CLANG_FORMAT) >/dev/null 2>&1 || { echo "clang-format is not installed. Run: make setup"; exit 1; }
	@if $(CLANG_FORMAT) --version | grep -q "version $(CLANG_FORMAT_MAJOR)\."; then \
		$(CLANG_FORMAT) --dry-run --Werror $(SOURCES) && echo "Formatting is OK."; \
	else echo "SKIPPED formatting check: it needs clang-format $(CLANG_FORMAT_MAJOR), CI will check it."; fi

check: format-check test sim-test mock-test build ## Everything CI runs
	@echo "All checks passed."

clean: need-pio ## Delete build results
	@"$(PIO)" run -t clean -e toi -e hwtest -e sim
