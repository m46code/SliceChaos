# SliceChaos
RU: VST3-плагин на C++17 / JUCE 8 для саунд-дизайна дабстеп-басов: нарезка и перемешивание слайсов с синком по темпу, случайный питч и FX-цепочка. 
EN: Tempo-synced C++17 / JUCE 8 VST3 slicer, shuffler, pitch shifter, and random FX plugin for complex dubstep bass sound design.

# SliceChaos — VST3 плагин для дабстеп-басов

Audio-эффект на **C++17 / JUCE 8** для саунд-дизайна сложных дабстеп- и риддим-басов. Режет входящий звук на слайсы с синхронизацией по темпу, перемешивает их, меняет питч и вешает случайную цепочку FX на каждый фрагмент.

## Основные возможности

- **Синхронизация с темпом (BPM Sync)** — привязка к темпу хоста (FL Studio, Ableton Live и др.) и настройка сетки нарезки.
- **Slicer & Shuffler** — нарезка в реальном времени и перемешивание слайсов с детерминированным `Seed` (понравившийся рисунок можно воспроизвести точно так же).
- **Freeze** — фиксация текущего паттерна для последующего ресемплинга.
- **Granular Pitch Shifter** — независимый случайный питч на каждый слайс.
- **Цепочка FX (`SliceFX`)**:
  - Foldback / Distortion
  - Bitcrusher
  - Фильтр (LP / BP / Notch)
  - Ring Modulator
  - Comb Resonator
- **Кастомный тёмный UI** — отображение формы волны, границ и бейджей слайсов.
- **Zero-allocation DSP-ядро** — протестировано юнит-тестами (`Tests/dsp_unit_test.cpp`).

## Сборка через GitHub Actions (без Visual Studio)

1. Создай репозиторий на GitHub (Public или Private).
2. Загрузи содержимое папки `SliceChaos` в корень репозитория так, чтобы `CMakeLists.txt` и `.github/workflows/build-vst3.yml` лежали на верхнем уровне.
3. Открой вкладку **Actions** — сборка под Windows, macOS и Linux запустится автоматически (при необходимости выбери workflow слева и нажми **Run workflow**).
4. После зелёного статуса открой запуск и скачай готовый `.vst3` из раздела **Artifacts**.

## Установка VST3

- **Windows:** скопируй `SliceChaos.vst3` в `C:\Program Files\Common Files\VST3`
- **macOS:** скопируй `SliceChaos.vst3` в `~/Library/Audio/Plug-Ins/VST3`
- **Linux:** скопируй `SliceChaos.vst3` в `~/.vst3`

После копирования пересканируй плагины в своей DAW.

## Локальная сборка (CMake)

Требуется CMake, компилятор с поддержкой C++17 (MSVC / Clang / GCC) и доступ в интернет для загрузки JUCE 8.0.4:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
