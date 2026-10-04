#include "shell.h"
#include "vga.h"
#include "keyboard.h"
#include "path.h"
#include "fat16.h"
#include "vgs.h"
#include "usb_ehci.h"

#define MAX_CMD            256
#define MAX_ARGS           16
#define USER_PROG_LOAD_ADDR 0x500000

static char cmd_buf[MAX_CMD];
static int  cmd_len    = 0;
static int  sudo_active = 0;

static char *args[MAX_ARGS];
static int   argc;

static char current_path[128] = "C:\\";

// PATH реєстр — завантажується один раз при старті shell
static path_registry_t g_path_registry;
static int             g_path_loaded = 0;

/* ---- утиліти рядків ---- */

static int strcmp_s(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return *a - *b;
}
static void strcpy_s(char *d, const char *s) { while ((*d++ = *s++)); }
static void strcat_s(char *d, const char *s) { while (*d) d++; while ((*d++ = *s++)); }

static void print_int(unsigned int n) {
    char buf[12]; int i = 0;
    if (n == 0) { vga_putchar('0'); return; }
    while (n) { buf[i++] = '0' + (n % 10); n /= 10; }
    while (i--) vga_putchar(buf[i]);
}

static unsigned int get_ticks(void) {
    unsigned int lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return lo;
}
static void outb(unsigned short port, unsigned char val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}
static unsigned char inb(unsigned short port) {
    unsigned char val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

/* ---- парсер аргументів ---- */

static void parse_args(char *buf) {
    argc = 0;
    char *p = buf;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        args[argc++] = p;
        if (argc >= MAX_ARGS) break;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = 0;
    }
}

/* ---- VGS завантажувач ---- */

static void fill_syscall_table(vgs_syscalls_t *sc) {
    sc->vga_print      = vga_print;
    sc->vga_putchar    = vga_putchar;
    sc->vga_clear      = vga_clear;
    sc->vga_setcolor   = (void (*)(unsigned char, unsigned char))(unsigned int)vga_setcolor;
    sc->vga_print_hex  = vga_print_hex;
    sc->keyboard_getchar    = keyboard_getchar;
    sc->fs_load_file        = fat16_load_file;
    sc->fs_list_files       = fat16_list_directory;
    sc->fs_read_text        = 0; // TODO: обгортка без VGatePath
    sc->disk_read_sector    = usb_ehci_read_sector;
    sc->disk_write_sector   = usb_ehci_write_sector;
    for (int i = 0; i < 8; i++) sc->reserved[i] = 0;
}

// Завантажити і запустити .VGS за точним ім'ям файлу
static int run_vgs_file(const char *filename) {
    unsigned char *load_zone = (unsigned char *)USER_PROG_LOAD_ADDR;

    int file_size = fat16_load_file(filename, load_zone);
    if (file_size <= 0) return 0;

    vgs_header_t *header = (vgs_header_t *)load_zone;
    if (header->magic[0] != 'V' || header->magic[1] != 'G' ||
        header->magic[2] != 'S' || header->magic[3] != '1') {
        vga_setcolor(VGA_LRED, VGA_BLACK);
        vga_print("\n[VGS] Невірний формат: ");
        vga_print(filename);
        vga_putchar('\n');
        vga_setcolor(VGA_WHITE, VGA_BLACK);
        return 1; // файл знайдено але пошкоджений — не шукати далі
    }

    // Виводимо ім'я програми з заголовка якщо є
    if (header->name[0]) {
        vga_setcolor(VGA_LCYAN, VGA_BLACK);
        vga_print("\n[VGS] Запуск: ");
        vga_print(header->name);
        if (header->version[0]) {
            vga_print(" v");
            vga_print(header->version);
        }
        vga_putchar('\n');
        vga_setcolor(VGA_WHITE, VGA_BLACK);
    }

    vgs_syscalls_t syscalls;
    fill_syscall_table(&syscalls);

    unsigned int entry_address = USER_PROG_LOAD_ADDR + header->entry_point;
    void (*vgs_main)(vgs_syscalls_t *) = (void (*)(vgs_syscalls_t *))entry_address;
    vgs_main(&syscalls);
    return 1;
}

// Спроба запустити команду як зовнішню програму:
// 1. Шукаємо в PATH реєстрі (PATH.CFG)
// 2. Якщо не знайдено — пробуємо CMD.VGS у корені
static int try_run_external(const char *cmd_name) {
    // --- Крок 1: PATH реєстр ---
    if (g_path_loaded) {
        const char *mapped_file = fat16_path_lookup(&g_path_registry, cmd_name);
        if (mapped_file) {
            vga_setcolor(VGA_LGRAY, VGA_BLACK);
            vga_print("[PATH] ");
            vga_print(cmd_name);
            vga_print(" -> ");
            vga_print(mapped_file);
            vga_putchar('\n');
            vga_setcolor(VGA_WHITE, VGA_BLACK);
            return run_vgs_file(mapped_file);
        }
    }

    // --- Крок 2: пряме ім'я CMD.VGS у корені флешки ---
    char filename[32];
    strcpy_s(filename, cmd_name);
    // Переводимо в uppercase
    for (int i = 0; filename[i]; i++)
        if (filename[i] >= 'a' && filename[i] <= 'z') filename[i] -= 32;
    strcat_s(filename, ".VGS");

    return run_vgs_file(filename);
}

/* ---- команди ---- */

static void do_path(void) {
    vga_print("\n[PATH] Реєстр програм:\n");
    if (!g_path_loaded || g_path_registry.count == 0) {
        vga_print("  (порожній або не завантажено)\n");
        return;
    }
    for (int i = 0; i < g_path_registry.count; i++) {
        vga_print("  ");
        vga_print(g_path_registry.entries[i].command);
        vga_print(" = ");
        vga_print(g_path_registry.entries[i].filename);
        vga_putchar('\n');
    }
}

static void do_dir(const char *path_arg) {
    VGatePath parsed_path;
    const char *target = (path_arg && path_arg[0]) ? path_arg : current_path;
    parse_vgate_path(target, &parsed_path);
    fat16_list_dir(&parsed_path);
}

static void do_cd(const char *path_arg) {
    if (!path_arg || !path_arg[0]) {
        vga_print("\n"); vga_print(current_path); vga_putchar('\n');
        return;
    }
    strcpy_s(current_path, path_arg);
    vga_print("\ncd: "); vga_print(current_path); vga_putchar('\n');
}

static void do_type(const char *path_arg) {
    if (!path_arg || !path_arg[0]) {
        vga_print("\nПомилка: вкажіть ім'я файлу\n"); return;
    }
    VGatePath parsed_path;
    parse_vgate_path(path_arg, &parsed_path);
    fat16_read_file(&parsed_path);
}

static void do_mkdir(const char *path_arg) {
    if (!path_arg || !path_arg[0]) {
        vga_print("\nПомилка: вкажіть ім'я папки\n"); return;
    }
    VGatePath p; parse_vgate_path(path_arg, &p);
    fat16_make_directory(&p);
}

static void do_rmdir(const char *path_arg) {
    if (!path_arg || !path_arg[0]) {
        vga_print("\nПомилка: вкажіть ім'я\n"); return;
    }
    VGatePath p; parse_vgate_path(path_arg, &p);
    fat16_remove_object(&p);
}

static void do_cpuid(void) {
    unsigned int eax, ebx, ecx, edx;
    char vendor[13];
    __asm__ volatile ("cpuid"
        : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0));
    *(unsigned int*)(vendor)     = ebx;
    *(unsigned int*)(vendor + 4) = edx;
    *(unsigned int*)(vendor + 8) = ecx;
    vendor[12] = 0;
    vga_print("\nCPU: "); vga_print(vendor);
    __asm__ volatile ("cpuid" : "=a"(eax) : "a"(1) : "ebx","ecx","edx");
    vga_print("  Family:"); print_int((eax>>8)&0xF);
    vga_print(" Model:"); print_int((eax>>4)&0xF);
    vga_putchar('\n');
}

static void do_meminfo(void) {
    unsigned short mem_kb;
    __asm__ volatile ("movw 0x413, %0" : "=r"(mem_kb));
    vga_print("\nBase memory: "); print_int(mem_kb); vga_print(" KB\n");
    vga_print("Kernel:   0x100000\n");
    vga_print("App zone: 0x500000\n");
}

static void do_dump(const char *addr_str) {
    unsigned int addr = 0;
    const char *p = addr_str;
    if (p[0]=='0' && p[1]=='x') p += 2;
    while (*p) {
        addr <<= 4;
        if (*p>='0'&&*p<='9') addr+=*p-'0';
        else if (*p>='a'&&*p<='f') addr+=*p-'a'+10;
        else if (*p>='A'&&*p<='F') addr+=*p-'A'+10;
        p++;
    }
    vga_print("\nDump 0x"); vga_print(addr_str); vga_print(":\n");
    unsigned char *mem = (unsigned char*)addr;
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 16; col++) {
            unsigned char b = mem[row*16+col];
            vga_putchar("0123456789ABCDEF"[b>>4]);
            vga_putchar("0123456789ABCDEF"[b&0xF]);
            vga_putchar(' ');
        }
        vga_putchar('\n');
    }
}

static void do_reboot(void) {
    vga_print("\nRebooting...\n");
    while (inb(0x64) & 0x02);
    outb(0x64, 0xFE);
    while (1) {}
}

static void do_halt(void) {
    vga_print("\nSystem halted.\n");
    __asm__ volatile ("cli; hlt");
    while (1) {}
}

static void do_color(const char *fg_s, const char *bg_s) {
    static const char *colors[] = {
        "black","blue","green","cyan","red","magenta","brown","lgray",
        "dgray","lblue","lgreen","lcyan","lred","lmagenta","yellow","white"
    };
    int fg = 7, bg = 0;
    for (int i = 0; i < 16; i++) {
        if (strcmp_s(fg_s, colors[i])==0) fg=i;
        if (bg_s && strcmp_s(bg_s, colors[i])==0) bg=i;
    }
    vga_setcolor(fg, bg);
    vga_clear();
}

static void do_help(void) {
    vga_setcolor(VGA_YELLOW, VGA_BLACK);
    vga_print("\n=== V-Gate OS Commands ===\n\n");
    vga_setcolor(VGA_LGREEN, VGA_BLACK);
    vga_print("Базові:\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);
    vga_print("  help / ver / clear / echo / color / time / cpuid / meminfo\n");
    vga_setcolor(VGA_LBLUE, VGA_BLACK);
    vga_print("Файлова система:\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);
    vga_print("  dir / ls   - список файлів\n");
    vga_print("  cd [path]  - змінити директорію\n");
    vga_print("  type [file]- вивести файл\n");
    vga_print("  mkdir/rmdir- папки\n");
    vga_setcolor(VGA_LCYAN, VGA_BLACK);
    vga_print("Програми:\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);
    vga_print("  path       - показати PATH реєстр (з PATH.CFG)\n");
    vga_print("  [ім'я]     - запустити програму через PATH або NAME.VGS\n");
    vga_setcolor(VGA_LRED, VGA_BLACK);
    vga_print("Привілейовані (sudo):\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);
    vga_print("  sudo halt / sudo reboot / sudo dump [addr]\n");
}

/* ---- головний виконавець команд ---- */

static void exec_cmd(void) {
    parse_args(cmd_buf);
    if (argc == 0) return;

    char *cmd = args[0];

    if (strcmp_s(cmd, "sudo") == 0) {
        if (argc < 2) { vga_print("\nUsage: sudo [cmd]\n"); return; }
        sudo_active = 1;
        for (int i = 0; i < argc-1; i++) args[i] = args[i+1];
        argc--; cmd = args[0];
    }

    // --- Вбудовані команди ---
    if      (strcmp_s(cmd,"help")==0 || strcmp_s(cmd,"?")==0) do_help();
    else if (strcmp_s(cmd,"ver")==0 || strcmp_s(cmd,"version")==0) {
        vga_print("\nV-Gate OS Genesis v0.2\nArch: x86-32  FS: FAT16\nBuild: " __DATE__ "\n");
    }
    else if (strcmp_s(cmd,"clear")==0 || strcmp_s(cmd,"cls")==0) vga_clear();
    else if (strcmp_s(cmd,"echo")==0) {
        vga_putchar('\n');
        for (int i=1; i<argc; i++) { vga_print(args[i]); if(i<argc-1) vga_putchar(' '); }
        vga_putchar('\n');
    }
    else if (strcmp_s(cmd,"dir")==0 || strcmp_s(cmd,"ls")==0)
        do_dir(argc>1 ? args[1] : "");
    else if (strcmp_s(cmd,"cd")==0)     do_cd(argc>1 ? args[1] : "");
    else if (strcmp_s(cmd,"type")==0)   do_type(argc>1 ? args[1] : "");
    else if (strcmp_s(cmd,"mkdir")==0)  do_mkdir(argc>1 ? args[1] : "");
    else if (strcmp_s(cmd,"rmdir")==0)  do_rmdir(argc>1 ? args[1] : "");
    else if (strcmp_s(cmd,"path")==0)   do_path();
    else if (strcmp_s(cmd,"color")==0) {
        if (argc>=2) do_color(args[1], argc>=3 ? args[2] : "black");
        else vga_print("\nUsage: color [fg] [bg]\n");
    }
    else if (strcmp_s(cmd,"time")==0) {
        vga_print("\nCPU ticks: "); print_int(get_ticks()); vga_putchar('\n');
    }
    else if (strcmp_s(cmd,"cpuid")==0)   do_cpuid();
    else if (strcmp_s(cmd,"meminfo")==0) do_meminfo();
    else if (strcmp_s(cmd,"halt")==0) {
        if (!sudo_active) vga_print("\nPermission denied. Use: sudo halt\n");
        else do_halt();
    }
    else if (strcmp_s(cmd,"reboot")==0) {
        if (!sudo_active) vga_print("\nPermission denied. Use: sudo reboot\n");
        else do_reboot();
    }
    else if (strcmp_s(cmd,"dump")==0) {
        if (!sudo_active) vga_print("\nPermission denied. Use: sudo dump [addr]\n");
        else if (argc<2) vga_print("\nUsage: sudo dump 0xADDR\n");
        else do_dump(args[1]);
    }
    else {
        // --- Зовнішня програма через PATH або NAME.VGS ---
        if (!try_run_external(cmd)) {
            vga_print("\nНевідома команда: ");
            vga_print(cmd);
            vga_print("\nType 'help' або 'path'\n");
        }
    }

    sudo_active = 0;
}

static void print_prompt(void) {
    vga_setcolor(VGA_LGREEN, VGA_BLACK);
    vga_putchar('\n');
    vga_print(current_path);
    vga_putchar('>');
    vga_setcolor(VGA_WHITE, VGA_BLACK);
}

void shell_run(void) {
    // Завантажуємо PATH реєстр один раз при старті
    vga_print("[SHELL] Завантаження PATH реєстру...\n");
    g_path_loaded = fat16_load_path_registry(&g_path_registry);

    vga_print("Type 'help' for commands. Type 'path' to see installed programs.\n");
    print_prompt();
    cmd_len = 0;

    while (1) {
        char c = keyboard_getchar();
        if (!c) continue;

        if (c == '\n') {
            cmd_buf[cmd_len] = 0;
            exec_cmd();
            cmd_len = 0;
            print_prompt();
        } else if (c == '\b') {
            if (cmd_len > 0) {
                cmd_len--;
                vga_putchar('\b'); vga_putchar(' '); vga_putchar('\b');
            }
        } else if (cmd_len < MAX_CMD - 1) {
            cmd_buf[cmd_len++] = c;
            vga_putchar(c);
        }
    }
}