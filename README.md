# Операційні системи реального часу (FreeRTOS)

Лабораторні роботи з дисципліни «Операційні системи реального часу».
Прожегач Іван, **варіант 14**.

| Папка | Тема |
|-------|------|
| [`ЛР1`](ЛР1/) | Вступ у FreeRTOS. Періодичні задачі, `configUSE_TIME_SLICING` |
| [`ЛР2`](ЛР2/) | Thread Local Storage Pointers (TLS) |
| [`ЛР3`](ЛР3/) | Черги (Queues): Producer / Consumer |
| [`ЛР4`](ЛР4/) | Семафори й м'ютекси: binary, counting, mutex (спільний LCD) |
| [`ЛР5`](ЛР5/) | Direct-to-task notifications і software timers |
| [`ЛР6`](ЛР6/) | Stream і message buffers, event groups (мережевий шлюз) |

Кожна лабораторна — окремий проєкт на POSIX-порті FreeRTOS (macOS, Xcode або `make`).
У репозиторії лише власний код; ядро FreeRTOS підключається з `~/FreeRTOS`.
Як запустити — у `README.md` папки лабораторної.
