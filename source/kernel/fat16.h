#ifndef FAT16_H
#define FAT16_H

#include "path.h"

// ================================================
// BPB (BIOS Parameter Block) — зчитується з LBA 0
// ================================================
typedef struct {
    unsigned char  jmp[3];
    char           oem_name[8];
    unsigned short bytes_per_sector;
    unsigned char  sectors_per_cluster;
    unsigned short reserved_sectors;
    unsigned char  fat_count;
    unsigned short root_entry_count;
    unsigned short total_sectors_short;
    unsigned char  media_type;
    unsigned short sectors_per_fat;
    unsigned short sectors_per_track;
    unsigned short head_count;
    unsigned int   hidden_sectors;
    unsigned int   total_sectors_large;
    unsigned char  drive_number;
    unsigned char  reserved;
    unsigned char  boot_signature;
    unsigned int   volume_id;
    char           volume_label[11];
    char           fs_type[8];
} __attribute__((packed)) fat16_bpb_t;

// ================================================
// Directory Entry (32 байти)
// ================================================
typedef struct {
    char           filename[8];
    char           ext[3];
    unsigned char  attributes;
    unsigned char  reserved[10];
    unsigned short modify_time;
    unsigned short modify_date;
    unsigned short starting_cluster;
    unsigned int   file_size;
} __attribute__((packed)) fat16_entry_t;

// ================================================
// PATH реєстр — таблиця команда -> файл
// Читається з PATH.CFG при старті ядра
// ================================================
#define PATH_MAX_ENTRIES  32
#define PATH_NAME_LEN     16   // макс довжина імені команди
#define PATH_FILE_LEN     24   // макс довжина імені файлу (8.3 + шлях)

typedef struct {
    char command[PATH_NAME_LEN];   // напр. "EDIT"
    char filename[PATH_FILE_LEN];  // напр. "EDIT.VGS"
} path_entry_t;

typedef struct {
    path_entry_t entries[PATH_MAX_ENTRIES];
    int          count;
} path_registry_t;

// ================================================
// Публічне API
// ================================================

// Ініціалізація ФС
int  fat16_init(void);

// Завантаження бінарника у буфер. Повертає розмір або 0.
int  fat16_load_file(const char *filename, unsigned char *dest_buffer);

// Читання текстового файлу на екран (команда type)
void fat16_read_file(const VGatePath *path);

// Список файлів (команда dir)
void fat16_list_dir(const VGatePath *path);

// Заглушки запису (будуть реалізовані в наступній версії)
void fat16_make_directory(const VGatePath *path);
void fat16_remove_object(const VGatePath *path);

// PATH реєстр
int  fat16_load_path_registry(path_registry_t *out_registry);
const char* fat16_path_lookup(const path_registry_t *reg, const char *command);

// Для shell — список файлів без VGatePath (використовується в VGS syscall)
void fat16_list_directory(void);

#endif