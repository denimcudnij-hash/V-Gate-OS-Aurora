/* Integer helpers understood inside printf()/putchar() expressions by VGC. */
#ifndef V_GATE_MATHS_H
#define V_GATE_MATHS_H

int abs(int value);
int min(int left, int right);
int max(int left, int right);
int pow(int base, int exponent);
int clamp(int value, int lower, int upper);

#endif
