# Визуальная обрезка изображений (0.3.0): план реализации

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (native) или superpowers:subagent-driven-development. Шаги отмечены `- [ ]`.

**Цель:** заменить ручной расчёт пикселей для `image_crop` на визуальную рамку на превью с выбором режима обрезки для одного и нескольких файлов; выпустить 0.3.0 со сборками в `dist/0.3.0/`.

**Архитектура:** `resolveCropRect` в `core` — единый расчёт/валидация пиксельной и пропорциональной рамки. Новый `ui::CropEditor` рисует превью с рамкой, ручками, пропорциями и обрабатывает мышь/клавиатуру; `ui::loadCropPreviewImage` декодирует превью через `QImageReader`, при необходимости — через ffmpeg. `ActionForm` для `image_crop` строит селектор режима, визуальный и ручной блоки, переносит рамку между ними и отдаёт значения через существующий контракт `values()`/`resolve`/`buildArgs`.

**Стек:** C++20, Qt 6.8.3 Widgets/Gui/Test, CMake/Ninja, MinGW, Inno Setup 6.

**Дизайн:** `docs/superpowers/specs/2026-12-21-visual-crop-design.md`.

## Глобальные ограничения

- Русский UI; работают тёмная и светлая темы, фокус всегда видим; управление мышью и клавиатурой.
- Ручной режим и вызовы без `cropMode` сохраняют прежние поля, ошибки, суффикс `_cropped`, расширение исходника, `-frames:v 1` и `crop=W:H:X:Y`.
- Пределы операции для всех режимов: `x`,`y` в 0..16384, `width`,`height` в 1..16384; рамка внутри изображения.
- `cropMode`: `pixels` (1 файл — вариант 2; несколько — вариант 1), `relative` (вариант 3), `manual`; отсутствие = `pixels`.
- Один файл: «Рамка на превью» / «Ручной ввод (пиксели)», по умолчанию рамка. Несколько: «Рамка: одинаковые пиксели» / «Рамка: пропорционально» / «Ручной ввод (пиксели)», по умолчанию ручной.
- Доли `relative`: `relLeft`,`relTop`,`relRight`,`relBottom`, 12 знаков после точки, независимые края; `0 <= relLeft < relRight <= 1`, `0 <= relTop < relBottom <= 1`.
- Превью обязано совпадать по размерам с `MediaInfo` первого файла; иначе ошибка превью и доступен только ручной ввод.
- Не менять `Operation::fields` для `image_crop`; стабильные `objectName`: `field_cropMode`, `cropModeHint`, `cropVisualFields`, `cropPreviewLabel`, `cropEditor`, `cropAspectCombo`, `cropResetButton`, `cropInfoLabel`, `cropManualFields`, `field_width`, `field_height`, `field_x`, `field_y`, `sizeFieldsRow`.
- Версия 0.3.0 во всех местах синхронизации; новые артефакты только в `dist/0.3.0/`; старые артефакты в `dist/` не трогать. Ветка `main`, коммиты только с относящимися к задаче файлами, без push.
- Команды проверки: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1`; точечный GUI-тест — `QT_QPA_PLATFORM=offscreen`, Qt/MinGW в `PATH`, `-o <файл>,txt`.

## Review Focus

1. Крошечные/пограничные размеры и пропорции: рамка не становится 0×0, `relative` даёт минимум 1×1, округление краёв на 1024 px не выходит за 1 (тесты Task 1 и Task 2).
2. Изображения больше 16384 px и координаты за пределами 16384: редактор ограничивает рамку, `relative` отклоняет пересчитанные `x/y/w/h` за пределами (тесты Task 1, Task 2, Task 3).
3. Битые/несовпадающие/экзотические превью: несовпадение размеров и битый файл дают ошибку, PCX читается через ffmpeg, визуальный режим невалиден, ручной доступен (тесты Task 2 и Task 3).
4. Переключение режимов, скрытые ручные поля и ленивая загрузка: скрытые поля не блокируют валидацию визуального режима; ручной→визуальный переносит корректные пиксели; пакет не грузит превью до выбора визуального режима; `setBusy` блокирует новые элементы (тесты Task 3).
5. Пакетная обработка и сохранность исходников: пропорциональный режим режет каждый файл по своим размерам; одинаковые пиксели дают ошибку на меньшем файле, не останавливая больший; оригиналы не меняются, временных файлов нет (тесты Task 1 и Task 3).

---

### Task 1: Режимы обрезки в ядре

**Файлы:**
- Изменить: `src/core/OperationBuilders.cpp`, `src/core/OperationCatalog.cpp`
- Тест: `tests/test_operations.cpp`, `tests/test_runner.cpp`

**Интерфейсы:**
- Внутри `OperationBuilders.cpp` (anonymous namespace): `bool resolveCropRect(const MediaInfo& info, const QVariantMap& values, QRect* out, QString* error)`.
- `resolveCrop` и `buildImageCropArgs` используют только этот хелпер; внешние сигнатуры не меняются.
- `Operation::fields` для `image_crop` без изменений; описание дополняется упоминанием рамки на превью, ключевые слова — `рамка`, `превью`.

- [ ] **Шаг 1: Написать падающие тесты ядра** в `tests/test_operations.cpp` (новый слот `imageCropModes`, объявить в классе):
  - старые проверки `image_crop` не менять (режим отсутствует = `pixels`); добавить `cropMode=manual` с теми же `30/20/5/7` → `crop=30:20:5:7`;
  - `relative` на 100×80: `relLeft=0.25, relTop=0.25, relRight=0.75, relBottom=0.75` → `ok`, `ext=png`, `suffix=_cropped`, `crop=50:40:25:20`; на 64×48 → `crop=32:24:16:12`; полный кадр `0,0,1,1` на 128×96 → `crop=128:96:0:0`;
  - минимум 1×1: 1×1 и `0.2,0.2,0.4,0.6` → `crop=1:1:0:0`;
  - край 1024: `relLeft=0.001953125000`, `relTop=0`, `relRight=1.000000000000`, `relBottom=1`, изображение 1024×100 → `crop=1022:100:2:0`;
  - ошибки (`!ok`): `cropMode=weird` (сообщение содержит «Неизвестный способ обрезки»), отсутствует любой из `rel*`, `relLeft=-0.1`, `relLeft=0.5/relRight=0.5`, `relLeft=0.6/relRight=0.5`, `relRight=1.1`, `relBottom=0.9` при `relTop=0.95`, неизвестные размеры `width=0/height=0` (сообщение содержит «размеры»), 40000×100 с `relLeft=0.5,relRight=0.6` (x=20000 > 16384), 20000×100 с `0..0.9` (width=18000 > 16384), 100×20000 с `relTop=0,relBottom=0.9` (height > 16384);
  - `buildImageCropArgs` при ошибке `relative` возвращает пустой список.
- [ ] **Шаг 2: Запустить `test_operations` и убедиться, что новые проверки падают** (старый код не знает `cropMode`).
- [ ] **Шаг 3: Реализовать `resolveCropRect` и перевести на него `resolveCrop`/`buildImageCropArgs`**:
  - `cropMode` из `values`; пусто → `pixels`; `pixels|manual` — прежние `readRequiredPositive`/`readIntChecked`, проверка `x+width <= info.width`, `y+height <= info.height` при положительных размерах;
  - `relative` — проверить конечность и `0..1` каждого края, строгие неравенства без допуска, положительные `info.width/height` (иначе «Не удалось определить размеры изображения для пропорциональной обрезки.»); `x0=clamp(qRound64(relLeft*W),0,W-1)`, `x1=clamp(qRound64(relRight*W),x0+1,W)`, аналогично `y0/y1`, `w=x1-x0`, `h=y1-y0`; затем проверить `x,y <= 16384`, `1 <= w,h <= 16384`;
  - `buildImageCropArgs`: при ошибке хелпера `return {}`; иначе `crop=%1:%2:%3:%4` по `rect.width/height/x/y`;
  - `resolveCrop`: расширение через `sameExtOrError`, затем хелпер, `outputExt=ext`, `suffix="_cropped"`.
- [ ] **Шаг 4: Добавить интеграционный тест `relativeCropBatch` в `tests/test_runner.cpp`**:
  - в `initTestCase` сгенерировать `small.jpg` 64×48 (`color=c=blue:s=64x48`);
  - новый слот: скопировать `icon.jpg` (128×96) и `small.jpg` (64×48) во временную папку, запомнить байты оригиналов; `planBatch` для двух `makeRequest(..., "image_crop", V({{"cropMode","relative"},{"relLeft","0.25"},{"relTop","0.25"},{"relRight","0.75"},{"relBottom","0.75"}}))`; оба `planOk`; запустить `JobRunner`; `batchFinished(2,0,0)`; `icon_cropped.jpg` 64×48 и `small_cropped.jpg` 32×24; оригиналы побайтно равны; `tempFiles(dir)` пуст.
- [ ] **Шаг 5: Запустить `test_operations` и `test_runner` — все проверки проходят.**
- [ ] **Шаг 6: Коммит:** `git add src/core/OperationBuilders.cpp src/core/OperationCatalog.cpp tests/test_operations.cpp tests/test_runner.cpp && git commit -m "feat: add relative crop modes to core"` (после `git diff`).

---

### Task 2: `CropEditor` и загрузка превью

**Файлы:**
- Создать: `src/ui/CropEditor.h`, `src/ui/CropEditor.cpp`
- Изменить: `CMakeLists.txt` (добавить файлы в `ffmpeg_ui`), `tests/test_gui.cpp`
- Тест: `tests/test_gui.cpp`

**Интерфейсы:**
```cpp
namespace ui {
class CropEditor : public QWidget {
    Q_OBJECT
public:
    explicit CropEditor(QWidget* parent = nullptr);
    void setPreview(const QImage& image, const QSize& sourceSize);
    void setError(const QString& error);
    bool hasPreview() const;
    QSize sourceSize() const;
    QRect cropRect() const;
    QRectF displayedImageRect() const; // область изображения в координатах виджета
    void setCropRect(const QRect& rect);
    void resetCrop();
    void setAspectRatio(double ratio); // <=0 — свободно
    double aspectRatio() const;
signals:
    void cropRectChanged(const QRect& rect);
};
QImage loadCropPreviewImage(const QString& path, const QString& ffmpegPath,
                            const QSize& expectedSize, QString* error);
}
```
- `objectName = "cropEditor"`, `setFocusPolicy(Qt::StrongFocus)`, `setMouseTracking(true)`, `setMinimumHeight(280)`, `setMaximumHeight(320)`, `setAccessibleName("Область обрезки изображения")`.
- `setPreview` сохраняет `QPixmap` и `sourceSize`, сбрасывает пропорции в свободные и ставит полную рамку `x=0,y=0,w=min(W,16384),h=min(H,16384)`; `setError` снимает превью; `setCropRect` нормализует к целым px в допустимых пределах 1..min(размер,16384), `x/y` 0..16384, испускает `cropRectChanged` только при изменении.

- [ ] **Шаг 1: Написать падающие GUI-тесты** (новые слоты `cropEditorInteraction`, `cropEditorAspectLimits`, `cropPreviewLoading`):
  - `cropEditorInteraction`: `CropEditor` 400×300, `setPreview(QImage(128,96,Format_RGB32), QSize(128,96))`; `cropRect()==QRect(0,0,128,96)`; `setCropRect({10,5,60,40})`; клавиши: Right → `{11,5,60,40}`, Down → `{11,6,60,40}`, Shift+Right → `{11,6,61,40}`, Shift+Up → `{11,6,61,39}`; Shift+Left/Up до 1×1 не дают размер <1;
  - мышь: вычислить экранные точки через `displayedImageRect()`; перетащить рамку из `{10,5,60,40}` на +10,+5 → `{20,10,60,40}`; за ручку BR из края (80,50) в (100,70) → `{20,10,80,60}`; клик вне рамки без движения не меняет `cropRect()`; протяжка от ячейки (2,2) до (50,40) вне рамки создаёт `{2,2,49,39}`;
  - `cropEditorAspectLimits`: на 128×96 `setCropRect({20,10,40,30})`, `setAspectRatio(1.0)` → `{25,10,30,30}`; `setAspectRatio(0)` не меняет; `setAspectRatio(4.0/3.0)` на полной рамке сохраняет `{0,0,128,96}`; Shift+Right при 1:1 с `{25,10,30,30}` → `{25,10,31,31}`; миниатюра 1×1 при `setAspectRatio(16.0/9.0)` остаётся `{0,0,1,1}`; на источнике 20000×100 `resetCrop()` → `{0,0,16384,100}`, `setCropRect({17000,0,1000,100})` → `{16384,0,1000,100}`, `setCropRect({-5,-5,1000,1000})` на 128×96 → `{0,0,128,96}`;
  - `cropPreviewLoading` (в `initTestCase` при необходимости генерировать фикстуры через `generateFixture`): `loadCropPreviewImage(icon.jpg, ffmpeg, {128,96})` → не null, размер 128×96; PCX 128×96 → не null 128×96 (ffmpeg-резерв); PNG 2000×1000 → 1600×800; `icon.jpg` с ожиданием `{64,64}` → null и непустая ошибка; битый файл → null и непустая ошибка.
- [ ] **Шаг 2: Убедиться, что тесты не собираются/падают** (класса ещё нет).
- [ ] **Шаг 3: Реализовать `CropEditor`:**
  - отрисовка: фон/рамка из `palette()` (обе темы), изображение вписывается в `rect().adjusted(12,12,-12,-12)` с центрированием и масштабированием (маленькие можно увеличивать); затемнение вокруг рамки, акцентная рамка, 8 квадратных ручек, сетка третей; при фокусе — видимая рамка фокуса; при ошибке — текст ошибки по центру;
  - `displayedImageRect()` и преобразования экран↔исходные края/ячейки; курсоры: `SizeFDiagCursor` (TL/BR), `SizeBDiagCursor` (TR/BL), `SizeHorCursor` (L/R), `SizeVerCursor` (T/B), `SizeAllCursor` внутри рамки, `CrossCursor` по изображению вне рамки;
  - мышь: перетаскивание внутри — перенос; за ручку — изменение с закреплённой противоположной стороной/углом; протяжка вне рамки — новая рамка; при выбранной пропорции ручки сохраняют соотношение (углы — противоположный угол, стороны — противоположная сторона и центрирование по перпендикулярной оси), создание — вписанная пропорциональная рамка от угла начала; клик без движения рамку не меняет; все результаты нормализуются;
  - клавиатура: стрелки без модификаторов двигают на 1 px в пределах изображения/16384; Shift+стрелки меняют размер на 1 px с опорой в левом верхнем углу (вправо/вниз больше, влево/вверх меньше; минимум 1×1, максимум — границы и 16384; при пропорции размеры согласуются через `qRound`); остальные клавиши, включая Tab, не перехватывать;
  - `setAspectRatio(>0)`: вписать в текущую рамку наибольший прямоугольник с соотношением, центрируя и сдвигая в границы; `0` — оставить геометрию;
  - `loadCropPreviewImage`: при положительном `expectedSize` и совпадении `QImageReader::size()` с ожидаемым декодировать с `setScaledSize` (длинная сторона ≤1600, меньшие не увеличивать); иначе или при ошибке Qt — ffmpeg `-v error -nostdin -i <path> -frames:v 1 -f image2pipe -vcodec png -`, таймаут 10 с с `kill()`/ожиданием, проверить размеры полученного PNG против `expectedSize` (несовпадение — ошибка), затем уменьшить до ≤1600; ошибки понятные, `// shortcut: sync preview decode on UI thread, move to worker if large files cause noticeable stalls.`
- [ ] **Шаг 4: Запустить `test_gui` (offscreen) — новые и прежние проверки проходят.**
- [ ] **Шаг 5: Коммит:** `git add src/ui/CropEditor.h src/ui/CropEditor.cpp CMakeLists.txt tests/test_gui.cpp && git commit -m "feat: add crop editor widget and preview loader"`.

---

### Task 3: Интеграция режимов и редактора в `ActionForm`

**Файлы:**
- Изменить: `src/ui/ActionForm.h`, `src/ui/ActionForm.cpp`
- Тест: `tests/test_gui.cpp`

**Интерфейсы:**
- Публичные методы `ActionForm` не меняются.
- `values()` для `image_crop` добавляет `cropMode` (`pixels`/`relative`/`manual`); `pixels` переопределяет `width/height/x/y` пикселями рамки и не отдаёт их без превью; `relative` отдаёт только `relLeft/relTop/relRight/relBottom` как `QString::number(v, 'f', 12)` (`x/W`, `y/H`, `(x+w)/W`, `(y+h)/H`) и только при готовом превью; `manual` — четыре поля как раньше.
- Раскладка `image_crop`: селектор `field_cropMode` (пункты и `itemData` по таблице дизайна; дефолт по числу файлов), `cropModeHint`, `cropVisualFields` (`cropPreviewLabel`, `CropEditor`, `cropAspectCombo` с «Свободно»/«Исходное»/1:1/4:3/3:2/16:9/9:16, `cropResetButton`, `cropInfoLabel`) и `cropManualFields` (общий построитель полей, включая `sizeFieldsRow`).

- [ ] **Шаг 1: Написать падающие GUI-тесты** (новые слоты; `initTestCase` дополнительно генерирует `small.jpg` 64×48):
  - `cropSingleVisualModesAndRun`: один `icon.jpg`; после открытия «обрезать»: 2 пункта в порядке «Рамка на превью»/«Ручной ввод (пиксели)», дефолт 0, `field_cropMode`; `cropVisualFields` видим, `cropManualFields` скрыт, `field_width` не видим; `CropEditor` в фокусе; `cropPreviewLabel` содержит имя файла и `128×96 px`; `commandPreview` содержит `crop=128:96:0:0`; `Tab`: редактор → `cropAspectCombo` → `cropResetButton` → `resultNameEdit`; `setBusy(true)` блокирует селектор/редактор/кнопку выполнения, `setBusy(false)` возвращает; выбор «1:1» даёт рамку 96×96 (x=16), `cropInfoLabel` содержит `96×96 px`, команда `crop=96:96:16:0`; «Сбросить» возвращает «Свободно», полную рамку 128×96 и `crop=128:96:0:0`;
    - мышь: перетащить ручку/рамку (через `displayedImageRect()`) → меняются `cropEditor->cropRect()`, `cropInfoLabel` (`Ш×В px`) и `commandPreview` (`crop=...`); клавиши Right/Down/Shift+Right/Shift+Up меняют рамку;
    - переключиться в ручной ввод: видимы `cropManualFields`/`field_width`..`field_y`, скрыт визуальный блок, поля содержат текущие пиксели; очистить `field_width` → `validate(&error)==false`, ошибка содержит «Ширина»; ввести 30/20/5/7 → переключиться в «Рамка на превью» → рамка `{5,7,30,20}`, команда `crop=30:20:5:7`; `Ctrl+Enter` из `CropEditor` запускает обрезку: `icon_cropped.jpg` 30×20, оригинал не изменён, временных файлов нет; `Esc` из `CropEditor` возвращает к списку действий с фокусом на фильтре;
  - `cropBatchModesAndRelativeRun` (три независимых окна/временные папки для wide=128×96 и small=64×48):
    - ручной по умолчанию: 3 пункта «Рамка: одинаковые пиксели»/«Рамка: пропорционально»/«Ручной ввод (пиксели)», дефолт 2, визуальный блок скрыт, `CropEditor` без превью, `cropPreviewLabel` пуст; `Tab` из `field_width`: `field_height` → `field_x` → `field_y` → `formBackButton`; ввод 30×20 → `Ctrl+Enter` даёт два файла 30×20, оригиналы не изменены;
    - «пропорционально»: переключение на пункт 1 показывает превью первого файла (`hasPreview()`, подпись с именем wide и `128×96 px`), подсказка изменилась; установить рамку `{0,0,64,48}` → команда первого файла `crop=64:48:0:0`; `Ctrl+Enter` из редактора → wide 64×48, small 32×24; оригиналы не изменены, временных файлов нет; `cropInfoLabel` содержит проценты (`50%`);
    - «одинаковые пиксели»: пункт 0 показывает те же элементы; рамка `{64,0,64,48}` → команда `crop=64:48:64:0`; запуск → `batchFinished(1,1,0)`: wide 64×48 создан, small нет (ошибка выхода за ширину), оригиналы не изменены;
  - `cropPreviewUnavailableManualFallback`: прямой `ActionForm` с `MediaInfo` файла `icon.jpg`, но `width=0,height=0`: дефолтный визуальный режим показывает ошибку в `cropEditor`/`cropPreviewLabel`, `commandPreview` начинается с «Ошибка:», `validate()` false с упоминанием превью/ручного ввода; переключение в ручной режим и ввод 30×20 делают `validate()` успешным и команду `crop=30:20:0:0`.
- [ ] **Шаг 2: Запустить `test_gui` — новые слоты падают.**
- [ ] **Шаг 3: Реализовать в `ActionForm`:**
  - вынести общий цикл полей в `addFieldRows(QFormLayout*, QWidget*, fields)` (поведение других действий не менять); для `image_crop` строить особый блок в `rebuildFields()`;
  - загрузка превью ленивая (`ensureCropPreviewLoaded`): при открытии только если активный режим визуальный; при переключении ручной→визуальный; кэшировать успех/ошибку до пересоздания формы; успех → `CropEditor::setPreview`, ошибка/неизвестные размеры → `setError`, текст в `cropPreviewLabel`, `cropInfoLabel` без геометрии; `commandPreview` при отсутствии превью в визуальном режиме = «Ошибка: …»; `validate()` пропускает ручные поля в визуальных режимах, без превью возвращает ошибку с предложением ручного ввода;
  - переключение: визуальный→ручной переносит текущую рамку в поля (для `relative` — пиксели первого файла); ручной→визуальный применяет поля, только если они валидны (целые, пределы, помещаются в первый файл), иначе оставляет последнюю рамку; `pixels`↔`relative` сохраняет рамку; при переключении обновлять видимость, подсказку (`cropModeHint`), подпись, информацию, команду, статус при ошибке и испускать `valuesChanged()`;
  - подписи: `cropPreviewLabel` = «Превью: <имя>[(первый файл)] · <W>×<H> px» или текст ошибки; `cropInfoLabel` = `Ш×В px · X <x>, Y <y>` (в `relative` дополнительно проценты `Ширина% × Высота% · X <x>%, Y <y>%`); пропорции «Исходное» = `W/H` первого файла; «Сбросить» ставит «Свободно» и полную рамку;
  - обработчики `cropRectChanged`, `currentIndexChanged` селекторов, кнопки сброса вызывают `onFieldEdited()` (живой предпросмотр, перепроверка показанной ошибки, `valuesChanged`); `Ctrl+Enter`/`Esc` работают из `CropEditor` и элементов селектора/пропорций через `eventFilter`;
  - `focusFirstField`: в визуальном режиме с превью — `CropEditor`, иначе селектор; ручной — `field_width`; `setBusy`/`applyBusyState` блокируют селектор, визуальный блок, редактор, пропорции/сброс и ручные поля; `Tab`-порядок для `image_crop`: `outputResetButton`(если есть) → `outputBrowseButton` → `field_cropMode` → [визуальный блок: редактор → пропорции → сброс; ручной: width → height → x → y] → `resultNameEdit`(если есть) → `formBackButton` → `formSubmitButton` (скрытые/недоступные пропускаются Qt).
- [ ] **Шаг 4: Запустить `test_gui` — новые и все прежние GUI-тесты проходят.**
- [ ] **Шаг 5: Коммит:** `git add src/ui/ActionForm.h src/ui/ActionForm.cpp tests/test_gui.cpp && git commit -m "feat: add visual crop modes to action form"`.

---

### Task 4: Версия 0.3.0, поставка в `dist/0.3.0/`, документация и проверка

**Файлы:**
- Изменить: `CMakeLists.txt`, `src/main.cpp`, `src/ui/MainWindow.cpp`
- Изменить: `scripts/package.ps1`, `packaging/installer.iss`, `packaging/README.txt`
- Изменить: `README.md`, `SPEC.md`, `PLAN.md`, `CHANGELOG.md`
- Добавить в коммит: `docs/superpowers/specs/2026-12-21-visual-crop-design.md`, `docs/superpowers/plans/2026-12-21-visual-crop.md`

- [ ] **Шаг 1: Поднять версию до 0.3.0**: `project(... VERSION 0.3.0)`, `setApplicationVersion("0.3.0")`, заголовок окна `FFmpeg Manager 0.3.0`, первая строка `packaging/README.txt`.
- [ ] **Шаг 2: Перевести упаковку на `dist/<версия>/`**:
  - `scripts/package.ps1`: `$version='0.3.0'`; `$versionDir = Join-Path $distDir $version`; `$stageDir = Join-Path $versionDir $packageName`; zip и setup создавать в `$versionDir`, создать каталог заранее, старые файлы в `dist/` не удалять/не перемещать;
  - `packaging/installer.iss`: `MyAppVersion "0.3.0"`, `PackageDir "..\dist\0.3.0\FFmpegManager-0.3.0-win64"`, `OutputDir=..\dist\0.3.0`, `OutputBaseFilename=FFmpegManager-0.3.0-win64-setup`.
- [ ] **Шаг 3: Обновить документацию**:
  - `README.md`: версия 0.3.0, раздел про обрезку (режимы и дефолты для 1/нескольких файлов, управление рамкой мышью/клавиатурой, ручной ввод), новые пути артефактов и примечание о старых сборках, актуальные команды проверки;
  - `SPEC.md`: §6 форма (`ActionForm` — новая раскладка/клавиатура), §8 `image_crop` (режимы, значения, расчёт relative, превью), §12 поставка (`dist/0.3.0/...`), §16 фактические результаты 0.3.0 (тесты, размеры файлов, установка/удаление; старые замеры 0.2.0 сохранить как историю), §17 версия 0.3.0;
  - `PLAN.md`: добавить задачу 0.3.0 с выполненными шагами; `CHANGELOG.md`: запись 0.3.0 (визуальная обрезка, режимы, `dist/<версия>/`).
- [ ] **Шаг 4: Полная сборка и тесты:** `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1` — ctest 6/6 (все слоты, включая новые), устранить предупреждения/падения.
- [ ] **Шаг 5: Упаковка:** зафиксировать список/хэши старых файлов `dist/`; `scripts/package.ps1 -SkipBuild`; проверить наличие только новых `dist/0.3.0/FFmpegManager-0.3.0-win64/`, `...-portable.zip`, `...-setup.exe`, неизменность старых артефактов, наличие Qt DLL/плагинов и `README.txt`.
- [ ] **Шаг 6: Проверка поставки:** установить `dist/0.3.0/FFmpegManager-0.3.0-win64-setup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART` без прав администратора; проверить файлы в `%LOCALAPPDATA%\Programs\FFmpegManager`, ярлык, 39 разделов `SystemFileAssociations\<ext>\shell\FFmpegManager`, запуск установленного exe (заголовок «FFmpeg Manager 0.3.0»); удалить штатным деинсталлятором и проверить отсутствие файлов/ярлыка/разделов; запустить портативный exe из `dist/0.3.0/FFmpegManager-0.3.0-win64/` и проверить заголовок и кусок функциональности (открыть «Обрезать изображение» на тестовом изображении). Учесть возможный старый запущенный процесс из `dist/FFmpegManager-0.1.0-win64` (не убивать чужой процесс; при необходимости изолировать single-instance через временный `USERNAME`).
- [ ] **Шаг 7: Внести фактические результаты проверки в `SPEC.md` §16, проверить `git diff`, закоммитить** явным списком файлов: `git commit -m "chore: release 0.3.0"`.
- [ ] **Шаг 8: Итог:** `git status --short`, ветка `main`, список коммитов; в отчёте — тесты, пути артефактов, результаты установки/удаления, оставшиеся несвязанные untracked-файлы (`AGENTS.md`, `opencode.jsonc`) не трогать.
