/* Small stdio-compatible interface implemented by the VGC host compiler. */
#ifndef V_GATE_STDIO_H
#define V_GATE_STDIO_H

void puts(const char *text);
void printf(const char *format, ...);
void putchar(int character);
void system(const char *command);

#endif
