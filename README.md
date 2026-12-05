# 6502emu
一个模拟器

# run?

```code
gcc cpu6502.c -o 6502.exe -O2 -Wall
ca65 --cpu 6502 1.asm
ld65 -C link.cfg -o daima.bin 1.o
.\6502.exe daima.bin
```
