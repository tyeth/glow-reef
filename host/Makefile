out/%.png: ;
all:
	mkdir -p out
	gcc -O2 -g -Wall -Wextra -Wno-unused-result -fsanitize=address,undefined host/test.c main/game.c main/ui.c main/audio.c -lm -o out/test
	out/test
