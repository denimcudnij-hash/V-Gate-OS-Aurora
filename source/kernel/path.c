#include "path.h"

// Власні функції роботи з рядками для автономного (freestanding) режиму
int vgate_strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

void vgate_strcpy(char* dest, const char* src) {
    while ((*dest++ = *src++));
}

void parse_vgate_path(const char* path, VGatePath* out_path) {
    out_path->drive = '\0';
    out_path->folder_count = 0;
    out_path->filename[0] = '\0';
    
    int i = 0;

    // Визначаємо диск
    if (path[0] != '\0' && path[1] == ':') {
        out_path->drive = path[0];
        i = 2; 
    }

    char buffer[32];
    int buf_idx = 0;

    // Парсимо рядок. Працює як з '|', так і з '\'
    while (path[i] != '\0') {
        if (path[i] == '|' || path[i] == '\\') {
            if (buf_idx > 0) {
                buffer[buf_idx] = '\0';
                if (out_path->folder_count < 10) {
                    vgate_strcpy(out_path->folders[out_path->folder_count], buffer);
                    out_path->folder_count++;
                }
                buf_idx = 0;
            }
        } else {
            if (buf_idx < 31) {
                buffer[buf_idx++] = path[i];
            }
        }
        i++;
    }

    if (buf_idx > 0) {
        buffer[buf_idx] = '\0';
        vgate_strcpy(out_path->filename, buffer);
    }
}