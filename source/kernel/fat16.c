#include "fat16.h"
#include "usb_ehci.h"
#include "vga.h"

// ================================================
// Внутрішній стан ФС
// ================================================
static unsigned char sector_buf[512] __attribute__((aligned(32)));

static unsigned int fat_lba            = 0;
static unsigned int root_lba           = 0;
static unsigned int data_lba           = 0;
static unsigned int sectors_per_cluster = 0;
static unsigned int root_entries        = 0;
static unsigned int bytes_per_sector    = 512;

// ================================================
// Утиліти
// ================================================
static void fat_print_int(unsigned int n) {
    char buf[12]; int i = 0;
    if (n == 0) { vga_putchar('0'); return; }
    while (n) { buf[i++] = '0' + (n % 10); n /= 10; }
    while (i--) vga_putchar(buf[i]);
}

static void fat_strcpy(char *dst, const char *src, int max) {
    int i = 0;
    while (i < max - 1 && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int fat_strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

// Перетворення імені у UPPERCASE
static char fat_upper(char c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    return c;
}

// ================================================
// Ініціалізація
// ================================================
int fat16_init(void) {
    if (!usb_ehci_read_sector(0, sector_buf)) {
        vga_print("[FAT16] Помилка читання LBA 0\n");
        return 0;
    }
    if (sector_buf[510] != 0x55 || sector_buf[511] != 0xAA) {
        vga_print("[FAT16] Немає сигнатури 0x55AA\n");
        return 0;
    }

    fat16_bpb_t *bpb = (fat16_bpb_t *)sector_buf;
    bytes_per_sector    = bpb->bytes_per_sector;
    sectors_per_cluster = bpb->sectors_per_cluster;
    root_entries        = bpb->root_entry_count;

    fat_lba  = bpb->reserved_sectors;
    root_lba = fat_lba + (bpb->fat_count * bpb->sectors_per_fat);
    unsigned int root_sectors = (bpb->root_entry_count * 32) / bytes_per_sector;
    data_lba = root_lba + root_sectors;

    vga_setcolor(VGA_LGREEN, VGA_BLACK);
    vga_print("[FAT16] Змонтовано. Data LBA=");
    fat_print_int(data_lba);
    vga_print(", ClusterSz=");
    fat_print_int(sectors_per_cluster * bytes_per_sector);
    vga_print(" bytes\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);
    return 1;
}

// ================================================
// Порівняння FAT 8.3 імені
// ================================================
static int match_fat_name(const fat16_entry_t *entry, const char *search_name) {
    char upper_name[11];
    int i = 0, p = 0;

    while (search_name[p] && search_name[p] != '.' && i < 8) {
        upper_name[i++] = fat_upper(search_name[p++]);
    }
    while (i < 8) upper_name[i++] = ' ';

    if (search_name[p] == '.') p++;

    while (search_name[p] && i < 11) {
        upper_name[i++] = fat_upper(search_name[p++]);
    }
    while (i < 11) upper_name[i++] = ' ';

    for (int j = 0; j < 8; j++) if (entry->filename[j] != upper_name[j]) return 0;
    for (int j = 0; j < 3; j++) if (entry->ext[j]      != upper_name[8+j]) return 0;
    return 1;
}

// ================================================
// Внутрішній пошук файлу в root directory
// Повертає перший кластер і розмір через out-параметри
// ================================================
static int fat16_find_file(const char *filename,
                           unsigned int *out_cluster,
                           unsigned int *out_size) {
    unsigned int root_sectors = (root_entries * 32) / bytes_per_sector;

    for (unsigned int s = 0; s < root_sectors; s++) {
        if (!usb_ehci_read_sector(root_lba + s, sector_buf)) return 0;

        fat16_entry_t *entry = (fat16_entry_t *)sector_buf;
        int per_sector = bytes_per_sector / 32;

        for (int i = 0; i < per_sector; i++) {
            if (entry[i].filename[0] == 0x00) return 0; // кінець директорії
            if ((unsigned char)entry[i].filename[0] == 0xE5) continue; // видалений
            if (entry[i].attributes & 0x10) continue;  // папка
            if (entry[i].attributes == 0x0F) continue; // LFN

            if (match_fat_name(&entry[i], filename)) {
                *out_cluster = entry[i].starting_cluster;
                *out_size    = entry[i].file_size;
                return 1;
            }
        }
    }
    return 0;
}

// ================================================
// Завантаження файлу в буфер (для VGS виконання)
// ================================================
int fat16_load_file(const char *filename, unsigned char *dest_buffer) {
    unsigned int cluster = 0, size = 0;
    if (!fat16_find_file(filename, &cluster, &size)) return 0;

    unsigned int sectors_to_read = (size + bytes_per_sector - 1) / bytes_per_sector;
    unsigned int lba = data_lba + (cluster - 2) * sectors_per_cluster;

    for (unsigned int s = 0; s < sectors_to_read; s++) {
        if (!usb_ehci_read_sector(lba + s, dest_buffer + s * bytes_per_sector))
            return 0;
    }
    return (int)size;
}

// ================================================
// Виведення вмісту файлу (команда TYPE)
// ================================================
void fat16_read_file(const VGatePath *path) {
    unsigned int cluster = 0, size = 0;
    if (!fat16_find_file(path->filename, &cluster, &size)) {
        vga_print("\nФайл не знайдено: ");
        vga_print(path->filename);
        vga_putchar('\n');
        return;
    }

    unsigned int lba = data_lba + (cluster - 2) * sectors_per_cluster;
    unsigned char file_data[512] __attribute__((aligned(32)));

    vga_print("\n--- ");
    vga_print(path->filename);
    vga_print(" ---\n");

    unsigned int remaining = size;
    unsigned int sector = 0;
    while (remaining > 0) {
        if (!usb_ehci_read_sector(lba + sector, file_data)) break;
        unsigned int to_print = remaining < bytes_per_sector ? remaining : bytes_per_sector;
        for (unsigned int j = 0; j < to_print; j++) {
            // Пропускаємо \r, виводимо решту
            if (file_data[j] != '\r') vga_putchar(file_data[j]);
        }
        remaining -= to_print;
        sector++;
    }
    vga_print("\n---\n");
}

// ================================================
// DIR / LS — DOS-стиль
// ================================================
void fat16_list_dir(const VGatePath *path) {
    (void)path;

    if (!usb_ehci_read_sector(root_lba, sector_buf)) {
        vga_print("\nПомилка читання директорії.\n");
        return;
    }

    fat16_entry_t *entry = (fat16_entry_t *)sector_buf;
    vga_print("\n Volume in drive C is V-GATE OS\n");
    vga_print(" Directory of C:\\\n\n");

    unsigned int file_count = 0, dir_count = 0, total_size = 0;

    for (int i = 0; i < 16; i++) {
        if (entry[i].filename[0] == 0x00) break;
        if ((unsigned char)entry[i].filename[0] == 0xE5) continue;
        if (entry[i].attributes == 0x0F) continue;

        for (int c = 0; c < 8; c++) vga_putchar(entry[i].filename[c]);
        vga_putchar('.');
        for (int c = 0; c < 3; c++) vga_putchar(entry[i].ext[c]);

        if (entry[i].attributes & 0x10) {
            vga_print("  <DIR>\n");
            dir_count++;
        } else {
            vga_print("  ");
            fat_print_int(entry[i].file_size);
            vga_print(" bytes\n");
            file_count++;
            total_size += entry[i].file_size;
        }
    }

    vga_print("\n  ");
    fat_print_int(file_count);
    vga_print(" file(s)  ");
    fat_print_int(total_size);
    vga_print(" bytes\n  ");
    fat_print_int(dir_count);
    vga_print(" dir(s)\n");
}

void fat16_list_directory(void) {
    VGatePath dummy;
    dummy.filename[0] = '\0';
    fat16_list_dir(&dummy);
}

// ================================================
// PATH.CFG парсер
// Формат рядка: COMMAND=FILENAME.VGS
// Рядки з # — коментарі, порожні рядки ігноруються
// ================================================
int fat16_load_path_registry(path_registry_t *out_registry) {
    out_registry->count = 0;

    unsigned int cluster = 0, size = 0;
    if (!fat16_find_file("PATH.CFG", &cluster, &size)) {
        vga_print("[PATH] PATH.CFG не знайдено. Зовнішні програми недоступні.\n");
        return 0;
    }

    // Читаємо перший сектор PATH.CFG (до 512 байт — вистачить для 32 записів)
    unsigned char buf[512] __attribute__((aligned(32)));
    unsigned int lba = data_lba + (cluster - 2) * sectors_per_cluster;
    if (!usb_ehci_read_sector(lba, buf)) return 0;

    // Обмежуємо розмір
    if (size > 512) size = 512;

    // Парсимо рядок за рядком
    int pos = 0;
    while (pos < (int)size && out_registry->count < PATH_MAX_ENTRIES) {
        // Пропускаємо пробіли та переводи рядка
        while (pos < (int)size && (buf[pos] == '\r' || buf[pos] == '\n' || buf[pos] == ' '))
            pos++;
        if (pos >= (int)size) break;

        // Коментар — пропускаємо рядок
        if (buf[pos] == '#') {
            while (pos < (int)size && buf[pos] != '\n') pos++;
            continue;
        }

        // Читаємо ім'я команди до '='
        char cmd[PATH_NAME_LEN];
        int ci = 0;
        while (pos < (int)size && buf[pos] != '=' && buf[pos] != '\r' && buf[pos] != '\n') {
            if (ci < PATH_NAME_LEN - 1)
                cmd[ci++] = fat_upper(buf[pos]);
            pos++;
        }
        cmd[ci] = '\0';

        if (buf[pos] != '=') continue; // рядок без '=' — пропускаємо
        pos++; // пропускаємо '='

        // Читаємо ім'я файлу до кінця рядка
        char file[PATH_FILE_LEN];
        int fi = 0;
        while (pos < (int)size && buf[pos] != '\r' && buf[pos] != '\n') {
            if (fi < PATH_FILE_LEN - 1)
                file[fi++] = fat_upper(buf[pos]);
            pos++;
        }
        file[fi] = '\0';

        // Зберігаємо запис якщо обидва поля непорожні
        if (ci > 0 && fi > 0) {
            path_entry_t *e = &out_registry->entries[out_registry->count];
            fat_strcpy(e->command,  cmd,  PATH_NAME_LEN);
            fat_strcpy(e->filename, file, PATH_FILE_LEN);
            out_registry->count++;
        }
    }

    vga_setcolor(VGA_LCYAN, VGA_BLACK);
    vga_print("[PATH] Завантажено ");
    fat_print_int(out_registry->count);
    vga_print(" запис(ів) з PATH.CFG\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);
    return out_registry->count;
}

// Пошук файлу за іменем команди
const char* fat16_path_lookup(const path_registry_t *reg, const char *command) {
    // Переводимо команду в uppercase для порівняння
    char upper_cmd[PATH_NAME_LEN];
    int i = 0;
    while (command[i] && i < PATH_NAME_LEN - 1) {
        upper_cmd[i] = fat_upper(command[i]);
        i++;
    }
    upper_cmd[i] = '\0';

    for (int j = 0; j < reg->count; j++) {
        if (fat_strcmp(reg->entries[j].command, upper_cmd) == 0)
            return reg->entries[j].filename;
    }
    return 0; // не знайдено
}

// ================================================
// Заглушки запису (наступна версія)
// ================================================
void fat16_make_directory(const VGatePath *path) {
    (void)path;
    vga_print("[FAT16] mkdir: запис не реалізовано (TODO)\n");
}

void fat16_remove_object(const VGatePath *path) {
    (void)path;
    vga_print("[FAT16] rmdir: запис не реалізовано (TODO)\n");
}