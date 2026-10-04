#ifndef PATH_H
#define PATH_H

// Структура для збереження розібраного шляху
typedef struct {
    char drive;              // Літера диска (наприклад, 'C')
    char folders[10][32];    // Масив папок (вкладеність до 10 рівнів)
    char filename[32];       // Кінцевий файл або папка
    int folder_count;        // Скільки папок знайдено
} VGatePath;

// Головна функція розбору шляху
void parse_vgate_path(const char* path, VGatePath* out_path);

#endif