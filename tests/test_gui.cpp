#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>
#include <thread>

#include "app/SingleInstance.h"
#include "core/AppSettings.h"
#include "core/FfmpegLocator.h"
#include "core/JobRunner.h"
#include "core/MediaProbe.h"
#include "ui/ActionForm.h"
#include "ui/CropEditor.h"
#include "ui/MainWindow.h"
#include "ui/ProgressPanel.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"

using namespace core;

namespace {

QStringList tempFiles(const QString& dir)
{
    return QDir(dir).entryList({QStringLiteral(".ffmpeg-manager-*")}, QDir::Files | QDir::Hidden);
}

QByteArray readAll(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

bool waitForSpy(QSignalSpy& spy, int minimumCount, int timeoutMs = 60000)
{
    QElapsedTimer timer;
    timer.start();
    while (spy.size() < minimumCount) {
        const int remaining = timeoutMs - static_cast<int>(timer.elapsed());
        if (remaining <= 0)
            return false;
        if (!spy.wait(remaining))
            return spy.size() >= minimumCount;
    }
    return true;
}

} // namespace

class TestGui : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void keyboardPngConversion();
    void compactSizeFields();
    void brokenFileOnlyManualAndKeyboard();
    void batchManualMixedAndDetails();
    void cancelAllViaButton();
    void cancelKeysWorkDuringBatch();
    void themeToggle();
    void settingsDialogCheck();
    void singleInstanceRoundTrip();
    void cropEditorInteraction();
    void cropEditorAspectLimits();
    void cropPreviewLoading();

private:
    QString fixturePath(const QString& name) const;
    bool generateFixture(const QString& name, const QStringList& args);
    QString copyIcon(QTemporaryDir& dir, const QString& name = QStringLiteral("icon.jpg")) const;
    MediaInfo probe(const QString& path) const;

    QTemporaryDir m_fixtureDir;
    FfmpegInfo m_ffmpeg;
    AppSettings m_originalSettings;
};

QString TestGui::fixturePath(const QString& name) const
{
    return QDir(m_fixtureDir.path()).filePath(name);
}

bool TestGui::generateFixture(const QString& name, const QStringList& args)
{
    QStringList full = args;
    full << QStringLiteral("-y") << fixturePath(name);
    QProcess proc;
    proc.start(m_ffmpeg.ffmpegPath, full);
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(60000) || proc.exitCode() != 0) {
        qWarning() << "fixture failed:" << name << proc.readAllStandardError();
        return false;
    }
    return true;
}

QString TestGui::copyIcon(QTemporaryDir& dir, const QString& name) const
{
    const QString target = QDir(dir.path()).filePath(name);
    if (!QFile::copy(fixturePath(QStringLiteral("icon.jpg")), target))
        return {};
    return target;
}

MediaInfo TestGui::probe(const QString& path) const
{
    return probeMedia(m_ffmpeg, path);
}

void TestGui::initTestCase()
{
    m_originalSettings = loadSettings();
    m_ffmpeg = locateFfmpeg();
    QVERIFY2(m_ffmpeg.valid, qPrintable(m_ffmpeg.error));
    QVERIFY(m_fixtureDir.isValid());
    QVERIFY(generateFixture(QStringLiteral("icon.jpg"),
                            {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                             QStringLiteral("testsrc=size=128x96:rate=1"), QStringLiteral("-frames:v"),
                             QStringLiteral("1")}));
    QVERIFY(generateFixture(QStringLiteral("small.jpg"),
                            {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                             QStringLiteral("color=c=blue:s=64x48"), QStringLiteral("-frames:v"),
                             QStringLiteral("1")}));
    QVERIFY(generateFixture(QStringLiteral("big.png"),
                            {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                             QStringLiteral("color=c=green:s=2000x1000"), QStringLiteral("-frames:v"),
                             QStringLiteral("1")}));
    QVERIFY(generateFixture(QStringLiteral("preview.pcx"),
                            {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                             QStringLiteral("color=c=red:s=128x96"), QStringLiteral("-frames:v"),
                             QStringLiteral("1")}));
}

void TestGui::cleanupTestCase()
{
    saveSettings(m_originalSettings);
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()))
        ui::applyTheme(*app, m_originalSettings.theme != QStringLiteral("light"));
}

void TestGui::keyboardPngConversion()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = copyIcon(dir);
    QVERIFY(!source.isEmpty());
    const QByteArray originalBytes = readAll(source);

    ui::MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(window.addFiles({source}));
    QCOMPARE(window.filePaths(), QStringList{source});
    auto* filesList = window.findChild<QListWidget*>(QStringLiteral("filesList"));
    QVERIFY(filesList);
    QCOMPARE(filesList->count(), 1);

    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("actionFilter"));
    QVERIFY(filter);
    QTRY_COMPARE(window.focusWidget(), static_cast<QWidget*>(filter));

    auto* actionList = window.findChild<QListWidget*>(QStringLiteral("actionList"));
    QVERIFY(actionList);
    QVERIFY(actionList->count() > 0);

    QTest::keyClicks(filter, QStringLiteral("png"));
    QCOMPARE(filter->text(), QStringLiteral("png"));
    QVERIFY(actionList->count() >= 1);
    int pngRow = -1;
    for (int row = 0; row < actionList->count(); ++row) {
        if (actionList->item(row)->text().contains(QStringLiteral("PNG"))) {
            pngRow = row;
            break;
        }
    }
    QVERIFY2(pngRow >= 0, "PNG action not found in filtered list");
    actionList->setCurrentRow(pngRow);

    QTest::keyClick(filter, Qt::Key_Return);
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("mainStack"));
    QVERIFY(stack);
    auto* formPage = window.findChild<QWidget*>(QStringLiteral("formPage"));
    QVERIFY(formPage);
    QCOMPARE(stack->currentWidget(), formPage);

    auto* widthEdit = window.findChild<QLineEdit*>(QStringLiteral("field_width"));
    auto* heightEdit = window.findChild<QLineEdit*>(QStringLiteral("field_height"));
    QVERIFY(widthEdit);
    QVERIFY(heightEdit);
    QTRY_COMPARE(window.focusWidget(), static_cast<QWidget*>(widthEdit));

    widthEdit->setText(QStringLiteral("64"));
    heightEdit->setText(QStringLiteral("64"));

    auto* preview = window.findChild<QLabel*>(QStringLiteral("commandPreview"));
    QVERIFY(preview);
    QVERIFY(preview->text().contains(QStringLiteral("ffmpeg")));
    QVERIFY(preview->text().contains(QStringLiteral("scale=64:64")));

    QSignalSpy batchSpy(&window, &ui::MainWindow::batchFinished);
    QTest::keyClick(widthEdit, Qt::Key_Return, Qt::ControlModifier);
    QVERIFY(waitForSpy(batchSpy, 1, 30000));
    QCOMPARE(batchSpy.count(), 1);
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);

    const QString output = dir.filePath(QStringLiteral("icon.png"));
    QVERIFY2(QFileInfo::exists(output), qPrintable(output));
    const MediaInfo outputInfo = probe(output);
    QVERIFY(outputInfo.readable);
    QCOMPARE(outputInfo.width, 64);
    QCOMPARE(outputInfo.height, 64);
    QCOMPARE(readAll(source), originalBytes);
    QVERIFY(tempFiles(dir.path()).isEmpty());

    auto* progress = window.findChild<ui::ProgressPanel*>(QStringLiteral("progressPanel"));
    QVERIFY(progress);
    QVERIFY(progress->isVisible());
    QCOMPARE(progress->rowCount(), 1);
    QCOMPARE(progress->rowInfo(0).outcome, 0);
    QCOMPARE(progress->rowInfo(0).finalPath, output);
    QVERIFY(progress->summaryText().contains(QStringLiteral("Готово: 1")));
    QCOMPARE(progress->firstSuccessfulFinalPath(), output);

    // Form is available again after the batch finishes.
    auto* form = window.findChild<ui::ActionForm*>(QStringLiteral("actionForm"));
    QVERIFY(form);
    QVERIFY(widthEdit->isEnabled());
    QVERIFY(form->findChild<QPushButton*>(QStringLiteral("formSubmitButton"))->isEnabled());

    // Esc from the form returns to the actions list and focuses the filter.
    QTest::keyClick(widthEdit, Qt::Key_Escape);
    auto* actionsPage = window.findChild<QWidget*>(QStringLiteral("actionsPage"));
    QVERIFY(actionsPage);
    QCOMPARE(stack->currentWidget(), actionsPage);
    QTRY_COMPARE(window.focusWidget(), static_cast<QWidget*>(filter));

    // Delete removes the selected file and hides the stale progress panel.
    filesList->setCurrentRow(0);
    filesList->setFocus();
    QTest::keyClick(filesList, Qt::Key_Delete);
    QVERIFY(window.filePaths().isEmpty());
    QCOMPARE(filesList->count(), 0);
    QVERIFY(!progress->isVisible());
}

void TestGui::compactSizeFields()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = copyIcon(dir);
    QVERIFY(!source.isEmpty());

    ui::MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.addFiles({source}));

    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("actionFilter"));
    QVERIFY(filter);
    filter->setText(QStringLiteral("png"));
    auto* actionList = window.findChild<QListWidget*>(QStringLiteral("actionList"));
    QVERIFY(actionList);
    int pngRow = -1;
    for (int row = 0; row < actionList->count(); ++row) {
        if (actionList->item(row)->text().contains(QStringLiteral("PNG"))) {
            pngRow = row;
            break;
        }
    }
    QVERIFY(pngRow >= 0);
    actionList->setCurrentRow(pngRow);
    QTest::keyClick(filter, Qt::Key_Return);

    auto* widthEdit = window.findChild<QLineEdit*>(QStringLiteral("field_width"));
    auto* heightEdit = window.findChild<QLineEdit*>(QStringLiteral("field_height"));
    QVERIFY(widthEdit);
    QVERIFY(heightEdit);

    QCOMPARE(widthEdit->width(), heightEdit->width());
    QVERIFY2(widthEdit->width() <= 110, qPrintable(QString::number(widthEdit->width())));
    const QPoint widthPos = widthEdit->mapTo(&window, QPoint(0, 0));
    const QPoint heightPos = heightEdit->mapTo(&window, QPoint(0, 0));
    QCOMPARE(widthPos.y(), heightPos.y());
    QVERIFY(widthPos.x() + widthEdit->width() < heightPos.x());

    bool widthLabelFound = false;
    bool heightLabelFound = false;
    const QList<QLabel*> labels = window.findChildren<QLabel*>();
    for (QLabel* label : labels) {
        if (label->text() == QStringLiteral("Ширина, px")) {
            QCOMPARE(label->buddy(), static_cast<QWidget*>(widthEdit));
            widthLabelFound = true;
        } else if (label->text() == QStringLiteral("Высота, px")) {
            QCOMPARE(label->buddy(), static_cast<QWidget*>(heightEdit));
            heightLabelFound = true;
        }
    }
    QVERIFY(widthLabelFound);
    QVERIFY(heightLabelFound);

    widthEdit->setFocus();
    QTest::keyClick(widthEdit, Qt::Key_Tab);
    QCOMPARE(window.focusWidget(), static_cast<QWidget*>(heightEdit));
}

void TestGui::brokenFileOnlyManualAndKeyboard()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString broken = dir.filePath(QStringLiteral("broken.jpg"));
    {
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is not an image at all");
    }

    ui::MainWindow window;
    window.show();
    window.activateWindow();

    QVERIFY(window.addFiles({broken}));
    QCOMPARE(window.filePaths(), QStringList{broken});
    const MediaInfo brokenInfo = probe(broken);
    QVERIFY(!brokenInfo.readable);

    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("actionFilter"));
    auto* actionList = window.findChild<QListWidget*>(QStringLiteral("actionList"));
    QVERIFY(filter);
    QVERIFY(actionList);
    QCOMPARE(actionList->count(), 1);
    QVERIFY(actionList->item(0)->text().contains(QStringLiteral("Ручной режим")));

    QTest::keyClick(filter, Qt::Key_Return);
    auto* form = window.findChild<ui::ActionForm*>(QStringLiteral("actionForm"));
    QVERIFY(form);
    auto* argsEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("field_args"));
    auto* extEdit = window.findChild<QLineEdit*>(QStringLiteral("field_ext"));
    auto* preview = window.findChild<QLabel*>(QStringLiteral("commandPreview"));
    QVERIFY(argsEdit);
    QVERIFY(extEdit);
    QVERIFY(preview);
    QTRY_COMPARE(window.focusWidget(), static_cast<QWidget*>(argsEdit));

    argsEdit->setPlainText(QStringLiteral("-i {input} -vf hflip -frames:v 1 {output}"));
    extEdit->setText(QStringLiteral("png"));
    QVERIFY2(preview->text().contains(QStringLiteral("hflip")), qPrintable(preview->text()));
    QVERIFY(!preview->text().contains(QStringLiteral("{input}")));
    QVERIFY(!preview->text().contains(QStringLiteral("{output}")));

    // Tab leaves the multi-line field instead of inserting a tab character.
    argsEdit->setFocus();
    QTest::keyClick(argsEdit, Qt::Key_Tab);
    QVERIFY(!argsEdit->toPlainText().contains(QLatin1Char('\t')));
    QVERIFY(window.focusWidget() != argsEdit);

    // Ctrl+Enter in the multi-line field submits without inserting a newline.
    // An invalid extension makes validation fail and keeps the batch from starting.
    extEdit->setText(QStringLiteral("jpg!"));
    argsEdit->setFocus();
    QSignalSpy batchSpy(&window, &ui::MainWindow::batchFinished);
    QTest::keyClick(argsEdit, Qt::Key_Return, Qt::ControlModifier);
    QVERIFY(!argsEdit->toPlainText().contains(QLatin1Char('\n')));
    QCOMPARE(argsEdit->toPlainText(), QStringLiteral("-i {input} -vf hflip -frames:v 1 {output}"));
    QVERIFY(!form->statusText().isEmpty());
    QVERIFY(!window.runner()->isRunning());
    QTest::qWait(50);
    QCOMPARE(batchSpy.count(), 0);

    QTest::keyClick(argsEdit, Qt::Key_Escape);
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("mainStack"));
    auto* actionsPage = window.findChild<QWidget*>(QStringLiteral("actionsPage"));
    QVERIFY(stack);
    QVERIFY(actionsPage);
    QCOMPARE(stack->currentWidget(), actionsPage);
    QTRY_COMPARE(window.focusWidget(), static_cast<QWidget*>(filter));
}

void TestGui::batchManualMixedAndDetails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = copyIcon(dir);
    QVERIFY(!source.isEmpty());
    const QString broken = dir.filePath(QStringLiteral("broken.jpg"));
    {
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("broken");
    }

    ui::MainWindow window;
    window.show();
    window.activateWindow();

    QVERIFY(window.addFiles({source, broken}));
    QStringList expected = {source, broken};
    QCOMPARE(window.filePaths(), expected);

    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("actionFilter"));
    auto* actionList = window.findChild<QListWidget*>(QStringLiteral("actionList"));
    QVERIFY(filter);
    QVERIFY(actionList);
    QCOMPARE(actionList->count(), 1);
    QVERIFY(actionList->item(0)->text().contains(QStringLiteral("Ручной режим")));

    QTest::keyClick(filter, Qt::Key_Return);
    auto* argsEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("field_args"));
    auto* extEdit = window.findChild<QLineEdit*>(QStringLiteral("field_ext"));
    QVERIFY(argsEdit);
    QVERIFY(extEdit);
    argsEdit->setPlainText(QStringLiteral("-i {input} -vf hflip -frames:v 1 {output}"));
    extEdit->setText(QStringLiteral("png"));
    argsEdit->setFocus();

    QSignalSpy batchSpy(&window, &ui::MainWindow::batchFinished);
    QTest::keyClick(argsEdit, Qt::Key_Return, Qt::ControlModifier);
    QVERIFY(waitForSpy(batchSpy, 1, 30000));
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);

    const QString output = dir.filePath(QStringLiteral("icon.png"));
    QVERIFY(QFileInfo::exists(output));
    const MediaInfo outputInfo = probe(output);
    QVERIFY(outputInfo.readable);
    QCOMPARE(outputInfo.width, 128);
    QCOMPARE(outputInfo.height, 96);
    QVERIFY(tempFiles(dir.path()).isEmpty());

    auto* progress = window.findChild<ui::ProgressPanel*>(QStringLiteral("progressPanel"));
    QVERIFY(progress);
    QCOMPARE(progress->rowCount(), 2);
    QCOMPARE(progress->rowInfo(0).outcome, 0);
    QCOMPARE(progress->rowInfo(1).outcome, 1);
    QVERIFY(!progress->rowInfo(1).errorText.isEmpty());
    QVERIFY(progress->summaryText().contains(QStringLiteral("Ошибок: 1")));
    QVERIFY(progress->summaryText().contains(QStringLiteral("Отменено: 0")));

    // Details for the failed row via Enter on the progress list.
    auto* progressList = window.findChild<QListWidget*>(QStringLiteral("progressList"));
    QVERIFY(progressList);
    progressList->setCurrentRow(1);
    QTest::keyClick(progressList, Qt::Key_Return);
    QDialog* details = nullptr;
    QTRY_VERIFY((details = window.findChild<QDialog*>(QStringLiteral("detailsDialog"))) != nullptr);
    auto* detailsText = details->findChild<QPlainTextEdit*>(QStringLiteral("detailsText"));
    QVERIFY(detailsText);
    QVERIFY(detailsText->toPlainText().contains(QStringLiteral("hflip")));
    QVERIFY(detailsText->toPlainText().contains(QStringLiteral("Вывод ffmpeg")));
    details->close();
    QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("detailsDialog")) == nullptr);

    // Collapse toggle keeps summary accessible.
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("progressToggle"));
    QVERIFY(toggle);
    toggle->click();
    QVERIFY(progress->isCollapsed());
    toggle->click();
    QVERIFY(!progress->isCollapsed());
}

void TestGui::cancelAllViaButton()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString first = copyIcon(dir, QStringLiteral("one.jpg"));
    const QString second = copyIcon(dir, QStringLiteral("two.jpg"));
    QVERIFY(!first.isEmpty());
    QVERIFY(!second.isEmpty());

    ui::MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(window.addFiles({first, second}));

    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("actionFilter"));
    QVERIFY(filter);
    filter->setFocus();
    QTest::keyClicks(filter, QStringLiteral("png"));
    auto* actionList = window.findChild<QListWidget*>(QStringLiteral("actionList"));
    QVERIFY(actionList->count() >= 1);
    QTest::keyClick(filter, Qt::Key_Return);
    auto* widthEdit = window.findChild<QLineEdit*>(QStringLiteral("field_width"));
    auto* heightEdit = window.findChild<QLineEdit*>(QStringLiteral("field_height"));
    QVERIFY(widthEdit);
    QVERIFY(heightEdit);
    widthEdit->setText(QStringLiteral("32"));
    heightEdit->setText(QStringLiteral("32"));
    widthEdit->setFocus();

    QSignalSpy batchSpy(&window, &ui::MainWindow::batchFinished);
    QTest::keyClick(widthEdit, Qt::Key_Return, Qt::ControlModifier);
    QVERIFY(window.runner()->isRunning());

    auto* cancelAll = window.findChild<QPushButton*>(QStringLiteral("progressCancelAllButton"));
    QVERIFY(cancelAll);
    cancelAll->click();

    QVERIFY(waitForSpy(batchSpy, 1, 15000));
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 2);

    auto* progress = window.findChild<ui::ProgressPanel*>(QStringLiteral("progressPanel"));
    QVERIFY(progress);
    QCOMPARE(progress->rowCount(), 2);
    QCOMPARE(progress->rowInfo(0).outcome, 2);
    QCOMPARE(progress->rowInfo(1).outcome, 2);
    QVERIFY(progress->summaryText().contains(QStringLiteral("Отменено: 2")));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("one.png"))));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("two.png"))));
    QVERIFY(tempFiles(dir.path()).isEmpty());
    QVERIFY(!window.runner()->isRunning());
}

void TestGui::cancelKeysWorkDuringBatch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString first = copyIcon(dir, QStringLiteral("one.jpg"));
    const QString second = copyIcon(dir, QStringLiteral("two.jpg"));
    QVERIFY(!first.isEmpty());
    QVERIFY(!second.isEmpty());

    ui::MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(window.addFiles({first, second}));

    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("actionFilter"));
    QVERIFY(filter);
    filter->setFocus();
    filter->setText(QStringLiteral("ручной"));
    auto* actionList = window.findChild<QListWidget*>(QStringLiteral("actionList"));
    QVERIFY(actionList);
    QCOMPARE(actionList->count(), 1);
    QTest::keyClick(filter, Qt::Key_Return);

    auto* argsEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("field_args"));
    auto* extEdit = window.findChild<QLineEdit*>(QStringLiteral("field_ext"));
    QVERIFY(argsEdit);
    QVERIFY(extEdit);
    argsEdit->setPlainText(QStringLiteral("-re -f lavfi -i sine=frequency=440:duration=30 -map 1:a "
                                          "-c:a libmp3lame -b:a 128k {output}"));
    extEdit->setText(QStringLiteral("mp3"));
    argsEdit->setFocus();

    QSignalSpy batchSpy(&window, &ui::MainWindow::batchFinished);
    QTest::keyClick(argsEdit, Qt::Key_Return, Qt::ControlModifier);
    QVERIFY(window.runner()->isRunning());

    auto* progress = window.findChild<ui::ProgressPanel*>(QStringLiteral("progressPanel"));
    auto* progressList = window.findChild<QListWidget*>(QStringLiteral("progressList"));
    QVERIFY(progress);
    QVERIFY(progressList);
    QTRY_VERIFY(progress->rowInfo(0).commandLine.contains(QStringLiteral("sine")));

    // Esc cancels the current job and the batch moves on to the next file.
    progressList->setFocus();
    QTest::keyClick(progressList, Qt::Key_Escape);
    QTRY_COMPARE(progress->rowInfo(0).outcome, 2);
    QTRY_VERIFY(progress->rowInfo(1).outcome == -1);
    QVERIFY(window.runner()->isRunning());

    // Ctrl+Esc cancels the rest of the batch.
    QTest::keyClick(progressList, Qt::Key_Escape, Qt::ControlModifier);
    QVERIFY(waitForSpy(batchSpy, 1, 15000));
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 2);
    QCOMPARE(progress->rowInfo(0).outcome, 2);
    QCOMPARE(progress->rowInfo(1).outcome, 2);
    QVERIFY(tempFiles(dir.path()).isEmpty());
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("one.mp3"))));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("two.mp3"))));
}

void TestGui::cropEditorInteraction()
{
    ui::CropEditor editor;
    editor.resize(400, 300);
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));
    QCOMPARE(editor.objectName(), QStringLiteral("cropEditor"));
    QCOMPARE(editor.focusPolicy(), Qt::StrongFocus);
    QVERIFY(!editor.hasPreview());
    QVERIFY(editor.displayedImageRect().isEmpty());

    QImage image(128, 96, QImage::Format_RGB32);
    image.fill(Qt::red);
    editor.setPreview(image, QSize(128, 96));
    QVERIFY(editor.hasPreview());
    QCOMPARE(editor.sourceSize(), QSize(128, 96));
    QCOMPARE(editor.cropRect(), QRect(0, 0, 128, 96));
    const QRectF displayed = editor.displayedImageRect();
    QVERIFY(!displayed.isEmpty());

    QSignalSpy spy(&editor, &ui::CropEditor::cropRectChanged);
    QVERIFY(spy.isValid());
    editor.setCropRect(QRect(10, 5, 60, 40));
    QCOMPARE(editor.cropRect(), QRect(10, 5, 60, 40));
    QCOMPARE(spy.count(), 1);
    editor.setCropRect(QRect(10, 5, 60, 40));
    QCOMPARE(spy.count(), 1);

    editor.setFocus();
    QTest::keyClick(&editor, Qt::Key_Right);
    QCOMPARE(editor.cropRect(), QRect(11, 5, 60, 40));
    QTest::keyClick(&editor, Qt::Key_Down);
    QCOMPARE(editor.cropRect(), QRect(11, 6, 60, 40));
    QTest::keyClick(&editor, Qt::Key_Right, Qt::ShiftModifier);
    QCOMPARE(editor.cropRect(), QRect(11, 6, 61, 40));
    QTest::keyClick(&editor, Qt::Key_Up, Qt::ShiftModifier);
    QCOMPARE(editor.cropRect(), QRect(11, 6, 61, 39));

    editor.setCropRect(QRect(10, 10, 1, 1));
    QTest::keyClick(&editor, Qt::Key_Left, Qt::ShiftModifier);
    QCOMPARE(editor.cropRect(), QRect(10, 10, 1, 1));
    QTest::keyClick(&editor, Qt::Key_Up, Qt::ShiftModifier);
    QCOMPARE(editor.cropRect(), QRect(10, 10, 1, 1));

    editor.setCropRect(QRect(0, 0, 1, 1));
    QTest::keyClick(&editor, Qt::Key_Left);
    QCOMPARE(editor.cropRect(), QRect(0, 0, 1, 1));

    auto toWidget = [&](double sx, double sy) {
        return QPoint(qRound(displayed.left() + sx / 128.0 * displayed.width()),
                      qRound(displayed.top() + sy / 96.0 * displayed.height()));
    };

    // Drag the frame by +10, +5 source pixels.
    editor.setCropRect(QRect(10, 5, 60, 40));
    const QPoint moveStart = toWidget(40.0, 25.0);
    const QPoint moveDelta(qRound(10.0 * displayed.width() / 128.0),
                           qRound(5.0 * displayed.height() / 96.0));
    QTest::mousePress(&editor, Qt::LeftButton, Qt::NoModifier, moveStart);
    QTest::mouseMove(&editor, moveStart + moveDelta);
    QTest::mouseRelease(&editor, Qt::LeftButton, Qt::NoModifier, moveStart + moveDelta);
    QCOMPARE(editor.cropRect(), QRect(20, 10, 60, 40));

    // Resize via the bottom-right handle from (80, 50) to (100, 70).
    QTest::mousePress(&editor, Qt::LeftButton, Qt::NoModifier, toWidget(80.0, 50.0));
    QTest::mouseMove(&editor, toWidget(100.0, 70.0));
    QTest::mouseRelease(&editor, Qt::LeftButton, Qt::NoModifier, toWidget(100.0, 70.0));
    QCOMPARE(editor.cropRect(), QRect(20, 10, 80, 60));

    // A click outside the frame without movement leaves it unchanged.
    const QRect beforeClick = editor.cropRect();
    QTest::mousePress(&editor, Qt::LeftButton, Qt::NoModifier, toWidget(2.5, 2.5));
    QTest::mouseRelease(&editor, Qt::LeftButton, Qt::NoModifier, toWidget(2.5, 2.5));
    QCOMPARE(editor.cropRect(), beforeClick);

    // Dragging across darkened cells draws a new frame.
    QTest::mousePress(&editor, Qt::LeftButton, Qt::NoModifier, toWidget(2.5, 2.5));
    QTest::mouseMove(&editor, toWidget(50.5, 40.5));
    QTest::mouseRelease(&editor, Qt::LeftButton, Qt::NoModifier, toWidget(50.5, 40.5));
    QCOMPARE(editor.cropRect(), QRect(2, 2, 49, 39));
}

void TestGui::cropEditorAspectLimits()
{
    ui::CropEditor editor;
    editor.resize(400, 300);
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));

    QImage image(128, 96, QImage::Format_RGB32);
    image.fill(Qt::blue);
    editor.setPreview(image, QSize(128, 96));
    QCOMPARE(editor.aspectRatio(), 0.0);

    editor.setCropRect(QRect(20, 10, 40, 30));
    editor.setAspectRatio(1.0);
    QCOMPARE(editor.aspectRatio(), 1.0);
    QCOMPARE(editor.cropRect(), QRect(25, 10, 30, 30));

    editor.setAspectRatio(0.0);
    QCOMPARE(editor.aspectRatio(), 0.0);
    QCOMPARE(editor.cropRect(), QRect(25, 10, 30, 30));

    editor.resetCrop();
    QCOMPARE(editor.cropRect(), QRect(0, 0, 128, 96));
    QCOMPARE(editor.aspectRatio(), 0.0);
    editor.setAspectRatio(4.0 / 3.0);
    QCOMPARE(editor.cropRect(), QRect(0, 0, 128, 96));

    editor.resetCrop();
    editor.setCropRect(QRect(25, 10, 30, 30));
    editor.setAspectRatio(1.0);
    editor.setFocus();
    QTest::keyClick(&editor, Qt::Key_Right, Qt::ShiftModifier);
    QCOMPARE(editor.cropRect(), QRect(25, 10, 31, 31));

    // A 1x1 source keeps a 1x1 frame under any aspect preset.
    editor.setPreview(QImage(1, 1, QImage::Format_RGB32), QSize(1, 1));
    QCOMPARE(editor.cropRect(), QRect(0, 0, 1, 1));
    editor.setAspectRatio(16.0 / 9.0);
    QCOMPARE(editor.cropRect(), QRect(0, 0, 1, 1));

    // A 20000 px wide source clamps the frame to operation limits.
    QImage wide(200, 1, QImage::Format_RGB32);
    wide.fill(Qt::green);
    editor.setPreview(wide, QSize(20000, 100));
    QCOMPARE(editor.cropRect(), QRect(0, 0, 16384, 100));
    editor.resetCrop();
    QCOMPARE(editor.cropRect(), QRect(0, 0, 16384, 100));
    editor.setCropRect(QRect(17000, 0, 1000, 100));
    QCOMPARE(editor.cropRect(), QRect(16384, 0, 1000, 100));

    editor.setPreview(image, QSize(128, 96));
    editor.setCropRect(QRect(-5, -5, 1000, 1000));
    QCOMPARE(editor.cropRect(), QRect(0, 0, 128, 96));
}

void TestGui::cropPreviewLoading()
{
    QString error;
    QImage image = ui::loadCropPreviewImage(fixturePath(QStringLiteral("icon.jpg")), m_ffmpeg.ffmpegPath,
                                            QSize(128, 96), &error);
    QVERIFY2(!image.isNull(), qPrintable(error));
    QCOMPARE(image.size(), QSize(128, 96));
    QVERIFY(error.isEmpty());

    error.clear();
    image = ui::loadCropPreviewImage(fixturePath(QStringLiteral("preview.pcx")), m_ffmpeg.ffmpegPath,
                                     QSize(128, 96), &error);
    QVERIFY2(!image.isNull(), qPrintable(error));
    QCOMPARE(image.size(), QSize(128, 96));
    QVERIFY(error.isEmpty());

    error.clear();
    image = ui::loadCropPreviewImage(fixturePath(QStringLiteral("big.png")), m_ffmpeg.ffmpegPath,
                                     QSize(2000, 1000), &error);
    QVERIFY2(!image.isNull(), qPrintable(error));
    QCOMPARE(image.size(), QSize(1600, 800));
    QVERIFY(error.isEmpty());

    error.clear();
    image = ui::loadCropPreviewImage(fixturePath(QStringLiteral("icon.jpg")), m_ffmpeg.ffmpegPath,
                                     QSize(64, 64), &error);
    QVERIFY(image.isNull());
    QVERIFY(!error.isEmpty());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString broken = dir.filePath(QStringLiteral("broken.jpg"));
    {
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is definitely not an image");
    }
    error.clear();
    image = ui::loadCropPreviewImage(broken, m_ffmpeg.ffmpegPath, QSize(64, 48), &error);
    QVERIFY(image.isNull());
    QVERIFY(!error.isEmpty());
}

void TestGui::themeToggle()
{
    ui::MainWindow window;
    window.show();
    auto* themeButton = window.findChild<QPushButton*>(QStringLiteral("themeButton"));
    QVERIFY(themeButton);
    const bool initial = window.darkTheme();
    QCOMPARE(window.settings().theme, QString::fromLatin1(initial ? "dark" : "light"));

    themeButton->click();
    QCOMPARE(window.darkTheme(), !initial);
    QCOMPARE(window.settings().theme, QString::fromLatin1(initial ? "light" : "dark"));
    QCOMPARE(loadSettings().theme, window.settings().theme);

    themeButton->click();
    QCOMPARE(window.darkTheme(), initial);
    QCOMPARE(window.settings().theme, QString::fromLatin1(initial ? "dark" : "light"));
    QCOMPARE(loadSettings().theme, window.settings().theme);
}

void TestGui::settingsDialogCheck()
{
    AppSettings settings = loadSettings();
    settings.theme = QStringLiteral("dark");
    ui::SettingsDialog dialog(settings, nullptr);
    dialog.show();

    auto* pathEdit = dialog.findChild<QLineEdit*>(QStringLiteral("ffmpegPathEdit"));
    auto* checkButton = dialog.findChild<QPushButton*>(QStringLiteral("ffmpegCheckButton"));
    auto* checkLabel = dialog.findChild<QLabel*>(QStringLiteral("ffmpegCheckLabel"));
    auto* themeCombo = dialog.findChild<QComboBox*>(QStringLiteral("themeCombo"));
    auto* shellCheck = dialog.findChild<QCheckBox*>(QStringLiteral("shellCheckBox"));
    QVERIFY(pathEdit);
    QVERIFY(checkButton);
    QVERIFY(checkLabel);
    QVERIFY(themeCombo);
    QVERIFY(shellCheck);
    QVERIFY(!shellCheck->isVisible());

    pathEdit->setText(m_ffmpeg.ffmpegPath);
    checkButton->click();
    QVERIFY2(checkLabel->text().contains(m_ffmpeg.version), qPrintable(checkLabel->text()));
    QVERIFY(!checkLabel->property("error").toBool());

    const QString missing = QDir(QFileInfo(m_ffmpeg.ffmpegPath).absolutePath())
                                .filePath(QStringLiteral("missing-ffmpeg-xyz.exe"));
    pathEdit->setText(missing);
    checkButton->click();
    QVERIFY2(checkLabel->text().contains(QStringLiteral("не найден")), qPrintable(checkLabel->text()));
    QVERIFY(checkLabel->property("error").toBool());

    themeCombo->setCurrentIndex(1);
    const AppSettings result = dialog.settings();
    QCOMPARE(result.theme, QStringLiteral("light"));
    QCOMPARE(result.ffmpegPath, missing);
    dialog.close();
}

void TestGui::singleInstanceRoundTrip()
{
    // Use a separate local-server name so a running FFmpeg Manager cannot intercept the test traffic.
    const QByteArray previousUser = qgetenv("USERNAME");
    qputenv("USERNAME", QByteArray("ffmpeg-manager-test-") + QByteArray::number(QCoreApplication::applicationPid()));
    const auto restoreUser = qScopeGuard([&]() {
        if (previousUser.isNull())
            qunsetenv("USERNAME");
        else
            qputenv("USERNAME", previousUser);
    });

    app::SingleInstance server;
    QString error;
    QVERIFY2(server.listen(&error), qPrintable(error));
    QVERIFY(!server.serverName().isEmpty());

    QSignalSpy filesSpy(&server, &app::SingleInstance::filesReceived);
    QSignalSpy activateSpy(&server, &app::SingleInstance::activateRequested);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("файл с пробелом.jpg"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
    }

    auto waitForSignal = [](const QSignalSpy& spy, int timeoutMs) {
        QElapsedTimer timer;
        timer.start();
        while (spy.isEmpty() && timer.elapsed() < timeoutMs)
            QTest::qWait(10);
        return !spy.isEmpty();
    };

    app::SingleInstance client;
    bool sent = false;
    std::thread sender([&]() { sent = client.sendToExisting({path}, 3000); });
    const bool gotFiles = waitForSignal(filesSpy, 5000);
    sender.join();
    QVERIFY2(gotFiles, "filesReceived was not emitted");
    QVERIFY(sent);
    QCOMPARE(filesSpy.at(0).at(0).toStringList(), QStringList{QDir::cleanPath(QFileInfo(path).absoluteFilePath())});

    bool activated = false;
    std::thread activator([&]() { activated = client.sendToExisting({}, 3000); });
    const bool gotActivate = waitForSignal(activateSpy, 5000);
    activator.join();
    QVERIFY2(gotActivate, "activateRequested was not emitted");
    QVERIFY(activated);
}

QTEST_MAIN(TestGui)
#include "test_gui.moc"
