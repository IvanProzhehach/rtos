# ЛР4: Counting Semaphore, Binary Semaphore, Mutex у FreeRTOS

**Варіант 14** — Прожегач Іван: **«Спільний екран LCD»** — кілька задач малюють,
але одночасно тільки одна (Mutex).

## Що робить проєкт

Три приклади в одному проєкті, вибір макросом `LAB4_DEMO`:

| `LAB4_DEMO` | Механізм | Сценарій |
|:-----------:|----------|----------|
| `1` | Binary Semaphore | `Sender` раз на 700 мс робить `xSemaphoreGive`, `Receiver` чекає в `xSemaphoreTake` і реагує |
| `2` | Counting Semaphore | пул із 2 ресурсів, 4 задачі `User1..4`; хто не отримав ресурс — пише «чекаю...» |
| `3` (за замовчуванням) | **Mutex — варіант 14** | `Painter1..3` малюють на спільному LCD під `xLcdMutex` |

LCD імітується консоллю: рядок `[LCD] PainterN: Drawing <фігура>... Done.` виводиться
посимвольно з паузою 2 мс, як на повільному дисплеї. Якщо LCD зайнятий, у рядку видно,
скільки задача чекала і хто тримав м'ютекс (`xSemaphoreGetMutexHolder`).

`USE_MUTEX=0` — та сама програма без м'ютекса, щоб побачити перемішування.

```bash
make clean && make run EXTRA="-DLAB4_DEMO=1"
make clean && make run EXTRA="-DLAB4_DEMO=3 -DUSE_MUTEX=0"
```

У Xcode — змінити `#define LAB4_DEMO` / `USE_MUTEX` на початку `src/main.c`.

## Результати

**З м'ютексом** — кожен рядок цілий, задачі чекають своєї черги:

```
     1  [LCD] Painter1: Drawing circle... Done.
    97  [LCD] Painter2: Drawing square... Done.  (чекав 96 мс, LCD тримав Painter1)
   291  [LCD] Painter3: Drawing triangle... Done.  (чекав 290 мс, LCD тримав Painter1)
```

**Без м'ютекса** — три задачі пишуть на LCD одночасно, текст перемішується:

```
[[[LLLCCCDDD]]]   PPPaaaiiinnnttteeerrr123:::   DDDrrraaawwwiiinnnggg   cstiqrruicaalrneeg...
```

**Висновок.** Binary semaphore підходить для сигналізації «подія сталася», counting —
для обмеження кількості одночасних користувачів ресурсу, а mutex — для взаємовиключення:
лише задача, що взяла м'ютекс, може його віддати, і FreeRTOS застосовує успадкування
пріоритету, щоб зменшити інверсію пріоритетів.

## Як запустити

Потрібні Xcode і FreeRTOS у `~/FreeRTOS`:

```bash
cd ~ && git clone https://github.com/FreeRTOS/FreeRTOS.git
cd ~/FreeRTOS && git submodule update --init FreeRTOS/Source
```

**Xcode:** відкрити `Lab4.xcodeproj` → **⌘R**. Вивід — у консолі Xcode (⇧⌘Y).

**Термінал:**

```bash
make run
```
