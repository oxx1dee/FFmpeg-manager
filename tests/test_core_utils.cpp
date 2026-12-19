#include <QtTest>

#include "core/OutputNaming.h"
#include "core/ProgressParser.h"
#include "core/TimeUtils.h"

using namespace core;

class TestCoreUtils : public QObject {
    Q_OBJECT

private slots:
    void parseTimeAcceptsCommonFormats();
    void parseTimeRejectsInvalid_data();
    void parseTimeRejectsInvalid();
    void formatDuration_data();
    void formatDuration();
    void normalizeAndValidateExt();
    void validateFileName_data();
    void validateFileName();
    void uniqueFilePathKeepsBaseWhenExtensionChanges();
    void uniqueFilePathAddsSuffixWhenExtensionMatches();
    void uniqueFilePathResolvesCollisions();
    void uniqueFilePathHonorsReservedNames();
    void uniqueCustomFilePathAppendsExtension();
    void uniqueCustomFilePathRejectsMismatchedExtension();
    void uniqueCustomFilePathResolvesCollision();
    void tempOutputPathKeepsDirectoryAndExtension();
    void progressParserParsesTimeAndEnd();
    void progressParserIgnoresGarbageAndResets();
};

void TestCoreUtils::parseTimeAcceptsCommonFormats()
{
    double seconds = -1.0;
    QVERIFY(parseTime(QStringLiteral("5"), &seconds));
    QCOMPARE(seconds, 5.0);
    QVERIFY(parseTime(QStringLiteral("01:02"), &seconds));
    QCOMPARE(seconds, 62.0);
    QVERIFY(parseTime(QStringLiteral("1:02:03.5"), &seconds));
    QCOMPARE(seconds, 3723.5);
    QVERIFY(parseTime(QStringLiteral(" 00:00:10 "), &seconds));
    QCOMPARE(seconds, 10.0);
    QVERIFY(parseTime(QStringLiteral("1:02:03,25"), &seconds));
    QCOMPARE(seconds, 3723.25);
}

void TestCoreUtils::parseTimeRejectsInvalid_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("letters") << QStringLiteral("abc");
    QTest::newRow("negative") << QStringLiteral("-1");
    QTest::newRow("seconds overflow") << QStringLiteral("01:60");
    QTest::newRow("minutes overflow") << QStringLiteral("1:60:00");
    QTest::newRow("too many parts") << QStringLiteral("1:2:3:4");
    QTest::newRow("empty part") << QStringLiteral("1::02");
    QTest::newRow("trailing colon") << QStringLiteral("12:");
    QTest::newRow("fraction only") << QStringLiteral("1:02:03.");
}

void TestCoreUtils::parseTimeRejectsInvalid()
{
    QFETCH(QString, text);
    double seconds = 42.0;
    QVERIFY(!parseTime(text, &seconds));
    QCOMPARE(seconds, 42.0);
}

void TestCoreUtils::formatDuration_data()
{
    QTest::addColumn<double>("seconds");
    QTest::addColumn<QString>("expected");
    QTest::newRow("zero") << 0.0 << QStringLiteral("00:00");
    QTest::newRow("seconds") << 65.0 << QStringLiteral("01:05");
    QTest::newRow("minutes") << 59.0 * 60 + 59 << QStringLiteral("59:59");
    QTest::newRow("hour") << 3661.0 << QStringLiteral("1:01:01");
    QTest::newRow("negative") << -5.0 << QStringLiteral("00:00");
}

void TestCoreUtils::formatDuration()
{
    QFETCH(double, seconds);
    QFETCH(QString, expected);
    QCOMPARE(core::formatDuration(seconds), expected);
}

void TestCoreUtils::normalizeAndValidateExt()
{
    QCOMPARE(normalizeExt(QStringLiteral(" .PNG ")), QStringLiteral("png"));
    QCOMPARE(normalizeExt(QStringLiteral("Mp4")), QStringLiteral("mp4"));
    QVERIFY(isValidExt(QStringLiteral("mp4")));
    QVERIFY(isValidExt(QStringLiteral(".M4A")));
    QVERIFY(!isValidExt(QString()));
    QVERIFY(!isValidExt(QStringLiteral("p ng")));
    QVERIFY(!isValidExt(QStringLiteral("../png")));
    QVERIFY(!isValidExt(QStringLiteral("png.")));
    QVERIFY(!isValidExt(QStringLiteral("оченьдлинноерасширение")));
}

void TestCoreUtils::validateFileName_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("valid");
    QTest::newRow("plain") << QStringLiteral("icon.png") << true;
    QTest::newRow("cyrillic") << QStringLiteral("иконка сервера.png") << true;
    QTest::newRow("reserved CON") << QStringLiteral("CON.png") << false;
    QTest::newRow("reserved com1 lower") << QStringLiteral("com1.txt") << false;
    QTest::newRow("slash") << QStringLiteral("a/b.png") << false;
    QTest::newRow("colon") << QStringLiteral("a:b.png") << false;
    QTest::newRow("question") << QStringLiteral("a?.png") << false;
    QTest::newRow("empty") << QString() << false;
    QTest::newRow("dot only") << QStringLiteral("...") << false;
    QTest::newRow("trailing space") << QStringLiteral("icon ") << false;
}

void TestCoreUtils::validateFileName()
{
    QFETCH(QString, name);
    QFETCH(bool, valid);
    QString error;
    QCOMPARE(core::isValidFileName(name, &error), valid);
    if (!valid)
        QVERIFY(!error.isEmpty());
}

void TestCoreUtils::uniqueFilePathKeepsBaseWhenExtensionChanges()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSet<QString> reserved;
    const QString path = uniqueFilePath(dir.path(), QStringLiteral("icon"), QStringLiteral("png"), QString(), &reserved);
    QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("icon.png"));
    QVERIFY(reserved.contains(path.toLower()));
}

void TestCoreUtils::uniqueFilePathAddsSuffixWhenExtensionMatches()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = uniqueFilePath(dir.path(), QStringLiteral("icon"), QStringLiteral("png"), QStringLiteral("_png"), nullptr);
    QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("icon_png.png"));
}

void TestCoreUtils::uniqueFilePathResolvesCollisions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile existing(QDir(dir.path()).filePath(QStringLiteral("icon.png")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.close();

    QSet<QString> reserved;
    const QString first = uniqueFilePath(dir.path(), QStringLiteral("icon"), QStringLiteral("png"), QString(), &reserved);
    QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("icon (2).png"));
    const QString second = uniqueFilePath(dir.path(), QStringLiteral("icon"), QStringLiteral("png"), QString(), &reserved);
    QCOMPARE(QFileInfo(second).fileName(), QStringLiteral("icon (3).png"));
    const QString third = uniqueFilePath(dir.path(), QStringLiteral("иконка"), QStringLiteral("png"), QString(), &reserved);
    QCOMPARE(QFileInfo(third).fileName(), QStringLiteral("иконка.png"));
}

void TestCoreUtils::uniqueFilePathHonorsReservedNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSet<QString> reserved;
    const QString first = uniqueFilePath(dir.path(), QStringLiteral("icon"), QStringLiteral("png"), QString(), &reserved);
    const QString second = uniqueFilePath(dir.path(), QStringLiteral("icon"), QStringLiteral("png"), QString(), &reserved);
    QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("icon.png"));
    QCOMPARE(QFileInfo(second).fileName(), QStringLiteral("icon (2).png"));
}

void TestCoreUtils::uniqueCustomFilePathAppendsExtension()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    bool ok = false;
    QString error;
    const QString path = uniqueCustomFilePath(dir.path(), QStringLiteral("my icon"), QStringLiteral("png"), &ok, &error, nullptr);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("my icon.png"));
}

void TestCoreUtils::uniqueCustomFilePathRejectsMismatchedExtension()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    bool ok = true;
    QString error;
    uniqueCustomFilePath(dir.path(), QStringLiteral("icon.jpg"), QStringLiteral("png"), &ok, &error, nullptr);
    QVERIFY(!ok);
    QVERIFY(error.contains(QStringLiteral("png")));

    ok = true;
    uniqueCustomFilePath(dir.path(), QStringLiteral("bad/name.png"), QStringLiteral("png"), &ok, &error, nullptr);
    QVERIFY(!ok);
}

void TestCoreUtils::uniqueCustomFilePathResolvesCollision()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile existing(QDir(dir.path()).filePath(QStringLiteral("icon.png")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.close();
    bool ok = false;
    QString error;
    const QString path = uniqueCustomFilePath(dir.path(), QStringLiteral("icon.PNG"), QStringLiteral("png"), &ok, &error, nullptr);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("icon (2).png"));
}

void TestCoreUtils::tempOutputPathKeepsDirectoryAndExtension()
{
    const QString temp = tempOutputPath(QStringLiteral("C:/tmp"), QStringLiteral(".PNG"));
    QCOMPARE(QFileInfo(temp).absolutePath(), QDir(QStringLiteral("C:/tmp")).absolutePath());
    QVERIFY(QFileInfo(temp).fileName().startsWith(QStringLiteral(".ffmpeg-manager-")));
    QVERIFY(QFileInfo(temp).fileName().endsWith(QStringLiteral(".png")));
    QVERIFY(tempOutputPath(QStringLiteral("C:/tmp"), QStringLiteral("png")) != temp);
}

void TestCoreUtils::progressParserParsesTimeAndEnd()
{
    ProgressParser parser;
    auto update = parser.feedLine(QStringLiteral("out_time_us=1500000"));
    QVERIFY(update.hasTime);
    QCOMPARE(update.seconds, 1.5);
    QVERIFY(!update.ended);

    update = parser.feedLine(QStringLiteral("out_time_ms=2500000"));
    QVERIFY(update.hasTime);
    QCOMPARE(update.seconds, 2.5);

    update = parser.feedLine(QStringLiteral("progress=continue"));
    QVERIFY(!update.hasTime);
    QVERIFY(!update.ended);

    update = parser.feedLine(QStringLiteral("progress=end"));
    QVERIFY(update.ended);
}

void TestCoreUtils::progressParserIgnoresGarbageAndResets()
{
    ProgressParser parser;
    auto update = parser.feedLine(QStringLiteral("frame=10"));
    QVERIFY(!update.hasTime);
    QVERIFY(!update.ended);
    update = parser.feedLine(QStringLiteral("out_time_us=N/A"));
    QVERIFY(!update.hasTime);
    update = parser.feedLine(QStringLiteral("out_time_us=500000"));
    QVERIFY(update.hasTime);
    parser.reset();
    update = parser.feedLine(QStringLiteral("progress=end"));
    QVERIFY(!update.hasTime);
    QVERIFY(update.ended);
}

QTEST_GUILESS_MAIN(TestCoreUtils)
#include "test_core_utils.moc"
