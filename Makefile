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
