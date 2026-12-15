# ЛР2: FreeRTOS Thread Local Storage Pointers (TLS)

**Варіант IDX = 14** — Прожегач Іван.

| Параметр | Значення |
|----------|----------|
| Ntasks | 5 |
| Mode | delay |
| Burst (B) | 4 |
| TLS index V1 / V2 | 0 / 1 |
| Base | 110 мс (+7 мс на кожну наступну задачу) |
| Ni = 10·Ntasks + IDX | 64 ітерації |

## Що робить проєкт

Створюється 5 задач `vWorker`. Кожна виділяє в купі FreeRTOS свій `task_context_t`
та `profile_t` і кладе їх у TLS-слоти: контекст — у слот **0**, профіль — у слот **1**
(`vTaskSetThreadLocalStoragePointer`).

Далі всі модулі — CRC, burst-лог, навантаження — **не мають глобальних змінних**:
кожна функція бере дані через `pvTaskGetThreadLocalStoragePointer(NULL, слот)`,
тобто з TLS тієї задачі, що її викликала. Тому той самий код безпечно працює в 5 задачах одночасно.

На кожній ітерації задача:

1. збільшує `iter`;
2. рахує `checksum` = CRC-8 SAE J1850 (poly 0x1D, init 0xFF, xorout 0xFF) по байтах `iter` і `seed` (= 14);
3. додає рядок `[Task <name>] Tick:<tick> Iter:<iter> Sum:0x%08X` у буфер `line1`;
   коли накопичилось **4** рядки — друкує їх одним блоком (burst);
4. чекає `vTaskDelay(110 + 7·i)` мс.

Після 64 ітерацій — `burst_flush()`, повідомлення `Task finished <N>`, звільнення пам'яті TLS
(`vPortFree`) і `vTaskDelete(NULL)`.
Коли всі задачі завершились, `vApplicationIdleHook` друкує підсумок і завершує програму.

## Приклад виводу

```
Task T14_0 started: delay=110 ms, TLS[0]=ctx, TLS[1]=prof
[Task T14_0] Tick:1 Iter:1 Sum:0x00000043
[Task T14_0] Tick:111 Iter:2 Sum:0x000000A2
[Task T14_0] Tick:221 Iter:3 Sum:0x000000FD
[Task T14_0] Tick:331 Iter:4 Sum:0x0000007D
...
Task finished 0 (T14_0), iterations=64
...
All 5 tasks finished, TLS memory freed. Exit.
```

Реалізацію CRC перевірено на стандартному тестовому рядку `"123456789"` → `0x4B`.

## Як запустити

Потрібні Xcode і FreeRTOS у `~/FreeRTOS`:

```bash
cd ~ && git clone https://github.com/FreeRTOS/FreeRTOS.git
cd ~/FreeRTOS && git submodule update --init FreeRTOS/Source
```

**Xcode:** відкрити `Lab2.xcodeproj` → **⌘R**. Вивід — у консолі Xcode (⇧⌘Y).

Схема Xcode запускає програму **без дебагера**: lldb пропускає через себе кожен сигнал tick
POSIX-порту FreeRTOS і друкує сміття на кшталт `vPortSystemTickHandler called from non-FreeRTOS thread`.
Не вмикайте «Debug executable» у схемі.

**Термінал:**

```bash
make run
```
