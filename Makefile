CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
LDFLAGS ?= -mwindows
PKG = gtk4 sqlite3 json-glib-1.0 libcurl
CPPFLAGS = $(shell pkg-config --cflags $(PKG))
LDLIBS = $(shell pkg-config --libs $(PKG))

SOURCES = src/main.c src/app.c src/db.c src/core.c src/brand_header.c src/profile_menu.c
OBJECTS = $(SOURCES:.c=.o)
TARGET = AquaFlow.exe
RESOURCE_OBJ = $(if $(wildcard resources/aquaflow.ico),resources.o,)

.PHONY: all clean test dist

all: $(TARGET)

$(TARGET): $(OBJECTS) $(RESOURCE_OBJ)
	$(CC) $(CFLAGS) $(OBJECTS) $(RESOURCE_OBJ) $(LDFLAGS) $(LDLIBS) -o $@

src/%.o: src/%.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

resources.o: resources.rc resources/aquaflow.ico
	windres resources.rc -O coff -o $@

test:
	$(CC) $(CFLAGS) -I src tests/test_core.c src/core.c -o tests/test_core.exe
	./tests/test_core.exe
	$(CC) $(CFLAGS) -I src $(shell pkg-config --cflags sqlite3 glib-2.0) tests/test_db.c src/db.c src/core.c $(shell pkg-config --libs sqlite3 glib-2.0) -o tests/test_db.exe
	./tests/test_db.exe

dist:
	bash build_dist.sh

clean:
	rm -f $(OBJECTS) resources.o $(TARGET) tests/test_core.exe tests/test_db.exe tests/test.db
