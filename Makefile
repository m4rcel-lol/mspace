# Makefile
prefix ?= /usr/local
bindir = $(prefix)/bin

build:
	g++ main.cpp -o space -lncurses

install:
	install -D space $(DESTDIR)$(bindir)/space

clean:
	rm -f space
