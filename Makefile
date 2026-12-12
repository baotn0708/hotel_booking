CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
BUILD := build

.PHONY: all cli web test test-core test-api sanitize clean
all: $(BUILD)/hotel_cli $(BUILD)/hotel_web

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/hotel_cli: main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) main.cpp -o $@

$(BUILD)/hotel_web: web_server.cpp main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) web_server.cpp -o $@

$(BUILD)/core_tests: tests/core_tests.cpp main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) tests/core_tests.cpp -o $@

cli: $(BUILD)/hotel_cli
	./$(BUILD)/hotel_cli

web: $(BUILD)/hotel_web
	./$(BUILD)/hotel_web

test-core: $(BUILD)/core_tests
	./$(BUILD)/core_tests

test-api: $(BUILD)/hotel_web
	python3 tests/api_tests.py

test: test-core test-api

sanitize: | $(BUILD)
	$(CXX) -std=c++17 -g -O1 -Wall -Wextra -Wpedantic -fsanitize=address,undefined -fno-omit-frame-pointer tests/core_tests.cpp -o $(BUILD)/core_tests_sanitize
	./$(BUILD)/core_tests_sanitize

clean:
	rm -rf $(BUILD)

.PHONY: experiments test-examples report
EXPERIMENTS := kiem-chung minh-hoa do-lich so-sanh
experiments: $(addprefix $(BUILD)/,$(EXPERIMENTS))
$(BUILD)/%: experiments/%.cpp main.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -I. $< -o $@
test-examples: $(BUILD)/minh-hoa $(BUILD)/kiem-chung $(BUILD)/so-sanh
	./$(BUILD)/minh-hoa
	./$(BUILD)/kiem-chung $(BUILD)/kiem-chung.bin
	./$(BUILD)/so-sanh
report:
	mkdir -p $(BUILD)/report
	cd report/latex && pdflatex -halt-on-error -interaction=nonstopmode -output-directory=../../$(BUILD)/report main.tex
	cd report/latex && pdflatex -halt-on-error -interaction=nonstopmode -output-directory=../../$(BUILD)/report main.tex
