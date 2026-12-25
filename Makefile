# Needs: sdcc (>= 4.2), python3. For 'make test' also gcc and libmgba (headers).
gb-print-saver.gb: src/crt0.s src/main.c src/mkfont.py
	mkdir -p build
	python3 src/mkfont.py > build/font.h
	sdasgb -o build/crt0.rel src/crt0.s
	sdcc -msm83 -c --opt-code-speed -Ibuild -o build/main.rel src/main.c
	sdcc -msm83 --no-std-crt0 --code-loc 0x200 --data-loc 0xC000 -o build/rom.ihx build/crt0.rel build/main.rel
	makebin -Z -yn PRINTSAVER -yt 0x1B -ya 16 build/rom.ihx $@
test: gb-print-saver.gb
	python3 test/mkimg.py
	gcc -O2 -w -o build/harness test/harness.c -lmgba
	./build/harness gb-print-saver.gb

.PHONY: test clean
clean:
	rm -rf build gb-print-saver.gb
