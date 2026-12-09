SWIFT_SOURCES := main.swift
SWIFTFLAGS_EXTRAS = -I$(SRCDIR)/Lib -I$(BUILDDIR) \
	-Xfrontend -enable-cross-import-overlays
LD_EXTRAS = -L$(BUILDDIR) -l_Lib_Other

all: _Lib_Other $(EXE)

include Makefile.rules

.PHONY: _Lib_Other
_Lib_Other: \
       $(call tool_prereq,$(SWIFTC_PATH)) $(call tool_prereq,$(SWIFT_FRONTEND_PATH))
	"$(MAKE)" MAKE_DSYM=$(MAKE_DSYM) CC=$(CC) SWIFTC=$(SWIFTC) \
		ARCH=$(ARCH) DSYMUTIL=$(DSYMUTIL) \
		VPATH=$(SRCDIR) -I $(SRCDIR) \
		-f $(THIS_FILE_DIR)/Makefile.rules \
		DYLIB_SWIFT_SOURCES=_Lib_Other.swift \
		DYLIB_NAME=_Lib_Other \
		DYLIB_ONLY=YES \
		SWIFTFLAGS_EXTRAS=-I$(SRCDIR)/Lib \
		SWIFT_SOURCES= \
		LD_EXTRAS= \
		all
