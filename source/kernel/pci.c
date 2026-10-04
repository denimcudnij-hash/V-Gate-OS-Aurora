#include "pci.h"
#include "vga.h"

// Читання 32-бітного значення з конфігурації PCI (вона має залишатись static)
static unsigned int pci_read_config(unsigned char bus, unsigned char slot, unsigned char func, unsigned char offset)
{
    unsigned int address = (unsigned int)((bus << 16) | (slot << 11) | (func << 8) | (offset & 0xFC) | ((unsigned int)0x80000000));
    
    // Записуємо адресу в порт керування
    __asm__ volatile ("outl %0, %1" : : "a"(address), "Nd"((unsigned short)PCI_CONFIG_ADDRESS));
    
    // Читаємо дані з порту даних
    unsigned int val;
    __asm__ volatile ("inl %1, %0" : "=a"(val) : "Nd"((unsigned short)PCI_CONFIG_DATA));
    
    return val;
}

int pci_find_ehci(pci_usb_t *usb_out)
{
    vga_print("\n[PCI] Сканування шини для пошуку USB 2.0 (EHCI)...\n");

    for (int bus = 0; bus < 256; bus++) {
        for (int slot = 0; slot < 32; slot++) {
            for (int func = 0; func < 8; func++) {
                
                unsigned int reg0 = pci_read_config(bus, slot, func, 0x00);
                unsigned short vendor = reg0 & 0xFFFF;
                if (vendor == 0xFFFF) continue; // Пристрою немає

                // Читаємо клас, підклас і ProgIF (зсув 0x08)
                unsigned int reg8 = pci_read_config(bus, slot, func, 0x08);
                unsigned char class_code = (reg8 >> 24) & 0xFF;
                unsigned char subclass   = (reg8 >> 16) & 0xFF;
                unsigned char prog_if    = (reg8 >> 8)  & 0xFF;

                // Перевіряємо, чи це USB EHCI (Class=0x0C, Subclass=0x03, ProgIF=0x20)
                if (class_code == 0x0C && subclass == 0x03 && prog_if == 0x20) {
                    usb_out->bus = bus;
                    usb_out->slot = slot;
                    usb_out->func = func;
                    usb_out->vendor_id = vendor;
                    usb_out->device_id = (reg0 >> 16) & 0xFFFF;
                    
                    // Читаємо BAR0 (базова адреса регістрів у пам'яті)
                    usb_out->bar0 = pci_read_config(bus, slot, func, 0x10);
                    return 1; // Знайшли!
                }
            }
        }
    }
    return 0; // Не знайшли
}

// ГЛОБАЛЬНА ФУНКЦІЯ (БЕЗ static!)
void pci_scan_usb(void)
{
    vga_print("\n[PCI] Сканування шини для пошуку всіх USB-контролерів:\n");

    for (int bus = 0; bus < 256; bus++) {
        for (int slot = 0; slot < 32; slot++) {
            for (int func = 0; func < 8; func++) {
                
                unsigned int reg0 = pci_read_config(bus, slot, func, 0x00);
                unsigned short vendor = reg0 & 0xFFFF;
                if (vendor == 0xFFFF) continue; 

                unsigned int reg8 = pci_read_config(bus, slot, func, 0x08);
                unsigned char class_code = (reg8 >> 24) & 0xFF;
                unsigned char subclass   = (reg8 >> 16) & 0xFF;
                unsigned char prog_if    = (reg8 >> 8)  & 0xFF;

                // Перевіряємо клас USB-контролерів (Class=0x0C, Subclass=0x03)
                if (class_code == 0x0C && subclass == 0x03) {
                    unsigned int bar0 = pci_read_config(bus, slot, func, 0x10);
                    
                    vga_print(" -> Bus ");
                    vga_print_hex(bus);
                    vga_print(" Dev ");
                    vga_print_hex(slot);
                    vga_print(" Func ");
                    vga_print_hex(func);
                    
                    if (prog_if == USB_PROGIF_UHCI) {
                        vga_print(" [UHCI (Intel)] BAR0=");
                    } else if (prog_if == USB_PROGIF_OHCI) {
                        vga_print(" [OHCI (AMD)] BAR0=");
                    } else if (prog_if == USB_PROGIF_EHCI) {
                        vga_print(" [EHCI (USB 2.0)] BAR0=");
                    } else if (prog_if == USB_PROGIF_XHCI) {
                        vga_print(" [XHCI (USB 3.0)] BAR0=");
                    } else {
                        vga_print(" [Unknown USB] BAR0=");
                    }
                    
                    vga_print_hex(bar0);
                    vga_print("\n");
                }
            }
        }
    }
}