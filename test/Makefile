CXX ?= g++

# Any warning fails the build. The library also gets the conversion and
# shadowing checks, so a value that does not fit its type (a 300000 ms
# interval in a 16-bit field, say) stops the build instead of shipping.
WARN     = -Wall -Wextra -Werror
LIB_WARN = $(WARN) -Wconversion -Wshadow -Wundef -Wdouble-promotion
# CONFIG picks a preset or feature switches, e.g. make CONFIG=-DSS_PRESET_TINY.
# matrix.sh runs the suite under every combination that ships.
CONFIG  ?=
FLAGS    = -std=gnu++11 -g -fsanitize=address,undefined -I mock -I ../src $(CONFIG)

all: test_core
	./test_core

matrix:
	bash matrix.sh

test_core: test_core.cpp test_stress.cpp ../src/SignalSlot.cpp ../src/SignalSlot.h ../src/SignalSlotConfig.h
	$(CXX) $(FLAGS) $(LIB_WARN) -c ../src/SignalSlot.cpp -o SignalSlot.o
	$(CXX) $(FLAGS) $(WARN) test_core.cpp test_stress.cpp SignalSlot.o -o test_core

clean:
	rm -f test_core SignalSlot.o
