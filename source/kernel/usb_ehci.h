#ifndef USB_EHCI_H
#define USB_EHCI_H
 
// Підключаємо pci.h, щоб usb_ehci.h знав структуру pci_usb_t ОДИН раз для всього ядра
#include "pci.h"
 
// --- Бітові маски для портів PORTSC ---
#define EHCI_PORTSC_CONNECTION (1 << 0)   // Пристрій підключено
#define EHCI_PORTSC_ENABLE     (1 << 2)   // Порт активовано (High-Speed)
#define EHCI_PORTSC_RESET      (1 << 8)   // Сигнал Reset (PR)
#define EHCI_PORTSC_OWNER      (1 << 13)  // Власник порту (1 = віддати companion HC)
 
// --- Прапорці для токенів DMA (qTD) ---
#define QTD_STATUS_ACTIVE   (1 << 7)
#define QTD_PID_OUT         0
#define QTD_PID_IN          1
#define QTD_PID_SETUP       2
 
// --- Регістри можливостей контролера (Capability Registers) ---
typedef struct {
    volatile unsigned char  caplength;    // Зсув до операційних регістрів
    volatile unsigned char  reserved;
    volatile unsigned short hciversion;   // Версія контролера (наприклад, 0x0100)
    volatile unsigned int   hcsparams;    // Параметри структур (кількість портів тощо)
    volatile unsigned int   hccparams;    // Параметри спроможностей
} __attribute__((packed)) ehci_cap_regs_t;
 
// --- Операційні регістри контролера (Operational Registers) ---
typedef struct {
    volatile unsigned int usbcmd;           // Команди USB (Запуск/Зупинка/Async)
    volatile unsigned int usbsts;           // Статус USB (Переривання, Помилки)
    volatile unsigned int usbintr;          // Дозвіл переривань
    volatile unsigned int frindex;          // Індекс фрейму
    volatile unsigned int ctrldssegment;    // Сегмент адреси (для 64-біт)
    volatile unsigned int periodiclistbase; // База періодичного розкладу
    volatile unsigned int asynclistaddr;    // АДРЕСА АСИНХРОННОЇ ЧЕРГИ (Для QH)
    volatile unsigned int reserved[9];
    volatile unsigned int configflag;       // Прапорець маршрутизації (1 = EHCI, 0 = companion)
    volatile unsigned int portsc[];         // Масив регістрів керування портами
} __attribute__((packed)) ehci_op_regs_t;
 
 
// ========================================================
// СТРУКТУРИ ДЛЯ DMA ПЕРЕДАЧІ ДАНИХ (32-байтне вирівнювання)
// ========================================================
 
// Дескриптор Передачі (qTD)
typedef struct ehci_qtd {
    volatile unsigned int next_qtd;      // Вказівник на наступний qTD (або 1, якщо кінець)
    volatile unsigned int alt_next_qtd;  // Альтернативний шлях у разі помилки (зазвичай 1)
    volatile unsigned int token;         // Налаштування: розмір, PID (IN/OUT), статус Active
    volatile unsigned int buffer[5];     // 5 покажчиків на фізичні сторінки пам'яті даних
} __attribute__((packed, aligned(32))) ehci_qtd_t;
 
// Голова Черги (QH)
typedef struct ehci_qh {
    volatile unsigned int horizontal_link;  // Наступний QH у циклічному списку
    volatile unsigned int endpoint_chars;   // Характеристики пристрою
    volatile unsigned int endpoint_caps;    // Можливості
    volatile unsigned int current_qtd;      // Поточний qTD
 
    // Padding до 32 байт перед overlay
    volatile unsigned int reserved[4];
 
    // Область оверлею (зміщена рівно на 32-й байт)
    ehci_qtd_t overlay;
} __attribute__((packed, aligned(32))) ehci_qh_t;
 
 
// ========================================================
// ГЛОБАЛЬНІ ЗМІННІ (доступні з інших модулів)
// ========================================================
 
// Номер порту де знаходиться USB флешка (Mass Storage Device).
// Встановлюється під час usb_ehci_init. 0xFF = флешка не знайдена.
extern unsigned int global_msd_port;
 
 
// --- Прототипи функцій драйвера ---
int usb_ehci_init(pci_usb_t *usb);
int usb_ehci_read_sector(unsigned int lba, void *buffer);
int usb_ehci_write_sector(unsigned int lba, const void *buffer);
 
#endif // USB_EHCI_H
 