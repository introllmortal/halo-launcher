// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Halo Launcher - Minecraft Launcher
 *  Copyright (C) 2026 introllmortal <introllmortal@users.noreply.github.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>

#include "logs/AnonymizeLog.h"
#include "translations/TranslationsModel.h"

class AnonymizeLogTest : public QObject {
    Q_OBJECT

   private slots:
    void redactsAllSensitivePatterns()
    {
        QString logText = QStringLiteral(
            "PathWin=D:\\Users\\Иван\\AppData\\Roaming\\Halo\\latest.log\n"
            "PathWinFwd=E:/Users/Иван/game/options.txt\n"
            "PathLinux=/home/alice/.local/share/Halo/log\n"
            "PathMac=/Users/bob/Library/Application Support/Halo\n"
            "Args=--username Steve_123 --accessToken secretAccess123 --uuid 01234567-89ab-cdef --clientId cid_999 --xuid 2535400000\n"
            "Legacy=token:legacyAccess:legacyProfile\n"
            "AuthHeader=Authorization: Bearer myTopSecretBearer\n"
            "Jwt=eyJhbGciOiJSUzI1NiJ9.eyJzdWIiOiIxMjM0NTY3ODkwIn0.signaturePartHere123\n"
            "Session=(Session ID is sess_abcdef123)\n"
            "Refresh=new refresh token: \"refresh_xyz\"\n"
            "Device=\"device_code\" :  \"dev_code_123\"\n"
            "JsonSecrets={\"accessToken\":\"tok1\",\"access_token\":\"tok2\",\"refresh_token\":\"tok3\",\"clientToken\":\"tok4\",\"id_token\":\"tok5\"}\n"
            "Proxy=http://adminUser:s3cr3tPass@proxy.example.org:8080\n");

        anonymizeLog(logText);

        QVERIFY(!logText.contains(QStringLiteral("Иван")));
        QVERIFY(!logText.contains(QStringLiteral("alice")));
        QVERIFY(!logText.contains(QStringLiteral("bob")));
        QVERIFY(!logText.contains(QStringLiteral("secretAccess123")));
        QVERIFY(!logText.contains(QStringLiteral("01234567-89ab-cdef")));
        QVERIFY(!logText.contains(QStringLiteral("cid_999")));
        QVERIFY(!logText.contains(QStringLiteral("2535400000")));
        QVERIFY(!logText.contains(QStringLiteral("legacyAccess")));
        QVERIFY(!logText.contains(QStringLiteral("legacyProfile")));
        QVERIFY(!logText.contains(QStringLiteral("myTopSecretBearer")));
        QVERIFY(!logText.contains(QStringLiteral("signaturePartHere123")));
        QVERIFY(!logText.contains(QStringLiteral("sess_abcdef123")));
        QVERIFY(!logText.contains(QStringLiteral("refresh_xyz")));
        QVERIFY(!logText.contains(QStringLiteral("dev_code_123")));
        QVERIFY(!logText.contains(QStringLiteral("tok1")));
        QVERIFY(!logText.contains(QStringLiteral("tok2")));
        QVERIFY(!logText.contains(QStringLiteral("tok3")));
        QVERIFY(!logText.contains(QStringLiteral("tok4")));
        QVERIFY(!logText.contains(QStringLiteral("tok5")));
        QVERIFY(!logText.contains(QStringLiteral("adminUser")));
        QVERIFY(!logText.contains(QStringLiteral("s3cr3tPass")));

        QVERIFY(logText.contains(QStringLiteral("D:\\Users\\********\\")));
        QVERIFY(logText.contains(QStringLiteral("E:/Users/********/game/")));
        QVERIFY(logText.contains(QStringLiteral("--accessToken <ACCESS_TOKEN>")));
        QVERIFY(logText.contains(QStringLiteral("token:<ACCESS_TOKEN>:<PROFILE_ID>")));
        QVERIFY(logText.contains(QStringLiteral("Authorization: Bearer <BEARER_TOKEN>")));
        QVERIFY(logText.contains(QStringLiteral("<JWT_TOKEN>")));
        QVERIFY(logText.contains(QStringLiteral("http://***:***@proxy.example.org:8080")));
    }

    void preservesDiagnosticLogContent()
    {
        const QString expected = QStringLiteral(
            "Minecraft 1.21.1-21.1.250 launching\n"
            "Loading mod create-1.21.1-6.0.6.jar for Steve_123\n"
            "Connecting to 192.168.1.10:25565\n"
            "java.lang.OutOfMemoryError: Java heap space\n"
            "\tat net.minecraft.client.Minecraft.run(Minecraft.java:123)\n");

        QString actual = expected;
        anonymizeLog(actual);
        QCOMPARE(actual, expected);
    }

    void offlineTranslationsModelProvidesRussianAndQtBaseQm()
    {
        QTemporaryDir emptyTranslationsDir;
        QVERIFY(emptyTranslationsDir.isValid());

        TranslationsModel model(emptyTranslationsDir.path());
        QVERIFY(model.rowCount() >= 2);
        QStringList keys;
        for (int row = 0; row < model.rowCount(); ++row) {
            keys.append(model.data(model.index(row, 0), Qt::UserRole).toString());
        }
        QVERIFY(keys.contains(QStringLiteral("ru")));
        QVERIFY(keys.contains(QStringLiteral("en_US")));

        QVERIFY(model.selectLanguage(QStringLiteral("ru_RU")));
        QCOMPARE(model.selectedLanguage(), QStringLiteral("ru"));

        QTranslator qtTranslator;
        QVERIFY(qtTranslator.load(QStringLiteral(":/i18n/qtbase_ru.qm")));
        QVERIFY(!qtTranslator.isEmpty());
        QCOMPARE(qtTranslator.translate("QPlatformTheme", "Cancel"), QStringLiteral("Отмена"));

        QVERIFY(model.selectLanguage(QStringLiteral("en_US")));
    }
};

QTEST_GUILESS_MAIN(AnonymizeLogTest)
#include "AnonymizeLog_test.moc"
