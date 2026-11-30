# PDM для конструкторского бюро

Система управления конструкторской документацией.

## Документация
- [Архитектура](docs/architecture.md)
- [Модель Document](docs/Document.md)
- [Интерфейс IModule](docs/imodule.md)
- [Модуль rename](docs/modules/rename.md)
- [Решения (ADR)](docs/decisions/)

## Сборка
- CMake 3.23+
- Компилятор с поддержкой C++20
- ONNX-модели в `models/` (см. `models/README.md`)
- Qt 6 — планируется для будущего UI, пока не линкуется

## Статус
- Ядро (`core`), composition root, контракт `IModule` — готовы.
- **Модуль rename переведён на OCR штампа** (PP-OCRv4 det +
  PP-OCRv5 cyrillic rec, инференс через OpenCV DNN).
- `crop-tool` — утилита обрезки штампа из скана.
- Тесты — не разрабатывались.
- Распознование - пока только по шаблону принятому на нашем предприятии

# Принятые решения

- **OCR вместо xls** как источник имён для rename
