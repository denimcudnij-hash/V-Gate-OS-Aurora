#ifndef VGS_H
#define VGS_H

// ================================================
// Заголовок виконуваного файлу .VGS
// Розміщується на початку кожного .VGS файлу
// ================================================
typedef struct {
    char         magic[4];      // Сигнатура: 'V','G','S','1'
    unsigned int entry_point;   // Зміщення точки входу від початку файлу
    unsigned int code_size;     // Розмір секції коду
    unsigned int data_size;     // Розмір секції даних
    unsigned int flags;         // Прапорці (зараз 0)
    char         name[16];      // Ім'я програми (для відображення)
    char         version[8];    // Версія у вигляді рядка, напр. "1.0"
} __attribute__((packed)) vgs_header_t;

// ================================================
// Таблиця системних викликів ядра
// Передається програмі як єдиний аргумент main()
// Програма НЕ звертається до ядра напряму —
// тільки через цю таблицю
// ================================================
typedef struct {
    // --- Відео ---
    void (*vga_print)(const char *str);
    void (*vga_putchar)(char c);
    void (*vga_clear)(void);
    void (*vga_setcolor)(unsigned char fg, unsigned char bg);
    void (*vga_print_hex)(unsigned int n);

    // --- Клавіатура ---
    char (*keyboard_getchar)(void);

    // --- Файлова система ---
    // Завантажити файл у буфер. Повертає розмір або 0.
    int  (*fs_load_file)(const char *filename, unsigned char *buffer);
    // Вивести список файлів на екран
    void (*fs_list_files)(void);
    // Вивести вміст файлу на екран
    void (*fs_read_text)(const char *filename);

    // --- Низькорівневий доступ до диску (для системних утиліт) ---
    int  (*disk_read_sector)(unsigned int lba, void *buffer);
    int  (*disk_write_sector)(unsigned int lba, const void *buffer);

    // --- Зарезервовано для майбутніх версій ---
    void *reserved[8];
} __attribute__((packed)) vgs_syscalls_t;

// ================================================
// Кольори VGA (дублюємо тут щоб програми не
// залежали від vga.h ядра)
// ================================================
#define VGS_BLACK    0
#define VGS_BLUE     1
#define VGS_GREEN    2
#define VGS_CYAN     3
#define VGS_RED      4
#define VGS_MAGENTA  5
#define VGS_BROWN    6
#define VGS_LGRAY    7
#define VGS_DGRAY    8
#define VGS_LBLUE    9
#define VGS_LGREEN   10
#define VGS_LCYAN    11
#define VGS_LRED     12
#define VGS_LMAG     13
#define VGS_YELLOW   14
#define VGS_WHITE    15

#endif