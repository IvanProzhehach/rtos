# ЛР5: Direct to task notification, software timers у FreeRTOS

**Варіант 2** (ID 14 → ((14 − 1) mod 12) + 1 = 2) — Прожегач Іван:
**«Моніторинг псевдотемператури»** — дані сенсора замінено на `rand()`.

## Що робить проєкт

| Задача | Пріоритет | Роль |
|--------|----------:|------|
| `SensorTask` | 3 | за сигналом таймера генерує псевдотемпературу |
| `ControlTask` | 2 | вирішує OK / OVERHEAT (поріг 80.0 °C), керує one-shot таймером |
| `DisplayTask` | 4 | друкує стан і аварію в консоль |

**Direct-to-task notifications:**

```
таймер "Poll"      --xTaskNotifyGive()------------------> SensorTask   (як двійковий семафор)
SensorTask         --xTaskNotify(value = №|temp×10)-----> ControlTask  (notification як носій даних)
ControlTask        --xTaskNotify(value = status|temp)---> DisplayTask
таймер "Overheat"  --xTaskNotify(value = ALARM|temp)----> DisplayTask
```

**Програмні таймери:**

| Таймер | Тип | Що робить |
|--------|-----|-----------|
| `Poll` | periodic, 200 мс | будить `SensorTask` через `xTaskNotifyGive` |
| `Overheat` | one-shot, 3 с | стартує на початку перегріву, зупиняється при охолодженні; якщо спрацював — `DisplayTask` друкує аварію |

Температура тягнеться до «цільової» за сценарієм + шум `rand()` ±1 °C:
короткий перегрів 3–5 с (менше 3 с вище порогу → таймер зупиняється, аварії немає)
і довгий 8–14 с (> 3 с → **АВАРІЯ**).

## Спецумова: `eSetValueWithOverwrite` vs `eSetValueWithoutOverwrite`

Температура передається як **value** у `xTaskNotify()`. У value запаковано
`[номер вимірювання : 16 біт | температура × 10 : 16 біт]`, тож ControlTask бачить пропуски.

| Макрос | Значення |
|--------|----------|
| `NOTIFY_OVERWRITE` | `1` — `eSetValueWithOverwrite`, `0` — `eSetValueWithoutOverwrite` |
| `CONTROL_SLOW` | `1` — ControlTask обробляє кожне значення 500 мс (довше за період 200 мс) |

```bash
make clean && make run EXTRA="-DNOTIFY_OVERWRITE=0 -DCONTROL_SLOW=1"
```

### Результати (18 000 мс, `CONTROL_SLOW=1`)

| Режим | вимірювань | оброблено | перезаписано | відхилено |
|-------|-----------:|----------:|-------------:|----------:|
| `eSetValueWithOverwrite` | 90 | 36 | 52 | 0 |
| `eSetValueWithoutOverwrite` | 89 | 36 | 0 | 52 |

```
eSetValueWithOverwrite:
   700  [Control] отримав #3, а 1 попередніх вимірювань перезаписано
  1200  [Control] отримав #6, а 2 попередніх вимірювань перезаписано

eSetValueWithoutOverwrite:
   600  [Sensor ] #3 73.9°C ВІДХИЛЕНО: попереднє значення ще не прочитане
  1000  [Sensor ] #5 73.0°C ВІДХИЛЕНО: попереднє значення ще не прочитане
```

Зі швидким ControlTask (`CONTROL_SLOW=0`) обидва режими обробляють усі 90 вимірювань.

**Висновки.**

- `eSetValueWithOverwrite` завжди успішний: непрочитане значення замінюється новим,
  тож отримувач бачить **найсвіжіші** дані — правильний вибір для показів сенсора.
- `eSetValueWithoutOverwrite` повертає `pdFAIL`, якщо попереднє значення ще не прочитане:
  нове губиться, а отримувач обробляє **застарілі** дані — підходить, коли важливе кожне
  повідомлення й відправник може повторити спробу.
- Notification тримає лише одне значення, тому пріоритети важливі: спочатку `DisplayTask`
  мав найнижчий пріоритет, і ALARM від таймера, що приходив у той самий tick, перезаписувався
  черговим статусом від ControlTask. Підвищення пріоритету `DisplayTask` це виправило.

## Як запустити

Потрібні Xcode і FreeRTOS у `~/FreeRTOS`:

```bash
cd ~ && git clone https://github.com/FreeRTOS/FreeRTOS.git
cd ~/FreeRTOS && git submodule update --init FreeRTOS/Source
```

**Xcode:** відкрити `Lab5.xcodeproj` → **⌘R**. Вивід — у консолі Xcode (⇧⌘Y).

**Термінал:**

```bash
make run
```
