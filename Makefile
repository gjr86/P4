# Makefile for Nim game

CC = gcc
CFLAGS = -Wall -Werror -fsanitize=address,undefined -g
SRCS = nimd.c play_nim.c
OBJS = $(SRCS:.c=.o)
TARGET = nimd

.PHONY: all nimd clean

all: $(TARGET)

nimd: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(TARGET)

%.o: %.c play_nim.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(TARGET) $(OBJS)

run:
	./nimd 5050

testC:
	./testc 