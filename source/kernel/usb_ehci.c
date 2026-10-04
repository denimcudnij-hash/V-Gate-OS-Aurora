#include "usb_ehci.h"
#include "vga.h"
 
// Глобальний покажчик на операційні регістри
static ehci_op_regs_t *global_op_regs = 0;
 
// Порт на якому знайдено Mass Storage Device (флешку). 0xFF = не знайдено.
unsigned int global_msd_port = 0xFF;
 
// Надійна затримка, яку компілятор з -O2 не зможе вирізати
static void safe_delay(volatile unsigned int count)
{
    while (count > 0) {
        __asm__ volatile("nop");
        count--;
    }
}
 
int usb_ehci_init(pci_usb_t *usb)
{
    unsigned int bar0 = usb->bar0;
 
    if (bar0 == 0 || (bar0 & 1) != 0) {
        vga_print("[EHCI] Помилка: Неправильний BAR0.\n");
        return 0;
    }
 
    bar0 &= 0xFFFFFFF0;
 
    ehci_cap_regs_t *cap_regs = (ehci_cap_regs_t *)bar0;
 
    vga_print("[EHCI] Версія контролера: ");
    vga_print_hex(cap_regs->hciversion);
    vga_print("\n");
 
    unsigned int n_ports = cap_regs->hcsparams & 0x0F;
    vga_print("[EHCI] Портів: ");
    vga_print_hex(n_ports);
    vga_print("\n");
 
    ehci_op_regs_t *op_regs = (ehci_op_regs_t *)(bar0 + cap_regs->caplength);
    global_op_regs = op_regs;
 
    // ================================================================
    // КРОК 1: ПРЕ-СКАН ДО configflag=1
    //
    // За EHCI специфікацією (секція 2.3.9) біти CONNECTION та LINE_STATUS
    // у PORTSC — read-only і відображають фізичний стан ліній D+/D- ЗАВЖДИ,
    // навіть коли порти ще знаходяться під управлінням companion HC (OHCI/UHCI).
    //
    // Чому це критично для клавіатури:
    //   BIOS підтримує клавіатуру через USB Legacy Emulation (SMM-режим).
    //   Коли ми запишемо configflag=1, BIOS-SMM побачить що EHCI забирає
    //   контролер і може вимкнути PS/2-трансляцію для всіх портів.
    //   Якщо ми встигнемо повернути клавіатурний порт назад (OWNER=1)
    //   ДО наступного SMI-тіку (зазвичай 1-2ms) — BIOS ніколи "не помітить"
    //   переключення і клавіатура продовжить працювати.
    //
    // LINE_STATUS значення (біти [11:10] у PORTSC):
    //   01b (=1) = K-стан = D- pulled high = Low-Speed пристрій (LS клавіатура)
    //   10b (=2) = J-стан = D+ pulled high = FS або HS (потребує reset+chirp)
    //   00b (=0) = SE0 = обидві лінії низькі = рідко, можливо HS кандидат
    // ================================================================
 
    unsigned char port_is_ls[16]        = {0}; // Порти з LS пристроями (клавіатури)
    unsigned char port_is_connected[16] = {0}; // Порти де щось підключено
 
    vga_print("[EHCI] Пре-скан (companion ще тримає порти)...\n");
 
    for (unsigned int i = 0; i < n_ports && i < 16; i++) {
        unsigned int pval = op_regs->portsc[i];
 
        if (!(pval & EHCI_PORTSC_CONNECTION)) continue;
        port_is_connected[i] = 1;
 
        unsigned int ls = (pval >> 10) & 3;
 
        vga_print("  Порт ");
        vga_print_hex(i);
        vga_print(": LINE_STATUS=");
        vga_print_hex(ls);
 
        if (ls == 1) {
            // K-стан = Low-Speed = LS клавіатура або миша
            port_is_ls[i] = 1;
            vga_print(" [Low-Speed: клавіатура/миша]\n");
        } else {
            vga_print(" [FS/HS кандидат]\n");
        }
    }
 
    // ================================================================
    // КРОК 2: Захоплення контролера — configflag=1
    // З цього моменту всі USB порти маршрутизуються через EHCI.
    // BIOS-SMM починає "лічити" — у нас є ~1-2ms до наступного SMI.
    // ================================================================
    op_regs->configflag = 1;
    safe_delay(50000); // Мінімум для апаратного routing (не 200K як раніше!)
 
    // ================================================================
    // КРОК 3: НЕГАЙНА передача LS портів назад до companion HC
    //
    // Записуємо OWNER=1 одразу для всіх LS портів (без жодного reset!).
    // Companion HC (OHCI або UHCI) отримує порт назад у тому ж стані
    // в якому він був — пристрій не збитий, BIOS-SMM не розгублений.
    // ================================================================
    for (unsigned int i = 0; i < n_ports && i < 16; i++) {
        if (!port_is_ls[i]) continue;
 
        // ~0x2E маскує R/WC біти щоб випадково не скинути статуси
        op_regs->portsc[i] = (op_regs->portsc[i] & ~0x2E) | EHCI_PORTSC_OWNER;
 
        vga_print("[EHCI] Порт ");
        vga_print_hex(i);
        vga_print(": LS -> companion (без reset!)\n");
    }
 
    // Даємо companion HC та BIOS-SMM час відновити стан клавіатури.
    // 3 000 000 nop-ів = кілька сотень мілісекунд — достатньо для
    // повного re-enumeration пристрою через OHCI/UHCI.
    safe_delay(3000000);
 
    // ================================================================
    // КРОК 4: Обробка FS/HS кандидатів (наша USB флешка)
    //
    // Тільки порти що підключені і НЕ є Low-Speed.
    // Виконуємо USB Reset + Chirp Handshake щоб визначити швидкість:
    //   ENABLE=1 після reset → High-Speed (480 Mbps) → це наша флешка
    //   ENABLE=0 після reset → Full-Speed (12 Mbps)  → клавіатура/хаб
    // ================================================================
    vga_print("[EHCI] Обробка FS/HS пристроїв...\n");
 
    for (unsigned int i = 0; i < n_ports && i < 16; i++) {
        if (!port_is_connected[i] || port_is_ls[i]) continue;
 
        // Повторна перевірка після configflag=1 (деякі материнки оновлюють стан)
        unsigned int ls = (op_regs->portsc[i] >> 10) & 3;
        if (ls == 1) {
            // Несподівано виявився LS — теж повертаємо
            vga_print("[EHCI] Порт ");
            vga_print_hex(i);
            vga_print(": несподіваний LS -> companion\n");
            op_regs->portsc[i] = (op_regs->portsc[i] & ~0x2E) | EHCI_PORTSC_OWNER;
            safe_delay(1000000);
            continue;
        }
 
        vga_print(" -> Порт ");
        vga_print_hex(i);
        vga_print(": Reset + Chirp (визначення HS)...\n");
 
        // USB Reset: мінімум 50ms (USB 2.0 специфікація, секція 7.1.7.5)
        unsigned int reg = op_regs->portsc[i] & ~0x2E;
        op_regs->portsc[i] = reg | EHCI_PORTSC_RESET;
        safe_delay(5000000); // ~50ms
 
        reg = op_regs->portsc[i] & ~0x2E;
        op_regs->portsc[i] = reg & ~EHCI_PORTSC_RESET;
        safe_delay(2000000); // Chirp recovery + стабілізація
 
        if (op_regs->portsc[i] & EHCI_PORTSC_ENABLE) {
            // ENABLE=1 = пристрій зробив HS chirp = це наша флешка!
            global_msd_port = i;
            vga_setcolor(VGA_LGREEN, VGA_BLACK);
            vga_print("    [USB 2.0 HS] Флешка на порту ");
            vga_print_hex(i);
            vga_print(" — ОК!\n");
            vga_setcolor(VGA_WHITE, VGA_BLACK);
        } else {
            // ENABLE=0 = FS пристрій (не chirpанув) = FS клавіатура або хаб
            // Повертаємо companion HC + даємо багато часу на re-enumeration
            vga_setcolor(VGA_YELLOW, VGA_BLACK);
            vga_print("    [FS] Пристрій -> companion HC\n");
            vga_setcolor(VGA_WHITE, VGA_BLACK);
 
            op_regs->portsc[i] = (op_regs->portsc[i] & ~0x2E) | EHCI_PORTSC_OWNER;
            // Довга затримка: companion повинен ре-енумерувати пристрій,
            // BIOS-SMM — знову побачити клавіатуру і відновити PS/2 трансляцію
            safe_delay(8000000);
        }
    }
 
    return 1;
}
 
// ==========================================
// НИЖЧЕ: ГЛОБАЛЬНІ СТРУКТУРИ ТА ФУНКЦІЇ DMA
// ==========================================
 
// Глобальні статичні дескриптори, вирівняні в пам'яті ядра
static ehci_qh_t  ehci_bulk_qh;
static ehci_qtd_t ehci_cmd_qtd;
static ehci_qtd_t ehci_data_qtd;
static ehci_qtd_t ehci_status_qtd;
 
// Буфери для SCSI Mass Storage команд
static unsigned char cbw_buffer[31] __attribute__((aligned(32)));
static unsigned char csw_buffer[13] __attribute__((aligned(32)));
 
// Внутрішня функція відправки черги на виконання залізу
static int ehci_submit_bulk_transfer(unsigned int dev_addr, unsigned int toggle, void* buffer, unsigned int size, int is_write)
{
    if (!global_op_regs) return 0;
 
    // Очищаємо дескриптори для нового запиту
    ehci_cmd_qtd.next_qtd = (unsigned int)&ehci_data_qtd;
    ehci_cmd_qtd.alt_next_qtd = 1;
    ehci_cmd_qtd.token = (31 << 16) | (0 << 8) | QTD_STATUS_ACTIVE;
    ehci_cmd_qtd.buffer[0] = (unsigned int)cbw_buffer;
 
    // Налаштовуємо data-фазу (читання чи запис самого сектора)
    ehci_data_qtd.next_qtd = (unsigned int)&ehci_status_qtd;
    ehci_data_qtd.alt_next_qtd = 1;
    unsigned int pid = is_write ? QTD_PID_OUT : QTD_PID_IN;
    ehci_data_qtd.token = (size << 16) | (toggle << 15) | (pid << 8) | QTD_STATUS_ACTIVE;
    ehci_data_qtd.buffer[0] = (unsigned int)buffer;
 
    // Налаштовуємо статус-фазу (отримання відповіді від флешки через CSW)
    ehci_status_qtd.next_qtd = 1;
    ehci_status_qtd.alt_next_qtd = 1;
    ehci_status_qtd.token = (13 << 16) | ((!toggle) << 15) | (QTD_PID_IN << 8) | QTD_STATUS_ACTIVE;
    ehci_status_qtd.buffer[0] = (unsigned int)csw_buffer;
 
    // Прив'язуємо ланцюжок qTD до нашої голови черги (QH)
    ehci_bulk_qh.horizontal_link = (unsigned int)&ehci_bulk_qh | 2;
    ehci_bulk_qh.endpoint_chars = (dev_addr & 0x7F) | (512 << 16) | (1 << 14);
    ehci_bulk_qh.current_qtd = 0;
    ehci_bulk_qh.overlay.next_qtd = (unsigned int)&ehci_cmd_qtd;
 
    // Передаємо адресу черги контролеру та активуємо асинхронний розклад
    global_op_regs->asynclistaddr = (unsigned int)&ehci_bulk_qh;
    global_op_regs->usbcmd |= (1 << 5);
 
    // Очікування завершення залізом
    volatile unsigned int timeout = 10000000;
    while ((ehci_status_qtd.token & QTD_STATUS_ACTIVE) && timeout > 0) {
        timeout--;
        __asm__ volatile("nop");
    }
 
    // Вимикаємо асинхронний режим після виконання
    global_op_regs->usbcmd &= ~(1 << 5);
 
    if (ehci_status_qtd.token & QTD_STATUS_ACTIVE) {
        return 0; // Таймаут
    }
 
    return 1;
}
 
int usb_ehci_read_sector(unsigned int lba, void *buffer)
{
    for (int i = 0; i < 31; i++) cbw_buffer[i] = 0;
 
    cbw_buffer[0]  = 0x55; cbw_buffer[1]  = 0x53;
    cbw_buffer[2]  = 0x42; cbw_buffer[3]  = 0x43; // "USBC"
    cbw_buffer[4]  = 0x01;                         // Tag
    cbw_buffer[8]  = 0x00; cbw_buffer[9]  = 0x02;
    cbw_buffer[10] = 0x00; cbw_buffer[11] = 0x00;  // Transfer length = 512
    cbw_buffer[12] = 0x80;                          // Direction: IN (читання)
    cbw_buffer[14] = 10;                            // CDB length
 
    cbw_buffer[15] = 0x28;                          // SCSI Read(10)
    cbw_buffer[17] = (lba >> 24) & 0xFF;
    cbw_buffer[18] = (lba >> 16) & 0xFF;
    cbw_buffer[19] = (lba >> 8)  & 0xFF;
    cbw_buffer[20] =  lba        & 0xFF;
    cbw_buffer[22] = 0x00; cbw_buffer[23] = 0x01;  // 1 сектор
 
    return ehci_submit_bulk_transfer(1, 0, buffer, 512, 0);
}
 
int usb_ehci_write_sector(unsigned int lba, const void *buffer)
{
    for (int i = 0; i < 31; i++) cbw_buffer[i] = 0;
 
    cbw_buffer[0]  = 0x55; cbw_buffer[1]  = 0x53;
    cbw_buffer[2]  = 0x42; cbw_buffer[3]  = 0x43; // "USBC"
    cbw_buffer[4]  = 0x02;                         // Tag
    cbw_buffer[8]  = 0x00; cbw_buffer[9]  = 0x02;
    cbw_buffer[10] = 0x00; cbw_buffer[11] = 0x00;  // Transfer length = 512
    cbw_buffer[12] = 0x00;                          // Direction: OUT (запис)
    cbw_buffer[14] = 10;                            // CDB length
 
    cbw_buffer[15] = 0x2A;                          // SCSI Write(10)
    cbw_buffer[17] = (lba >> 24) & 0xFF;
    cbw_buffer[18] = (lba >> 16) & 0xFF;
    cbw_buffer[19] = (lba >> 8)  & 0xFF;
    cbw_buffer[20] =  lba        & 0xFF;
    cbw_buffer[22] = 0x00; cbw_buffer[23] = 0x01;  // 1 сектор
 
    return ehci_submit_bulk_transfer(1, 0, (void*)buffer, 512, 1);
}