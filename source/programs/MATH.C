#include <stdio.h>
#include <maths.h>

int main(void) {
    puts("V-Gate stdio.h + maths.h");
    printf("2 + 3 = %d", 2 + 3);
    printf("abs(-42) = %d", abs(-42));
    printf("2^8 = %d", pow(2, 8));
    printf("clamp(99, 0, 10) = %d", clamp(99, 0, 10));
    return 0;
}
