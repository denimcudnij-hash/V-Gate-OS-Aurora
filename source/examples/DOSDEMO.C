#include "VGS.H"

/* This example is compiled and copied into an existing image separately. */
int main(void) {
    vgs_echo("DOS-style program injection works.");
    vgs_command("mem");
    return 0;
}
