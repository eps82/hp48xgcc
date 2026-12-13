

OBJS := AVLTree.o AllocBuf.o Bstream.o List.o Str.o StrIO.o ext_compare.o set_error.o

libLKV.a: $(OBJS)
	ar r $@ $?
	ranlib $@

clean:
	rm -f $(OBJS) libLKV.a

