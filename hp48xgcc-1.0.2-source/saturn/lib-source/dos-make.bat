make
@echo The error above is expected on DOS. Ignore it.
cd libm
xgcc -nostdlib -shared -o libm *.o
cd ..
make install
