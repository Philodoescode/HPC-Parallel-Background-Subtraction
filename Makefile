# Makefile for HPC-Parallel-Background-Subtraction
#
# Layout:  src/ (main.cpp, mpi.cpp, bgsub_seq.h, bgsub_omp.h, bgsub_mpi.h,
#                frame_pattern.h, image_io.h, image_io.cpp)
#          third_party/ (stb_image.h, stb_image_write.h)
#          tests/ (test_seq.cpp, test_omp.cpp, test_mpi.cpp)
#          datasets/<name>/in000001.jpg ...
#
# Every run setting is a variable, so it works with any dataset:
#
#   make run-seq  DATASET=highway
#   make run-omp  DATASET=turnpike TH=20 THREADS=8
#   make run-mpi  DATASET=highway PROCS=4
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
#   PROCS    number of MPI processes                        (default: 4)
#   OUT      output folder                                  (default: output/$(DATASET))

CXX      ?= g++
CXXFLAGS ?= -O2 -fopenmp -Wall -std=c++17

ifeq ($(OS),Windows_NT)
  MPICXX  ?= $(CXX)
  MPILIBS ?= -lmsmpi
else
  MPICXX  ?= mpicxx
  MPILIBS ?=
endif
MPIEXEC  ?= mpiexec

SRC      = src/main.cpp src/image_io.cpp
HDR      = src/bgsub_seq.h src/bgsub_omp.h src/frame_pattern.h src/image_io.h
STB      = third_party/stb_image.h third_party/stb_image_write.h
BIN      = bin/main

MPI_SRC  = src/mpi.cpp src/image_io.cpp
MPI_HDR  = src/bgsub_mpi.h src/frame_pattern.h src/image_io.h
MPI_BIN  = bin/mpi

DATASET ?= highway
FOLDER  ?= datasets/$(DATASET)
M       ?= 0
TARGET  ?= 0
TH      ?= 40
THREADS ?= 4
PROCS   ?= 4
OUT     ?= output/$(DATASET)

.PHONY: all mpi run-seq run-omp run-mpi run verify test test-seq test-omp test-mpi clean help

all: $(BIN) $(MPI_BIN)

$(BIN): $(SRC) $(HDR) $(STB)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(SRC) -o $(BIN)

mpi: $(MPI_BIN)

$(MPI_BIN): $(MPI_SRC) $(MPI_HDR) $(STB)
	@mkdir -p bin
	$(MPICXX) -O2 -Wall -std=c++17 $(MPI_SRC) $(MPILIBS) -o $(MPI_BIN)

# ---- run one version ----
run-seq: $(BIN)
	./$(BIN) seq "$(FOLDER)" $(M) $(TARGET) $(TH) "$(OUT)/seq"

run-omp: $(BIN)
	./$(BIN) omp "$(FOLDER)" $(M) $(TARGET) $(TH) $(THREADS) "$(OUT)/omp"

run-mpi: $(MPI_BIN)
	$(MPIEXEC) -n $(PROCS) ./$(MPI_BIN) "$(FOLDER)" $(M) $(TARGET) $(TH) "$(OUT)/mpi"

# ---- run all three ----
run: run-seq run-omp run-mpi

# ---- run all three and check the images are identical ----
verify: run
	@cmp "$(OUT)/seq/Estimated_Background.png" "$(OUT)/omp/Estimated_Background.png" && echo "OMP Background matches Seq"
	@cmp "$(OUT)/seq/Foreground_Mask.png" "$(OUT)/omp/Foreground_Mask.png" && echo "OMP Mask matches Seq"
	@cmp "$(OUT)/seq/Estimated_Background.png" "$(OUT)/mpi/Estimated_Background.png" && echo "MPI Background matches Seq"
	@cmp "$(OUT)/seq/Foreground_Mask.png" "$(OUT)/mpi/Foreground_Mask.png" && echo "MPI Mask matches Seq"

# ---- unit tests ----
test-seq: bin/test_seq
	./bin/test_seq

bin/test_seq: tests/test_seq.cpp src/bgsub_seq.h
	@mkdir -p bin
	$(CXX) -O2 -std=c++17 tests/test_seq.cpp -o bin/test_seq

test-omp: bin/test_omp
	./bin/test_omp

bin/test_omp: tests/test_omp.cpp src/bgsub_omp.h
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) tests/test_omp.cpp -o bin/test_omp

test-mpi: bin/test_mpi
	$(MPIEXEC) -n $(PROCS) ./bin/test_mpi

bin/test_mpi: tests/test_mpi.cpp src/bgsub_mpi.h src/bgsub_seq.h
	@mkdir -p bin
	$(MPICXX) -O2 -Wall -std=c++17 tests/test_mpi.cpp $(MPILIBS) -o bin/test_mpi

test: test-seq test-omp test-mpi

clean:
	rm -rf bin output

help:
	@sed -n '3,28p' Makefile
