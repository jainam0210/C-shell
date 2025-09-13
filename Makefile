# LLM Generated Code Begins
# Makefile for the custom C shell

# Compiler and flags as specified in the project requirements
CC = gcc
CFLAGS = -std=c99 \
         -D_POSIX_C_SOURCE=200809L \
         -D_XOPEN_SOURCE=700 \
         -Wall -Wextra -Werror \
         -Wno-unused-parameter \
         -fno-asm

# Directories
SRC_DIR = src
INCLUDE_DIR = include
OBJ_DIR = obj

# Find all .c source files in the source directory
SOURCES = $(wildcard $(SRC_DIR)/*.c)
# Generate corresponding object file names in the object directory
OBJECTS = $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SOURCES))

# Final executable name
TARGET = shell.out

# Default 'make' command builds the final executable
all: $(TARGET)

# Link object files to create the final executable
$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^

# Rule to compile a .c source file into a .o object file
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(OBJ_DIR)
	$(CC) $(CFLAGS) -I$(INCLUDE_DIR) -c $< -o $@

# Rule to clean up build artifacts
clean:
	rm -rf $(OBJ_DIR) $(TARGET)

# Phony targets to prevent conflicts with file names
.PHONY: all clean
# LLM Generated Code Ends