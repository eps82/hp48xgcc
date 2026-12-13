

CP = cp
export CP

VARIABLES_ONLY := TRUE
include make.def

DIRS	 = libgcc libc libm libcore libgraph stub gccldd
LIBS	 = lib

all: $(LIBS)

lib:
	@for i in $(DIRS); do \
		(cd $$i; $(MAKE) -e $@) || exit 1; \
	done

clean:
	rm -f *.o a.out *.i *.sl *.slo
	rm -f $(LIBDIR)/*.slo
	rm -f $(HPDIR)/*.sl
	@for i in $(DIRS); do \
		(cd $$i; $(MAKE) -e $@) || exit 1; \
	done

install:
	@for i in $(DIRS); do \
		(cd $$i; $(MAKE) -e $@) || exit 1; \
	done
	
