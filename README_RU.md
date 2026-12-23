# SliceChaos — VST3 плагин для нарезки, перемешивания, питча и FX (Dubstep Bass)

**SliceChaos** — это аудио-плагин формата **VST3** (и Standalone) на C++17 / JUCE 8, созданный специально для саунд-дизайна сложных дабстеп- и риддим-басов. Он непрерывно записывает входящий звук в кольцевой буфер, синхронизированный с темпом DAW, режет его на доли, перемешивает слайсы, случайно меняет питч и вешает агрессивные FX на каждый кусок — с возможностью «заморозить» удачный паттерн и засэмплить его.

---

## Основные возможности

- **Синхронизация с темпом (Host Tempo Sync):** читает BPM, PPQ и состояние воспроизведения из DAW через `AudioPlayHead::PositionInfo`. При выключенном синке или остановке транспорта работает встроенный темп (70–200 BPM, по умолчанию **140 BPM**).
- **Сетки нарезки (Slice Div):** `1/2`, `1/4`, `1/8`, `1/8T`, `1/16`, `1/16T`, `1/32`.
- **Длина лупа (Loop Length):** `1 Beat`, `2 Beats`, `1 Bar (4 Beats)`.
- **Нарезка и перемешивание (Slicer / Shuffler):**
  - `Shuffle` — вероятность замены текущего слайса случайным из лупа.
  - `Repeat` — вероятность повтора предыдущего слайса (stutter / глитч-заикания).
  - `Reverse` — вероятность воспроизведения слайса задом наперёд.
  - `Declick` (2–20 мс) — микро-фейд на границах каждого слайса против щелчков.
- **Гранулярный Pitch Shifter на каждый слайс:**
  - Двухголовый crossfade с окном Ханна и интерполяцией Эрмита (без щелчков и без аллокаций памяти в аудиопотоке).
  - Диапазон `±24` полутона (`Pitch Range`) и вероятность (`Pitch %`).
  - Квантизация по ладам: `Chromatic`, `Oct / 5th` (идеально для дабстепа), `Min Pent`, `Free`.
- **Случайная цепочка FX на каждый слайс:**
  - `FLD` — Distortion / Wavefold (жирный перегруз и складки).
  - `BIT` — Bitcrusher / Sample-Rate Reduction (металлический lo-fi хруст).
  - `LPF` / `BPF` / `NTC` — резонансный SVF-фильтр (свип по прогрессу слайса).
  - `RNG` — Ring Modulator (индустриальная/металлическая текстура).
  - `CMB` — Comb Resonator Delay (короткий металлический резонатор 4–30 мс для риддим-хвостов).
- **Кнопки управления паттерном:**
  - `RANDOMIZE SEED` — генерирует новый детерминированный `Seed` и мгновенно пересобирает паттерн.
  - `RESHUFFLE` — принудительно обновляет раскладку слайсов под текущие параметры.
  - `FREEZE` — блокирует текущий записанный буфер и паттерн (идеально, чтобы поймать удачную вариацию и отрендерить её в аудио).
- **Выходной лимитер:** мягкий soft-clip лимитер удерживает пики баса под контролем.

---

## Как получить готовый файл `.vst3` за 3 минуты (без Visual Studio)

В проект уже добавлен готовый сценарий **GitHub Actions** (`.github/workflows/build-vst3.yml`), который сам скачивает **JUCE 8.0.4**, компилирует плагин под **Windows**, **macOS** и **Linux**, прогоняет DSP unit-тесты и прикладывает готовый `.vst3`.

1. Создайте новый репозиторий на [GitHub](https://github.com/new) (можно приватный).
2. Загрузите туда все файлы из папки `SliceChaos/` (обязательно вместе со скрытой папкой `.github/workflows/build-vst3.yml`).
3. Откройте вкладку **Actions** в репозитории — сборка запустится автоматически (или нажмите **Run workflow**).
4. Через 3–5 минут откройте завершённый запуск и скачайте артефакт **`SliceChaos-Windows-VST3`** (или macOS / Linux).
5. Распакуйте `SliceChaos.vst3` в стандартную папку VST3:
   - **Windows:** `C:\Program Files\Common Files\VST3\`
   - **macOS:** `/Library/Audio/Plug-Ins/VST3/`
   - **Linux:** `~/.vst3/`
6. Обновите список плагинов в FL Studio / Ableton Live.

---

## Локальная сборка через CMake (если нужно)

Требования: CMake 3.22+, компилятор C++17 (Visual Studio 2022 / Xcode / GCC 12+) и интернет для `FetchContent` JUCE 8.0.4 (или локальный путь через `-DSliceChaos_LOCAL_JUCE_PATH`).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target SliceChaos_VST3 SliceChaosDSPTest --parallel
```

Готовый плагин появится в:
`build/SliceChaos_artefacts/Release/VST3/SliceChaos.vst3`

---

## Как использовать для ресемплинга дабстеп-басов

### В FL Studio
1. Повесьте **SliceChaos** на канал с басом (Serum, Vital, Phase Plant или аудио-ваншоты).
2. Установите темп проекта (например, `140` или `150 BPM`) и убедитесь, что кнопка **HOST SYNC** включена.
3. Поставьте `SLICE DIV = 1/16`, `LOOP LENGTH = 1 Bar (4)`, `PITCH SCALE = Oct / 5th`.
4. Нажимайте **RANDOMIZE SEED**, пока не поймаете крутой ритм/глитч.
5. Включите **FREEZE**, чтобы зафиксировать лучший паттерн, и запишите выход через **Edison** или **Consolidate Track**.

### В Ableton Live
1. Добавьте **SliceChaos** в эффекты на бас-дорожку (или на Return/Bus).
2. Создайте пустую аудио-дорожку с входом **Resampling** (или с дорожки баса).
3. Включайте запись и нажимайте **RANDOMIZE SEED** / крутите `FX %` и `SHUFFLE` прямо во время проигрывания.
4. Вырезайте лучшие 1–2 такта из записанной волны и собирайте drop call-and-response.

---

## Структура проекта

```text
SliceChaos/
├── CMakeLists.txt
├── .github/workflows/build-vst3.yml
├── Source/
│   ├── DSP/
│   │   ├── SliceChaosEngine.h / .cpp   # Чистое C++17 DSP-ядро (zero-alloc)
│   │   ├── PitchShifter.h              # Гранулярный pitch shifter (Hann + Hermite)
│   │   └── SliceFX.h                   # Dubstep FX: FLD, BIT, LPF/BPF/NTC, RNG, CMB
│   ├── Parameters.h                    # JUCE APVTS параметры
│   ├── PluginProcessor.h / .cpp        # AudioPlayHead синк и обёртка JUCE
│   ├── LookAndFeel.h                   # Тёмная тема (charcoal + neon acid green / violet)
│   └── PluginEditor.h / .cpp           # UI: волна, слайсы, бейджи, ручки, кнопки
├── Tests/
│   └── dsp_unit_test.cpp               # Автономные C++17 тесты DSP-ядра
└── README_RU.md
```

---

## Статус проверки в среде генерации

- В sandbox VM установлены `g++ (Debian 12.2.0)` и `python3`, но **отсутствуют `cmake` и JUCE SDK** (доступ в интернет отключён).
- Поэтому бинарный файл `.vst3` внутри VM не компилировался — вместо этого вы получаете полный исходный проект под **JUCE 8** и готовый **GitHub Actions workflow** для автоматической сборки `.vst3`.
- Чистое C++17 DSP-ядро (`SliceChaosEngine`, `PitchShifter`, `SliceFX`) скомпилировано с флагами `-std=c++17 -O2 -Wall -Wextra -Werror` и успешно прошло автономные юнит-тесты (`Tests/dsp_unit_test.cpp`).
