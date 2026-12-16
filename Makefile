CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
PKG = gtk4 sqlite3 json-glib-1.0 libcurl
CPPFLAGS = $(shell pkg-config --cflags $(PKG))
LDLIBS = $(shell pkg-config --libs $(PKG))

SOURCES = src/main.c src/app.c src/db.c src/core.c src/brand_header.c src/profile_menu.c
OBJECTS = $(SOURCES:.c=.o)
TARGET = AquaFlow.exe

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) $(OBJECTS) $(LDLIBS) -o $@

src/%.o: src/%.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

test:
	$(CC) $(CFLAGS) -I src tests/test_core.c src/core.c -o tests/test_core.exe
	./tests/test_core.exe
	$(CC) $(CFLAGS) -I src tests/test_db.c src/db.c src/core.c $(shell pkg-config --libs sqlite3) -o tests/test_db.exe
	./tests/test_db.exe

clean:
	rm -f $(OBJECTS) $(TARGET) tests/test_core.exe tests/test_db.exe tests/test.db
