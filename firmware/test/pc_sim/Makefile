# Run the firmware's FreeRTOS tasks on your laptop (simulated sensors).
#   make run              normal speed (SIM_SPEED 10)
#   make run SPEED=100    faster greenhouse clock
SPEED ?= 10
SRC = $(shell find ../../src -name '*.cpp') posix_port.cpp

fw_pc: $(SRC)
	g++ -std=gnu++17 -O1 -Istubs -DSENSOR_SOURCE_SIM -DSIM_SPEED=$(SPEED) $(SRC) -o fw_pc -lpthread

run: fw_pc
	./fw_pc

clean:
	rm -f fw_pc
