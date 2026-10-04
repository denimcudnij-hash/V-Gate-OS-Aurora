#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "keyboard.h"
#include "pci.h"      // <-- ДОДАЛИ ІНКЛУД ДЛЯ СКАНУВАННЯ PCI
#include "usb_ehci.h" 
#include "shell.h"
#include "fat16.h"  

void kernel_main(void)
{
    // 1. Базова ініціалізація виводу та таблиць процесора
    vga_init();
    vga_clear(); // Очищаємо екран для чистого виводу діагностики

    vga_setcolor(VGA_LGREEN, VGA_BLACK);
    vga_print("V-Gate OS Genesis\n");
    vga_print("------------------\n");
    vga_setcolor(VGA_WHITE, VGA_BLACK);

    // ВАРТО ВИКЛИКАТИ ДІАГНОСТИКУ ТУТ, ДО СТАРТУ ОСНОВНИХ ДРАЙВЕРІВ
    pci_scan_usb(); 

    gdt_init();
    vga_print("GDT initialized.\n");

    idt_init();
    vga_print("IDT initialized.\n");

    // 2. Ініціалізація введення (клавіатура)
    keyboard_init();

    // 3. Сканування шини PCI для пошуку USB 2.0 контролера
    pci_usb_t ehci_controller;
    if (pci_find_ehci(&ehci_controller)) {
        vga_setcolor(VGA_LCYAN, VGA_BLACK);
        vga_print("[KERNEL] USB EHCI знайдено! Адреса BAR0: ");
        vga_print_hex(ehci_controller.bar0);
        vga_print("\n");
        vga_setcolor(VGA_WHITE, VGA_BLACK);

        // 4. Запуск драйвера ініціалізації контролера
        vga_print("[KERNEL] Запуск usb_ehci_init...\n");
        if (usb_ehci_init(&ehci_controller)) {
            vga_setcolor(VGA_LGREEN, VGA_BLACK);
            vga_print("[KERNEL] Драйвер EHCI успішно підключено до заліза.\n");
            vga_setcolor(VGA_WHITE, VGA_BLACK);

            // АВТОМАТИЧНИЙ СТАРТ ФАЙЛОВОЇ СИСТЕМИ ПІСЛЯ EHCI
            vga_print("[KERNEL] Ініціалізація FAT16 файлової системи...\n");
            if (fat16_init()) {
                vga_setcolor(VGA_LGREEN, VGA_BLACK);
                vga_print("[KERNEL] FAT16 успішно змонтовано!\n");
                vga_setcolor(VGA_WHITE, VGA_BLACK);

                // === ДОДАНО: зв'язуємо покажчики з реальними функціями ФС ===
                fat16_load_file_ptr = fat16_load_file;
                fat16_list_directory_ptr = fat16_list_directory;

            } else {
                vga_setcolor(VGA_LRED, VGA_BLACK);
                vga_print("[KERNEL] Помилка монтування FAT16.\n");
                vga_setcolor(VGA_WHITE, VGA_BLACK);
            }
        } else {
            vga_setcolor(VGA_LRED, VGA_BLACK);
            vga_print("[KERNEL] Помилка ініціалізації EHCI.\n");
            vga_setcolor(VGA_WHITE, VGA_BLACK);
        }
    } else {
        vga_setcolor(VGA_LRED, VGA_BLACK);
        vga_print("[KERNEL] USB EHCI контролер не знайдено на PCI шині.\n");
        vga_setcolor(VGA_WHITE, VGA_BLACK);
    }

    // 5. Передача керування в командну оболонку ОС
    vga_print("[KERNEL] Запуск оболонки Shell...\n");
    shell_run();

    // Якщо оболонка завершить роботу, зупиняємо процесор
    while (1) {
        __asm__ volatile("hlt");
    }
}