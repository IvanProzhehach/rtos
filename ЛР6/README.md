# ЛР6: Stream і message buffers, event groups у FreeRTOS

**Варіант 4** (ID 14 → ((14 − 1) mod 10) + 1 = 4) — Прожегач Іван:
**«Імітація мережевого шлюзу (gateway)»**. Мережа замінена генератором байтів у `NetRxTask`.

## Що робить проєкт

| Задача | Пріоритет | Роль |
|--------|----------:|------|
| `NetRxTask` | 2 | кладе байти «мережі» у stream buffer по 4 байти |
| `FrameBuilderTask` | 3 | читає потік по байту, збирає фрейм і шле його в message buffer |
| `RouterTask` | 2 | отримує фрейми й «маршрутизує» за адресою (порт A або B) |
| `MonitorTask` | 4 | чекає біти event group й друкує події |

```
NetRxTask --xStreamBufferSend--> [stream buffer] --xStreamBufferReceive--> FrameBuilderTask
FrameBuilderTask --xMessageBufferSend--> [message buffer] --xMessageBufferReceive--> RouterTask
FrameBuilderTask --xEventGroupSetBits--> [event group] --xEventGroupWaitBits--> MonitorTask
```

Формат фрейму: `START (0x7E) | адресат | довжина | текст | STOP (0x7F)`.
Кожен 4-й фрейм передається без стоп-байта (імітація пошкодженого пакета).

### Біти event group

| Біт | Коли встановлюється |
|-----|---------------------|
| `LINK_UP` | отримано перший коректний фрейм |
| `FRAME_ERROR` | замість стоп-байта прийшов інший байт, фрейм відкинуто |
| `ROUTER_BUSY` | message buffer повний, фрейм не вмістився й втрачений |

З 3-ї по 5-у секунду `RouterTask` працює повільно (400 мс замість 20 мс), тому message buffer переповнюється.
Через 8 с `MonitorTask` друкує підсумок і завершує програму.

## Запуск

**Термінал:**

```bash
make        # збірка у build/Lab6
make run    # збірка й запуск
```

Потрібне ядро FreeRTOS у `~/FreeRTOS` (інший шлях: `make FREERTOS_KERNEL=/шлях/до/FreeRTOS/Source`).

**Xcode:** відкрити `Lab6.xcodeproj`, схема `Lab6`, Run (⌘R).

Приклад підсумку (`logs/lab6.txt`):

```
Підсумок: прийнято=60  битих=20  втрачено=7
```

Усього 80 фреймів: 20 пошкоджених відкинуто, 60 коректних, із них 7 втрачено через повний message buffer, 53 отримав `RouterTask`.

## Нотатки

- Вивід через `write()`, а не `printf`: у POSIX-порті stdio з кількох задач може зависнути.
- `xStreamBufferCreate(64, 1)`: trigger level 1, тож читач прокидається вже від одного байта.
- Message buffer зберігає кожне повідомлення разом із заголовком довжини (`size_t`, 8 байт на macOS), тому 64 Б вміщають лише кілька фреймів.
- Нумерація тіків у логах може відрізнятися на ±1 між запусками.
