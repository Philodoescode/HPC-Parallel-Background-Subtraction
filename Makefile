# Makefile for HPC-Parallel-Background-Subtraction
#
# Layout:  src/ (main.cpp, bgsub_seq.h, bgsub_omp.h, image_io.h, image_io.cpp)
#          third_party/ (stb_image.h, stb_image_write.h)
#          datasets/<name>/in000001.jpg ...
#
# Every run setting is a variable, so it works with any dataset:
#
#   make run-seq  DATASET=highway
#   make run-omp  DATASET=turnpike TH=20 THREADS=8
#   make verify   FOLDER=my_data/frames M=200 TARGET=100 TH=30 OUT=output/mine
#
# Variables (override on the command line):
#   DATASET  name of the folder inside datasets/            (default: highway)
#   FOLDER   folder with the frames (main finds the naming   (default: datasets/$(DATASET))
#            pattern by itself, so no pattern is needed)
#   M        number of frames to use, 0 = all the frames    (default: 0)
#            found in the folder
#   TARGET   frame (1..M) used for the foreground mask,     (default: 0)
#            0 = the middle frame (M/2)
#   TH       threshold of the foreground mask               (default: 40)
#   THREADS  number of OpenMP threads                       (default: 4)
#   OUT      output folder                                  (default: output/$(DATASET))

CXX      ?= g++
CXXFLAGS ?= -O2 -fopenmp -Wall -std=c++17

SRC  = src/main.cpp src/image_io.cpp
HDR  = src/bgsub_seq.h src/bgsub_omp.h src/image_io.h
STB  = third_party/stb_image.h third_party/stb_image_write.h
BIN  = bin/main

DATASET ?= highway
FOLDER  ?= datasets/$(DATASET)
M       ?= 0
TARGET  ?= 0
TH      ?= 40
THREADS ?= 4
OUT     ?= output/$(DATASET)

.PHONY: all run-seq run-omp run verify test clean help

all: $(BIN)

$(BIN): $(SRC) $(HDR) $(STB)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(SRC) -o $(BIN)

# ---- run one version ----
run-seq: $(BIN)
	./$(BIN) seq "$(FOLDER)" $(M) $(TARGET) $(TH) "$(OUT)/seq"

run-omp: $(BIN)
	./$(BIN) omp "$(FOLDER)" $(M) $(TARGET) $(TH) $(THREADS) "$(OUT)/omp"

# ---- run both ----
run: run-seq run-omp

# ---- run both and check the images are identical ----
verify: run
	@cmp "$(OUT)/seq/Estimated_Background.png" "$(OUT)/omp/Estimated_Background.png" && echo "Backgrounds match"
	@cmp "$(OUT)/seq/Foreground_Mask.png" "$(OUT)/omp/Foreground_Mask.png" && echo "Masks match"

# ---- optional unit test (only if tests/test_seq.cpp exists) ----
ifneq ($(wildcard tests/test_seq.cpp),)
test: bin/test_seq
	./bin/test_seq

bin/test_seq: tests/test_seq.cpp src/bgsub_seq.h src/image_io.h
	@mkdir -p bin
	$(CXX) -O2 -std=c++17 tests/test_seq.cpp -o bin/test_seq
else
test:
	@echo "no tests/test_seq.cpp, nothing to test"
endif

clean:
	rm -rf bin output

help:
	@sed -n '3,24p' Makefile
