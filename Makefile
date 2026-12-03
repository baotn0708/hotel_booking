CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
BUILD := build
.PHONY: all cli clean
all: $(BUILD)/hotel_cli
$(BUILD):
	mkdir -p $(BUILD)
$(BUILD)/hotel_cli: main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) main.cpp -o $@
cli: $(BUILD)/hotel_cli
	./$(BUILD)/hotel_cli
clean:
	rm -rf $(BUILD)

.PHONY: test-core sanitize
$(BUILD)/core_tests: tests/core_tests.cpp main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) tests/core_tests.cpp -o $@
test-core: $(BUILD)/core_tests
	./$(BUILD)/core_tests
sanitize: | $(BUILD)
	$(CXX) -std=c++17 -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer tests/core_tests.cpp -o $(BUILD)/core_tests_sanitize
	./$(BUILD)/core_tests_sanitize

.PHONY: web
$(BUILD)/hotel_web: web_server.cpp main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) web_server.cpp -o $@
web: $(BUILD)/hotel_web
	./$(BUILD)/hotel_web
