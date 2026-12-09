CXX ?= c++
CPPFLAGS += -Iinclude
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
PREFIX ?= /usr/local
BUILD ?= build
PYTHON ?= python3
HEADER := include/cache_rmq/index.hpp

.PHONY: all test benchmark example install clean
all: $(BUILD)/cache-rmq

$(BUILD):
	mkdir -p "$@"

$(BUILD)/cache-rmq: tools/query.cpp $(HEADER) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 $< -o "$@"

$(BUILD)/test: tests/index_test.cpp $(HEADER) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 -pthread $< -o "$@"

$(BUILD)/bench: main.cpp rmq.hpp $(HEADER) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 $< -o "$@"

$(BUILD)/telemetry: examples/telemetry.cpp $(HEADER) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 $< -o "$@"

example: $(BUILD)/telemetry
	"$(BUILD)/telemetry"

benchmark: $(BUILD)/bench
	"$(BUILD)/bench"

test: $(BUILD)/test $(BUILD)/cache-rmq $(BUILD)/bench
	"$(BUILD)/test"
	"$(BUILD)/bench" --test
	$(PYTHON) tests/cli_test.py "$(BUILD)/cache-rmq"

install: $(BUILD)/cache-rmq
	install -d "$(DESTDIR)$(PREFIX)/include/cache_rmq" "$(DESTDIR)$(PREFIX)/bin"
	install -m 644 $(HEADER) "$(DESTDIR)$(PREFIX)/include/cache_rmq/index.hpp"
	install -m 755 "$(BUILD)/cache-rmq" "$(DESTDIR)$(PREFIX)/bin/cache-rmq"

clean:
	$(RM) "$(BUILD)/cache-rmq" "$(BUILD)/test" "$(BUILD)/bench" "$(BUILD)/telemetry"
