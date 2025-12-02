CC = gcc
CFLAGS = -O2 -std=c11 -Wall -Wextra
OBJS = main.o indexer.o search.o
TARGET = mini_search_engine

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) -lm

main.o: main.c indexer.h
indexer.o: indexer.c indexer.h
search.o: search.c indexer.h

clean:
	rm -f $(OBJS) $(TARGET)
