CXX ?= g++
FLAGS = -std=gnu++11 -Wall -Wextra -Wno-unused-parameter -g -fsanitize=address,undefined -I mock -I ../src

all: test_core
	./test_core

test_core: test_core.cpp test_compat.cpp ../src/SignalSlot.cpp ../src/SignalSlot.h ../src/SignalSlotConfig.h
	$(CXX) $(FLAGS) test_core.cpp test_compat.cpp ../src/SignalSlot.cpp -o test_core

clean:
	rm -f test_core
