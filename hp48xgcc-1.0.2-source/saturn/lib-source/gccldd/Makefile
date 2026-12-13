include ../make.def

LIB = GCCLDD

lib:	GCCLDD

GCCLDD: GCCLDD.s
	$(CC) -c -exe -o $@ $?

$(HPDIR)/GCCLDD: GCCLDD
	$(CP) $? $@

install: $(HPDIR)/GCCLDD

