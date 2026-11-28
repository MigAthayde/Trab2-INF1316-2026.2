CC = gcc
MAX ?= 60
CFLAGS = -Wall -Wextra -DMAX=$(MAX)

all: kernelSim app interController

kernelSim: kernelSim.c memory_manager.c memory_manager.h common.h
	$(CC) $(CFLAGS) -o kernelSim kernelSim.c memory_manager.c

app: app.c common.h
	$(CC) $(CFLAGS) -o app app.c

interController: interController.c
	$(CC) $(CFLAGS) -o interController interController.c

clean:
	rm -f kernelSim app interController