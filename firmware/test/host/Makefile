# Unit tests for the portable core, built with the PC's compiler.
#   make          phase 1 (rules)
#   make tinyml   phase 2 (adds the TinyML decider)
CORE = ../../src/core
SRC  = test_core.cpp $(CORE)/types.cpp $(CORE)/decider.cpp $(CORE)/controller.cpp $(CORE)/greenhouse_sim.cpp $(CORE)/codecs.cpp
FLAGS = -std=c++17 -O2 -Wall -Wextra

test: $(SRC)
	g++ $(FLAGS) $(SRC) -o test_core && ./test_core

tinyml: $(SRC) $(CORE)/tinyml.cpp
	g++ $(FLAGS) -DENABLE_TINYML $(SRC) $(CORE)/tinyml.cpp -o test_core_ml && ./test_core_ml

clean:
	rm -f test_core test_core_ml telemetry_sample.json
