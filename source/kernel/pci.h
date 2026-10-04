#ifndef PCI_H
#define PCI_H

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

// Протоколи USB-контролерів (ProgIF)
#define USB_PROGIF_UHCI    0x00
#define USB_PROGIF_OHCI    0x10
#define USB_PROGIF_EHCI    0x20
#define USB_PROGIF_XHCI    0x30

typedef struct {
    unsigned char bus;
    unsigned char slot;
    unsigned char func;
    unsigned char prog_if; 
    unsigned short vendor_id;
    unsigned short device_id;
    unsigned int bar0; 
} pci_usb_t;

int pci_find_ehci(pci_usb_t *usb_out);

// ГАРАНТОВАНО додаємо оголошення функції для інших файлів ядра
void pci_scan_usb(void); 

#endif