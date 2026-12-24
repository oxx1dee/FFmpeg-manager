# FFmpeg Manager Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Выпустить первую версию (0.1.0) минималистичного менеджера ffmpeg на C++/Qt 6 Widgets для Windows 10/11 x64 с пакетной обработкой, ручным режимом, управлением с клавиатуры, пунктом контекстного меню проводника, установщиком и портативным архивом.

**Architecture:** Статическая библиотека `ffmpeg_core` (поиск ffmpeg/ffprobe, зондирование, каталог операций, сборка аргументов, именование, разбор прогресса, `JobRunner` на `QProcess`, настройки, реестровая оболочка) не зависит от Widgets. GUI (`ffmpeg_ui`) использует только её интерфейсы. `main.cpp` добавляет единственный экземпляр через `QLocalServer` и служебные флаги `--install-shell`/`--uninstall-shell`. Сборка CMake + Ninja + MinGW 13.1 (Qt 6.8.3), тесты Qt Test, упаковка `windeployqt`, zip и Inno Setup.

**Tech Stack:** C++20, Qt 6.8.3 (Core, Network, Widgets, Test), CMake 3.x, Ninja, MinGW 13.1, Inno Setup 6, PowerShell.

**Spec:** `SPEC.md`

## Global Constraints

- Windows 10/11 x64 — цель первой версии; код вне `src/platform` и `main.cpp` не использует Windows API; `#ifdef Q_OS_WIN` допустим только в слое платформы и мелких UI-деталях.
- Qt 6.8.3 Widgets, без WebView/браузера; динамическая компоновка Qt; C++20.
- ffmpeg не встраивается и не скачивается; аргументы передаются в `QProcess` списком, без командной оболочки.
- Оригиналы не перезаписываются; результат — временный файл в целевой папке, затем переименование; при ошибке/отмене временный файл удаляется.
- Интерфейс на русском языке; тёмная тема по умолчанию, светлая переключателем; системная рамка окна.
- Весь функционал доступен с клавиатуры и мышью; фокус визуально виден.
- Пакет обрабатывается последовательно; ошибка одного файла не останавливает остальные.
- Пункт контекстного меню — классический реестровый механизм `HKCU` (как Git for Windows).
- Тесты: Qt Test; интеграционные тесты запускают реальный ffmpeg; финальные цифры запуска/памяти замеряются на этой машине.
- Git: коммиты Conventional Commits, только относящиеся к задаче файлы; без push; ветка `feat/ffmpeg-manager-mvp`.
- Документы `SPEC.md` и `PLAN.md` обновляются по ходу работы.

## Review Focus

- Пути с пробелами, кириллицей, кавычками и ведущим дефисом: `QProcess` получает аргументы списком; подстановки `{input}`/`{output}` не ломают токены; временные и итоговые имена корректны.
- Конфликты имён в пакете и при повторном запуске: второй `icon.png` становится `icon (2).png`, никто не перезаписывается, зарезервированные имена пакета учитываются.
- Отмена и ошибки: `Esc`/`Ctrl+Esc` завершают ffmpeg, временный файл удаляется, оставшиеся файлы помечаются «Отменено», пакет не зависает.
- Смешанный или нечитаемый пакет: показываются только общие операции и ручной режим; битый файл не ломает загрузку остальных.
- Отсутствие ffmpeg/ffprobe: понятное предупреждение и путь в настройках; приложение не падает и не зависает.
- Ручной режим: пустые аргументы, отсутствие `{input}`/`{output}`, лишние кавычки, недопустимое расширение — понятная ошибка до запуска.
- Фокус и клавиатура: после загрузки файлов фокус в фильтре действий; `Enter` не запускает случайное действие; `Ctrl+Enter` в многострочном поле не вставляет перевод строки; `Esc` не закрывает окно во время ввода.

---

### Task 1: Каркас проекта, CMake, базовые утилиты ядра

**Files:**
- Create: `CMakeLists.txt`, `src/core/OutputNaming.h/.cpp`, `src/core/ProgressParser.h/.cpp`, `src/core/TimeUtils.h/.cpp`, `tests/CMakeLists.txt`, `tests/test_core_utils.cpp`
- Test: `tests/test_core_utils.cpp`

**Interfaces:**
- Produces: `namespace core { struct TimeParts; bool parseTime(const QString&, double* seconds); QString formatDuration(double seconds); }`
- Produces: `namespace core { QString normalizeExt(const QString&); bool isValidExt(const QString&); bool isValidFileName(const QString&, QString* error); QString uniqueFilePath(const QString& dir, const QString& base, const QString& ext, const QString& suffix, QSet<QString>* reserved); QString uniqueCustomFilePath(const QString& dir, const QString& requestedName, const QString& ext, bool* ok, QString* error, QSet<QString>* reserved); QString tempOutputPath(const QString& dir, const QString& ext); }`
- Produces: `namespace core { class ProgressParser { public: struct Update { bool hasTime=false; double seconds=0; bool ended=false; }; Update feedLine(const QString& line); void reset(); }; }`

- [x] **Step 1:** Создать `CMakeLists.txt` (C++20, `AUTOMOC`, `ffmpeg_core` STATIC, `tests/` при `BUILD_TESTING`), `.gitignore`, `tests/CMakeLists.txt`; написать падающие тесты `test_core_utils.cpp` на именование (`icon.jpg`→`icon.png`; png→png суффикс `_png`; коллизии `icon (2).png`; кириллица; запрет `CON`, `a/b`, пустого имени), `parseTime` (`5`, `01:02`, `1:02:03.5`, отказ `abc`, `-1`), `formatDuration`, `ProgressParser` (`out_time_us`, `out_time_ms`, `progress=end`, мусор).
- [x] **Step 2:** Собрать и убедиться, что тесты падают (нет реализаций).
- [x] **Step 3:** Реализовать `TimeUtils`, `OutputNaming`, `ProgressParser`; подключить тесты в CTest.
- [x] **Step 4:** `scripts/build.ps1` (поиск Qt/CMake/Ninja/MinGW, конфигурация, сборка, `ctest --output-on-failure`), запустить — все тесты Task 1 зелёные.
- [x] **Step 5:** Коммит `chore: scaffold cmake project and core utilities` (включая SPEC.md, PLAN.md, .gitignore).

### Task 2: Поиск ffmpeg/ffprobe и зондирование медиа

**Files:**
- Create: `src/core/FfmpegLocator.h/.cpp`, `src/core/MediaProbe.h/.cpp`
- Test: `tests/test_media.cpp`

**Interfaces:**
- Produces: `struct FfmpegInfo { bool valid=false; QString ffmpegPath; QString ffprobePath; QString version; QString error; }; FfmpegInfo locateFfmpeg(const QString& configuredPath = {});`
- Produces: `enum class MediaKind { Image, Video, Audio, Unknown }; struct MediaInfo { QString path; QString ext; MediaKind kind=MediaKind::Unknown; double durationSec=0; int width=0; int height=0; qint64 sizeBytes=0; bool readable=false; QString error; }; MediaInfo probeMedia(const FfmpegInfo& ffmpeg, const QString& path);`
- Produces: `QString mediaKindLabel(MediaKind kind); QString mediaSummary(const MediaInfo& info);`

- [x] **Step 1:** Тесты: `locateFfmpeg()` находит установленный ffmpeg и ffprobe, версия непустая; неверный настроенный путь не ломает поиск; `probeMedia` для сгенерированных ffmpeg изображения 128×96 (Image, width/height), видео с аудио (Video, duration>0, width/height), аудио (Audio, duration>0), битого файла (Unknown, readable=false), gif (Video).
- [x] **Step 2:** Убедиться, что тесты падают.
- [x] **Step 3:** Реализовать `FfmpegLocator` (настроенный путь → `PATH` → рядом с exe → типичные каталоги; `ffprobe` рядом с ffmpeg/в PATH; `-version`) и `MediaProbe` (`ffprobe -print_format json`, классификация по расширению и потокам, `attached_pic` игнорируется).
- [x] **Step 4:** Запустить тесты — зелёные; коммит `feat: add ffmpeg locator and media probe`.

### Task 3: Каталог операций и сборка команд

**Files:**
- Create: `src/core/Operation.h/.cpp`, `src/core/OperationCatalog.h/.cpp`, `src/core/OperationBuilders.cpp`
- Test: `tests/test_operations.cpp`

**Interfaces:**
- Produces:
  - `enum class FieldKind { Int, Double, Time, Choice, Bool, Text, FilePath };`
  - `struct FieldSpec { QString key; QString label; FieldKind kind=FieldKind::Text; QVariant defaultValue; int min=0; int max=0; bool allowEmpty=false; QString suffix; QString placeholder; QStringList choices; QString hint; };`
  - `struct ResolveContext { MediaInfo info; QVariantMap values; }; struct ResolveResult { bool ok=false; QString error; QString outputExt; QString suffix; }; struct BuildContext { QString inputPath; QString outputPath; MediaInfo info; QVariantMap values; };`
  - `struct Operation { QString id, title, description, category, keywords; QSet<MediaKind> kinds; QList<FieldSpec> fields; std::function<ResolveResult(const ResolveContext&)> resolve; std::function<QStringList(const BuildContext&)> buildArgs; };`
  - `QList<Operation> operationCatalog(); QList<Operation> applicableOperations(const QList<Operation>& catalog, const QList<MediaInfo>& files, const QString& query); QString sameExt(const MediaInfo& info); bool parsePositiveIntField(const QVariantMap& values, const QString& key, int* out, bool* wasSet); QString atempoChain(double speed); QString scaleFilter(int w, int h, bool fit, bool video); QString subtitleForOperation(const Operation& op); QString previewCommand(const QStringList& args);`
- Каталог: все операции из SPEC.md §8 (PNG/JPG/WebP/BMP/TIFF/ICO, изменить размер/обрезка/поворот изображения; MP4, WebM, сменить контейнер, обрезка/размер/FPS/поворот видео, убрать звук, GIF, кадр, склейка, замена звука, скорость; MP3/WAV/FLAC/OGG/AAC, обрезка/сжатие/нормализация/скорость звука; ручной режим). Ручной режим: `-i {input} ... {output}` добавляются при отсутствии плейсхолдеров.
- Тесты: для каждой операции каталога проверить `resolve` (расширение, суффикс, ошибки валидации) и ключевые аргументы `buildArgs`; PNG 64×64 содержит `scale=64:64` и `-frames:v 1`; ручной режим с кавычками/без плейсхолдеров/недопустимым расширением/пустыми аргументами; `applicableOperations` для одиночного изображения, смеси видео+аудио, неизвестного файла, поиска `png`, `сжать`, `mp3`; `atempoChain(4.0)` = `atempo=2.0,atempo=2.0`; `scaleFilter`.
- [x] **Step 1:** Тесты (падающие).
- [x] **Step 2:** Реализовать `Operation`, каталог и билдеры; проверить наличие кодеков в сборке (`ffmpeg -encoders`) и при необходимости скорректировать (например, `libvpx-vp9`, `libopus`, `libvorbis`).
- [x] **Step 3:** Тесты зелёные; коммит `feat: add ffmpeg operation catalog and command builders`.

### Task 4: Планирование и выполнение пакета (JobRunner)

**Files:**
- Create: `src/core/JobRunner.h/.cpp`, `src/core/JobPlanner.h/.cpp`
- Test: `tests/test_runner.cpp`

**Interfaces:**
- Produces: `struct JobRequest { MediaInfo info; const Operation* operation=nullptr; QVariantMap values; QString outputDirOverride; QString customName; }; struct PlannedJob { JobRequest request; bool planOk=false; QString planError; QString outputExt; QString finalPath; QString tempPath; QStringList args; QString commandLine; bool producesFile=true; }; QList<PlannedJob> planBatch(const QList<JobRequest>& requests, const QString& ffmpegPath, QSet<QString>* reserved = nullptr);`
- Produces: `class JobRunner : public QObject { Q_OBJECT public: explicit JobRunner(QObject* parent=nullptr); void setFfmpegPath(const QString&); bool isRunning() const; public slots: void start(const QList<PlannedJob>& jobs); void cancelCurrent(); void cancelAll(); signals: void jobStarted(int index, int total, const QString& inputName, const QString& finalPath, const QString& commandLine); void jobProgress(int index, int percent); void jobFinished(int index, int outcome, const QString& finalPath, const QString& errorText, const QString& commandLine, const QString& details); void batchFinished(int succeeded, int failed, int canceled); };` (`outcome`: 0 success, 1 failed, 2 canceled).
- [x] **Step 1:** Интеграционные тесты (падающие): PNG 64×64 из `icon.jpg` (проверка размеров через `probeMedia`, исходник не изменён, временных файлов нет); коллизия `icon (2).png`; пакет из валидного и битого файла (валидный готов, битый — ошибка, `batchFinished` 1/1/0); кириллица и пробелы в пути; ручной режим; MP3 из видео; WebM/MP4/GIF/аудио-операции smoke; ошибка команды (неверный кодек) даёт failed и не оставляет temp; `cancelAll` на длинной команде (`-f lavfi -i testsrc... -re` или ручной `-re`) даёт canceled и удаляет temp.
- [x] **Step 2:** Реализовать `planBatch` (резолв, уникальные имена с учётом `reserved`, customName только для одного файла, временный путь, аргументы) и `JobRunner` (`QProcess`, `-progress pipe:1`, разбор `out_time_us`/duration, stderr-хвост, переименование, отмена текущего/всего, последовательный запуск через `QTimer::singleShot(0, ...)`).
- [x] **Step 3:** Тесты зелёные; коммит `feat: add batch job planner and ffmpeg runner`.

### Task 5: Настройки и интеграция с проводником Windows

**Files:**
- Create: `src/core/AppSettings.h/.cpp`, `src/platform/ShellIntegration.h`, `src/platform/ShellIntegration.cpp`, `src/platform/WindowsShellIntegration.cpp`
- Test: `tests/test_shell.cpp`

**Interfaces:**
- Produces: `struct AppSettings { QString ffmpegPath; QString theme = "dark"; }; AppSettings loadSettings(); void saveSettings(const AppSettings&);`
- Produces: `QStringList supportedShellExtensions(); class ShellIntegration { public: virtual ~ShellIntegration()=default; virtual bool isSupported() const=0; virtual bool isEnabled(const QString& exePath) const=0; virtual bool enable(const QString& exePath, QString* error=nullptr)=0; virtual bool disable(QString* error=nullptr)=0; virtual QString backendName() const=0; }; std::unique_ptr<ShellIntegration> createShellIntegration();`
- Реализация: реестр через `QSettings(QString("HKEY_CURRENT_USER\\Software\\Classes\\SystemFileAssociations"), QSettings::NativeFormat)`; расширения из `supportedShellExtensions()`; для каждого `.ext`: `shell/FFmpegManager` (default «Открыть в FFmpeg Manager», `Icon`, `MultiSelectModel=Document`) и `shell/FFmpegManager/command` (default `"exe" "%1"`). `enable` идемпотентен, `disable` удаляет только ключи `FFmpegManager` и пустые `shell`/ext-ключи; статус `isEnabled` проверяет все расширения. Дополнительно тестируемая функция с произвольным корнем/форматом (`ShellRegistry` с `QSettings*`).
- [x] **Step 1:** Тесты на временном INI-хранилище: enable создаёт ключи для всех расширений с корректной командой, isEnabled=true, disable всё удаляет, isEnabled=false; повторный enable идемпотентен. `loadSettings`/`saveSettings` круглятся через временный INI (передавая `QSettings*`).
- [x] **Step 2:** Реализовать; тесты зелёные; коммит `feat: add settings and windows explorer context menu integration`.

### Task 6: Интерфейс (темы, MainWindow, ActionForm, ProgressPanel, диалоги) и приложение

**Files:**
- Create: `src/ui/Theme.h/.cpp`, `src/ui/ActionForm.h/.cpp`, `src/ui/ProgressPanel.h/.cpp`, `src/ui/SettingsDialog.h/.cpp`, `src/ui/MainWindow.h/.cpp`, `src/app/SingleInstance.h/.cpp`, `src/app/AppController.h/.cpp`, `src/main.cpp`
- Test: `tests/test_gui.cpp` (где возможно, offscreen с реальным ffmpeg)
- [x] **Step 1:** Реализовать тему (`applyTheme(QApplication&, bool dark)`), `ActionForm` (динамические поля, `values()`, `validate(QString* error)`, `setEnabled`, сигналы изменений, FilePath с «Обзор…»), `ProgressPanel` (строки по числу файлов, статусы, прогресс, сворачивание, кнопки отмена/открыть/подробнее, сигналы), `SettingsDialog` (ffmpeg путь + обзор + проверка, тема, чекбокс контекстного меню), `MainWindow` (весь сценарий из SPEC.md §6–§7, drag&drop, вставка из буфера, `QStackedWidget` действия/форма, вывод, запуск через `JobRunner`, горячие клавиши, справка F1, открытие папки, подробности ошибки).
- [x] **Step 2:** Реализовать `SingleInstance` (`QLocalServer`/`QLocalSocket`, UTF-8 строки путей, показ окна при пустом сообщении), `main.cpp` (флаги `--install-shell`, `--uninstall-shell`, файлы из argv, один экземпляр), `AppController` для связи.
- [x] **Step 3:** Собрать, запустить GUI-тест (offscreen: клавиатурный сценарий `icon.jpg` → фильтр `png` → Enter → поля 64×64 → Ctrl+Enter → ожидание `batchFinished` → проверка `icon.png` 64×64; переключение темы; применимость ручного режима к битому файлу) и ручной smoke-запуск.
- [x] **Step 4:** Коммит `feat: build qt widgets interface and app wiring`.

### Task 7: Сборка поставки, установщик, проверка и документация

**Files:**
- Create: `scripts/build.ps1`, `scripts/package.ps1`, `packaging/installer.iss`, `README.md`
- [x] **Step 1:** Release-сборка, тесты, `windeployqt` (+ MinGW runtime DLL), портативный zip, запуск портативного exe на этой машине.
- [x] **Step 2:** Установить Inno Setup (`winget install JRSoftware.InnoSetup`), собрать `packaging/installer.iss` (per-user, `{autopf}\FFmpegManager`, ярлык, задача `contextmenu`, `[Run]` `--install-shell`, `[UninstallRun]` `--uninstall-shell`), получить `dist/FFmpegManager-0.1.0-win64-setup.exe`.
- [x] **Step 3:** Проверить установку/удаление в тихом режиме, наличие ярлыка и ключей реестра после установки и их отсутствие после удаления; проверить портативный запуск.
- [x] **Step 4:** Замерить холодный запуск и память в покое на этой машине; записать цифры в README/отчёт; проверить сценарий `icon.jpg`→`icon.png` 64×64, пакет, клавиатурные сокращения, темы, настройки.
- [x] **Step 5:** README (возможности, установка, клавиатура, ручной режим, ограничения, сборка); обновить SPEC.md/PLAN.md (отметки, факты); коммит `chore: add packaging, installer and docs`.

### Task 8: Финальная проверка и ревью

- [x] **Step 1:** Прогнать полный набор тестов и чек-лист приёмки SPEC.md §13; `git status`, `git diff` по ветке.
- [x] **Step 2:** Свежее ревью изменений (субагент или самостоятельное по `code-reviewer.md`), исправление Critical/Important через RED→GREEN, финальный прогон тестов. Ревью нашло 2 Important (нечётные размеры для H.264; повторная подстановка `{output}` в ручном пути) — исправлено тестами RED→GREEN; 1 Minor (синхронное зондирование в UI) задокументирован как ограничение.
- [x] **Step 3:** Обновить PLAN.md, коммит финальных правок, отчёт: ветка, коммиты, тесты, замеры, отклонения/риски, незакоммиченные файлы.

### Task 9: Компактные поля ширины и высоты (после 0.1.0)

- [x] **Step 1:** Добавить GUI-тест `compactSizeFields` (RED): поля `width`/`height` одной ширины (≤110 px), на одной горизонтали, слева направо; подписи с buddy сохранены; `Tab` ведёт от ширины к высоте.
- [x] **Step 2:** В `ActionForm::rebuildFields()` выводить соседние Int-поля `width`/`height` одной строкой: короткие поля 104 px, подписи «Ширина, px» / «Высота, px», общая подсказка один раз; objectName, валидация, предпросмотр, блокировка при выполнении и `Tab`-порядок сохранены.
- [x] **Step 3:** Прогнать `scripts/build.ps1` (ctest 6/6), обновить `SPEC.md`/`PLAN.md`, закоммитить `feat: compact width and height fields`.

### Task 10: Основная ветка main и версия 0.2.0

- [x] **Step 1:** Перенести разработку в локальную ветку `main` (коммиты 0.1.0 и компактных полей), удалить локальную `feat/ffmpeg-manager-mvp`; remote не трогать (push запрещён).
- [x] **Step 2:** Присвоить текущему состоянию версию 0.2.0, синхронизировать CMake, приложение, упаковку, установщик и README; добавить `CHANGELOG.md` и правила версионирования в `SPEC.md` §17.
- [x] **Step 3:** Пересобрать `scripts/build.ps1` и `scripts/package.ps1`, проверить установщик/портативную сборку 0.2.0, обновить факты в §16, коммит `chore: release 0.2.0`.

### Task 11: Визуальная обрезка изображений и версия 0.3.0

- [x] **Step 1:** Режимы обрезки в ядре: `resolveCropRect` для `pixels`/`manual`/`relative` (независимые доли краёв, округление, пределы 0..16384/1..16384), `resolveCrop`/`buildImageCropArgs` через общий хелпер, `relative` в каталоге; тесты `test_operations`/`test_runner` (`relativeCropBatch`), коммит `feat: add relative crop modes to core`.
- [x] **Step 2:** Виджет `ui::CropEditor` (превью, затемнение, 8 ручек, сетка третей, пропорции, мышь/клавиатура, курсоры, ошибки) и `loadCropPreviewImage` (Qt с проверкой размеров, ffmpeg-резерв с таймаутом, масштаб до 1600 px); тесты `test_gui`, коммит `feat: add crop editor widget and preview loader`.
- [x] **Step 3:** Интеграция в `ActionForm`: селектор `field_cropMode` и подсказка, визуальный и ручной блоки, ленивая загрузка превью, перенос рамки между режимами, `values()`/`validate()`/предпросмотр команды, фокус и `Tab`-порядок; тесты `test_gui` (`cropSingleVisualModesAndRun`, `cropBatchModesAndRelativeRun`, `cropPreviewUnavailableManualFallback`), коммит `feat: add visual crop modes to action form`.
- [x] **Step 4:** Версия 0.3.0 во всех местах синхронизации; упаковка в `dist/0.3.0/` без переноса старых артефактов; обновить `README.md`, `SPEC.md`, `CHANGELOG.md`, `PLAN.md`; полная сборка/ctest 6/6, упаковка, проверка установки/удаления и портативного запуска; факты в `SPEC.md` §16, коммит `chore: release 0.3.0`.

### Task 12: Исправления 0.3.1 — выпадающий список, ICO 256×256, иконка

- [x] **Step 1:** RED-тесты: `test_gui::cropModeComboPopupFitsItems` (все пункты `field_cropMode` внутри viewport popup, ширина вмещает длинный текст), `test_operations::imageIcoLimits` и `test_runner::icoLargeAutoSize` (авто `scale=256:256` и реальный ICO 256×256), `test_gui::appIcon`.
- [x] **Step 2:** Исправления: `combobox-popup: 0` для `QComboBox` в QSS; в `buildImageArgs` для ICO авто 256×256 при превышении и ограничение явных размеров; ресурс `resources/resources.qrc` с `:/logo.ico`, `QApplication::setWindowIcon`/`MainWindow::setWindowIcon`, RC-ресурс `packaging/app.rc.in` с `logo/logo.ico`.
- [x] **Step 3:** Версия 0.3.1 во всех местах синхронизации, `SetupIconFile` в установщике; полная сборка/ctest 6/6, упаковка в `dist/0.3.1/` без переноса старых артефактов, проверка установки/удаления и портативного запуска; факты в `SPEC.md` §16, коммит `chore: release 0.3.1` и тег `0.3.1`.

### Task 13: Увеличение изображений и видео (0.4.0)

Дизайн: `docs/superpowers/specs/2026-12-24-upscale-design.md`; план: `docs/superpowers/plans/2026-12-24-upscale.md`.

- [x] **Step 1:** Ядро: действия `image_upscale`/`video_upscale` (`factor` ×2/×3/×4/×8/×16, `backend` «Стандартный (Lanczos)»/«libplacebo (GPU, Vulkan)»), общий разбор и проверка лимита 16384 px, сборка фильтров Lanczos/libplacebo и `mp4Tail(23)`; тесты `test_operations::upscaleActions`.
- [x] **Step 2:** `FfmpegInfo::hasLibplacebo`: разбор `ffmpeg -hide_banner -filters` по точному имени фильтра, ошибка/таймаут не влияют на валидность; тесты `test_media::locateFfmpegDetectsLibplacebo`/`filterListParsing`.
- [x] **Step 3:** UI: `ActionForm::setOperation` принимает `FfmpegInfo`, список алгоритмов фильтруется по `hasLibplacebo`, подсказка зависит от доступности; `MainWindow::openAction` передаёт `m_ffmpeg`; тесты `test_gui::upscaleFormAndKeyboardRun`/`upscaleBackendAvailability`.
- [x] **Step 4:** Интеграционные smoke-тесты `test_runner::imageUpscaleSmoke`, `videoUpscaleSmoke` (включая нечётный исходник), `libplaceboSmoke` (пропускается без фильтра); `scripts/build.ps1` — ctest 6/6.
- [x] **Step 5:** Версия 0.4.0 во всех местах синхронизации, упаковка в `dist/0.4.0/` без изменения старых артефактов, обновление `README.md`, `SPEC.md`, `CHANGELOG.md`, `PLAN.md`; факты в `SPEC.md` §16; коммит без push.
