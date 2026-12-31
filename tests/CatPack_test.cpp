#include <QTest>

#include <QDate>
#include <QFileInfo>
#include <QList>
#include <QTemporaryFile>
#include "FileSystem.h"
#include "ui/themes/CatPack.h"

class CatPackTest : public QObject {
    Q_OBJECT
   private slots:
    void test_catPack()
    {
        auto dataDir = QDir(QFINDTESTDATA("testdata/CatPacks")).absolutePath();
        auto fileName = FS::PathCombine(dataDir, "index.json");
        auto fileinfo = QFileInfo(fileName);
        try {
            auto cat = JsonCatPack(fileinfo);
            QCOMPARE(cat.path(QDate(2023, 4, 12)), FS::PathCombine(fileinfo.path(), "oneDay.png"));
            QCOMPARE(cat.path(QDate(2023, 4, 11)), FS::PathCombine(fileinfo.path(), "maxwell.png"));
            QCOMPARE(cat.path(QDate(2023, 4, 13)), FS::PathCombine(fileinfo.path(), "maxwell.png"));
            QCOMPARE(cat.path(QDate(2023, 12, 21)), FS::PathCombine(fileinfo.path(), "christmas.png"));
            QCOMPARE(cat.path(QDate(2023, 12, 28)), FS::PathCombine(fileinfo.path(), "christmas.png"));
            QCOMPARE(cat.path(QDate(2023, 12, 29)), FS::PathCombine(fileinfo.path(), "newyear.png"));
            QCOMPARE(cat.path(QDate(2023, 12, 30)), FS::PathCombine(fileinfo.path(), "newyear2.png"));
            QCOMPARE(cat.path(QDate(2023, 12, 31)), FS::PathCombine(fileinfo.path(), "newyear2.png"));
            QCOMPARE(cat.path(QDate(2024, 1, 1)), FS::PathCombine(fileinfo.path(), "newyear2.png"));
            QCOMPARE(cat.path(QDate(2024, 1, 2)), FS::PathCombine(fileinfo.path(), "newyear.png"));
            QCOMPARE(cat.path(QDate(2024, 1, 3)), FS::PathCombine(fileinfo.path(), "newyear.png"));
            QCOMPARE(cat.path(QDate(2024, 1, 4)), FS::PathCombine(fileinfo.path(), "maxwell.png"));
        } catch (const Exception& e) {
            QFAIL(e.cause().toLatin1());
        }
    }
    void test_russianHolidayDates()
    {
        Q_INIT_RESOURCE(backgrounds);
        BasicCatPack kitteh(QStringLiteral("kitteh"));

        QCOMPARE(kitteh.path(QDate(2026, 12, 19)), QStringLiteral(":/backgrounds/kitteh"));
        QCOMPARE(kitteh.path(QDate(2026, 12, 20)), QStringLiteral(":/backgrounds/kitteh-xmas"));
        QCOMPARE(kitteh.path(QDate(2026, 12, 30)), QStringLiteral(":/backgrounds/kitteh-xmas"));
        QCOMPARE(kitteh.path(QDate(2026, 12, 31)), QStringLiteral(":/backgrounds/kitteh-xmas"));
        QCOMPARE(kitteh.path(QDate(2027, 1, 1)), QStringLiteral(":/backgrounds/kitteh-xmas"));
        QCOMPARE(kitteh.path(QDate(2027, 1, 7)), QStringLiteral(":/backgrounds/kitteh-xmas"));
        QCOMPARE(kitteh.path(QDate(2027, 1, 14)), QStringLiteral(":/backgrounds/kitteh-xmas"));
        QCOMPARE(kitteh.path(QDate(2027, 1, 15)), QStringLiteral(":/backgrounds/kitteh"));

        QCOMPARE(kitteh.path(QDate(2027, 2, 14)), QStringLiteral(":/backgrounds/kitteh-valentine"));
        QCOMPARE(kitteh.path(QDate(2027, 3, 8)), QStringLiteral(":/backgrounds/kitteh-spring"));
        QCOMPARE(kitteh.path(QDate(2027, 4, 12)), QStringLiteral(":/backgrounds/kitteh-space"));
        QCOMPARE(kitteh.path(QDate(2027, 5, 31)), QStringLiteral(":/backgrounds/kitteh"));
        QCOMPARE(kitteh.path(QDate(2027, 6, 1)), QStringLiteral(":/backgrounds/kitteh-summer"));
        QCOMPARE(kitteh.path(QDate(2027, 6, 12)), QStringLiteral(":/backgrounds/kitteh-russia"));
        QCOMPARE(kitteh.path(QDate(2027, 8, 31)), QStringLiteral(":/backgrounds/kitteh-summer"));
        QCOMPARE(kitteh.path(QDate(2027, 9, 1)), QStringLiteral(":/backgrounds/kitteh-autumn"));
        QCOMPARE(kitteh.path(QDate(2027, 10, 18)), QStringLiteral(":/backgrounds/kitteh-bday"));
        QCOMPARE(kitteh.path(QDate(2027, 10, 31)), QStringLiteral(":/backgrounds/kitteh-spooky"));

        // Non-kitteh pack falls back cleanly when holiday asset is absent
        BasicCatPack rory(QStringLiteral("rory"));
        QCOMPARE(rory.path(QDate(2027, 4, 12)), QStringLiteral(":/backgrounds/rory"));
        QCOMPARE(rory.path(QDate(2027, 6, 15)), QStringLiteral(":/backgrounds/rory"));
    }
};

QTEST_GUILESS_MAIN(CatPackTest)

#include "CatPack_test.moc"
