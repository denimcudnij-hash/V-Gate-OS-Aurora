/* V-Gate C (VGC) application interface, version 1. */

#ifndef VGS_H
#define VGS_H

/* Print a line of text in the V-Gate shell. */
void vgs_echo(const char *text);

/* Execute one V-Gate shell command. */
void vgs_command(const char *command);

/* Open the filename passed to this program as its first argument. */
void vgs_edit_arg(void);

#endif
