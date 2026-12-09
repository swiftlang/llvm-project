C_SOURCES := main.c

ifeq "$(OS)" "Windows_NT"
	# nodebug() has no debug info, and without a symbol table lldb does not
	# know where it starts, so it cannot step out of it. clang -g makes
	# lld-link write a PDB but no symbol table: embed one in the executable.
	LD_EXTRAS := -Wl,/debug:symtab
endif

include Makefile.rules
