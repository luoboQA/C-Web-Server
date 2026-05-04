CC = gcc
CFLAGS = -Wall -Wextra -g
LDFLAGS = -lm

SRCS = server.c cache.c file.c mime.c net.c hashtable.c llist.c
OBJS = $(SRCS:.c=.o)
TARGET = webserver

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

run: $(TARGET)
	./$(TARGET)

.PHONY: all clean run