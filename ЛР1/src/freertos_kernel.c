/*
 * Ядро FreeRTOS, зібране одним файлом.
 * Самі файли ядра лежать у ~/FreeRTOS/FreeRTOS/Source (не в цьому репозиторії),
 * шлях задає build setting FREERTOS_KERNEL у Xcode / змінна у Makefile.
 * Цей файл редагувати не потрібно.
 */
#include "tasks.c"
#include "queue.c"
#include "list.c"
#include "timers.c"
#include "event_groups.c"
#include "stream_buffer.c"
#include "portable/MemMang/heap_3.c"
#include "portable/ThirdParty/GCC/Posix/port.c"
#include "portable/ThirdParty/GCC/Posix/utils/wait_for_event.c"
