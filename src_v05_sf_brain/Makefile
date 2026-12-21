CXX ?= aarch64-linux-android-clang++
CXXFLAGS ?= -O3 -std=c++17 -pthread -Wall -Wextra -Wno-unused-parameter

TARGET = milangmchees_v05
SRCS = src/main_lib.cpp src/nnue_bridge.cpp

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) -Iinclude $(SRCS) -o $(TARGET)

clean:
	rm -f $(TARGET)
