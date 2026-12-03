<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="ru_RU">
<context>
    <name>HelpTooltip</name>
    <message>
        <source>Folder where Halo Launcher stores Java builds downloaded automatically.
Do NOT point this to your existing system Java folder.</source>
        <translation>Папка, куда Halo Launcher сохраняет автоматически скачанные версии Java.
НЕ указывайте здесь папку вашей системной Java.</translation>
    </message>
    <message>
        <source>Also scans subfolders inside your browser Downloads folder when picking up CurseForge mods that require manual browser download.</source>
        <translation>Проверяет также подпапки в «Загрузках» браузера при поиске модов CurseForge, которые нужно скачивать вручную.</translation>
    </message>
    <message>
        <source>Moves manually downloaded mod files from Downloads into the pack instead of leaving a copy.</source>
        <translation>Перемещает скачанные вручную моды из «Загрузок» прямо в сборку, не оставляя дубликата.</translation>
    </message>
    <message>
        <source>Saves Modrinth/CurseForge version tracking files (.pw.toml) next to mods. Keep enabled if you want one-click mod updates and dependency checks.</source>
        <translation>Сохраняет файлы версий (.pw.toml) рядом с модами. Не выключайте, если нужны обновление модов в один клик и проверка зависимостей.</translation>
    </message>
    <message>
        <source>Automatically downloads library mods (like Architectury or Cloth Config) required by newly installed mods.</source>
        <translation>Автоматически докачивает вспомогательные моды-библиотеки (Architectury, Cloth Config и др.), нужные новым модам.</translation>
    </message>
    <message>
        <source>How many high-level background jobs (checking updates, hashing, installing packs) can run at once.</source>
        <translation>Сколько фоновых операций (проверка обновлений, подсчёт хешей, установка сборок) выполняется одновременно.</translation>
    </message>
    <message>
        <source>How many files can download simultaneously. Lower this to 3-4 if a server resets connections (HTTP 429).</source>
        <translation>Сколько файлов скачивается за раз. Уменьшите до 3–4, если серверы сбрасывают загрузку (ошибка 429).</translation>
    </message>
    <message>
        <source>How long the launcher waits for a stalled server reply before retrying.</source>
        <translation>Сколько секунд лаунчер ждёт ответа от зависшего сервера перед повторной попыткой.</translation>
    </message>
    <message>
        <source>Initial RAM allocated when Minecraft starts (-Xms).
512-1024 MiB is usually ideal; setting this equal to Max RAM can smooth pauses on heavy packs.</source>
        <translation>Начальная память при запуске Minecraft (-Xms).
Обычно достаточно 512–1024 МиБ; на тяжёлых сборках значение как у максимума уменьшает фризы.</translation>
    </message>
    <message>
        <source>Maximum RAM Minecraft may use (-Xmx).
Recommended: 4096-6144 MiB for typical modpacks. Leaving at least 4 GiB free for Windows prevents system freezes.</source>
        <translation>Максимум оперативной памяти для Minecraft (-Xmx).
Для большинства сборок нужно 4096–6144 МиБ. Всегда оставляйте не менее 4 ГиБ для Windows, чтобы система не тормозила.</translation>
    </message>
    <message>
        <source>Legacy Permanent Generation limit used only by ancient Java 7 (Minecraft 1.7 and older). Safe to ignore on Java 8+.</source>
        <translation>Устаревший лимит памяти классов только для старой Java 7 (Minecraft 1.7 и ниже). На Java 8+ не используется.</translation>
    </message>
    <message>
        <source>Skips the warning when an instance launches with an untested Java version. Only enable if you know the pack works.</source>
        <translation>Отключает предупреждение при запуске с непроверенной версией Java. Включайте, только если уверены в совместимости.</translation>
    </message>
    <message>
        <source>Automatically picks a compatible Java version for each Minecraft version instead of always using one fixed path.</source>
        <translation>Сам подбирает нужную версию Java под версию Minecraft вместо одного жёстко заданного пути.</translation>
    </message>
    <message>
        <source>Downloads missing Mojang/Temurin Java runtimes automatically when a modpack needs a different Java version.</source>
        <translation>Автоматически скачивает недостающую версию Java (Mojang/Temurin), если сборке нужна другая версия.</translation>
    </message>
    <message>
        <source>Applies tuned JVM performance flags chosen by the launcher for lower frame stutters.</source>
        <translation>Подключает подобранные лаунчером настройки Java для более плавного FPS и меньшего числа микрофризов.</translation>
    </message>
    <message>
        <source>Balanced default garbage collector for Java 8-21. Reliable frame pacing for almost all modpacks.</source>
        <translation>Сбалансированный стандартный сборщик мусора (Java 8–21). Надёжно подходит почти для любых сборок.</translation>
    </message>
    <message>
        <source>Low-pause garbage collector supported by Temurin/Adoptium Java. Reduces GC lag spikes on large modpacks.</source>
        <translation>Режим с короткими паузами очистки памяти (работает в Java от Temurin/Adoptium). Снижает редкие просадки на крупных сборках.</translation>
    </message>
    <message>
        <source>Ultra-low latency collector (best on Java 21+ with generational ZGC) when you have plenty of spare RAM.</source>
        <translation>Режим минимальных задержек (лучше всего на Java 21+), если у компьютера много свободной оперативной памяти.</translation>
    </message>
    <message>
        <source>Extra JVM flags appended at launch. Leave empty unless a modpack author or shader guide specifically asks for them.</source>
        <translation>Дополнительные параметры запуска Java. Оставьте пустым, если автор сборки не просил добавить их отдельно.</translation>
    </message>
    <message>
        <source>Writes Windows High-Performance GPU preference (GpuPreference=2) for javaw.exe/java.exe so laptops use your dedicated NVIDIA/AMD GPU instead of slow integrated graphics.</source>
        <translation>Прописывает в Windows режим «Высокая производительность» для Java, чтобы ноутбук запускал игру на видеокарте NVIDIA/AMD, а не на встроенной графике.</translation>
    </message>
    <message>
        <source>Applies authlib-injector so custom skins, capes, and multiplayer authentication work with Ely.by or offline profiles.</source>
        <translation>Подключает модуль authlib-injector, чтобы работали скины, плащи и вход через Ely.by или офлайн-аккаунты.</translation>
    </message>
    <message>
        <source>Opens a guided diagnostic report if Minecraft crashes, highlighting conflicting mods or Java issues.</source>
        <translation>Открывает понятный разбор при вылете Minecraft и подсказывает, какой мод или настройка Java вызвали ошибку.</translation>
    </message>
    <message>
        <source>Shares a single datapacks folder across every singleplayer world in this instance (requires a global datapack mod).</source>
        <translation>Использует одну общую папку датапаков для всех одиночных миров сборки (требует мод на глобальные датапаки).</translation>
    </message>
    <message>
        <source>Patches legacy skin and authentication URLs for very old Minecraft versions (beta / 1.5 and earlier).</source>
        <translation>Исправляет старые адреса скинов и авторизации для древних версий Minecraft (Beta / 1.5 и старше).</translation>
    </message>
    <message>
        <source>Uses your system's GLFW window/input library instead of the bundled one. Useful mainly on Linux or custom setups.</source>
        <translation>Использует системную библиотеку окна и ввода GLFW вместо встроенной. Нужно в основном на Linux.</translation>
    </message>
    <message>
        <source>Uses your system's OpenAL audio library if game sound fails or crackles with the bundled driver.</source>
        <translation>Использует системный звуковой движок OpenAL вместо встроенного — помогает, если в игре пропадает или хрипит звук.</translation>
    </message>
    <message>
        <source>Shell command executed right BEFORE Minecraft starts (e.g. syncing files or starting a helper script).</source>
        <translation>Системная команда, запускаемая ДО старта Minecraft (например, для запуска вспомогательного скрипта).</translation>
    </message>
    <message>
        <source>Prefix command that wraps the Java launch command (for tools like gamemoderun or mangohud).</source>
        <translation>Команда-обёртка перед строкой запуска Java (обычно используется на Linux для GameMode или MangoHud).</translation>
    </message>
    <message>
        <source>Shell command executed AFTER Minecraft closes.</source>
        <translation>Системная команда, запускаемая ПОСЛЕ выхода из Minecraft.</translation>
    </message>
    <message>
        <source>Automatically tests mirror servers and chooses the fastest working source for game metadata and libraries.</source>
        <translation>Автоматически проверяет зеркала загрузки и выбирает самый быстрый рабочий сервер для файлов и библиотек игры.</translation>
    </message>
    <message>
        <source>Extracts the official CurseForge API key so the launcher can download modpacks that restrict third-party access.</source>
        <translation>Получает официальный ключ CurseForge API, чтобы лаунчер мог напрямую скачивать моды и сборки с ограничениями.</translation>
    </message>
    <message>
        <source>Website used when you click Upload Log to share crash logs with friends or support.</source>
        <translation>Сервис, куда загружается журнал ошибок при нажатии кнопки «Загрузить отчёт», чтобы поделиться ссылкой.</translation>
    </message>
    <message>
        <source>If a mod is blocked on CurseForge API, automatically looks up the same mod version on Modrinth.</source>
        <translation>Если мод закрыт на CurseForge для сторонних программ, автоматически ищет эту же версию мода на Modrinth.</translation>
    </message>
    <message>
        <source>Checks metadata servers on every game launch so updated loader manifests apply immediately.</source>
        <translation>Обновляет списки версий и библиотек с серверов при каждом запуске игры.</translation>
    </message>
    <message>
        <source>Custom Microsoft Azure OAuth Client ID. Leave empty unless you host your own app registration.</source>
        <translation>Свой идентификатор приложения Microsoft Azure OAuth. Оставьте пустым, если обычный вход уже работает.</translation>
    </message>
    <message>
        <source>Custom Ely.by OAuth Client ID. Leave empty unless default Ely.by sign-in requires an override.</source>
        <translation>Свой Client ID приложения Ely.by OAuth. Оставьте пустым, если используете стандартный вход.</translation>
    </message>
    <message>
        <source>Routes launcher downloads through a SOCKS5 tunnel. Note: Minecraft itself ignores launcher proxy settings.</source>
        <translation>Направляет загрузки лаунчера через прокси SOCKS5. Сама игра Minecraft эти настройки не использует.</translation>
    </message>
    <message>
        <source>Routes launcher downloads through an HTTP/HTTPS proxy server.</source>
        <translation>Направляет загрузки самого лаунчера через HTTP/HTTPS-прокси.</translation>
    </message>
    <message>
        <source>External editor opened when clicking Edit on component JSON manifests in the Version tab.</source>
        <translation>Внешний текстовый редактор, который открывается при нажатии «Изменить» для JSON-файлов во вкладке «Версия».</translation>
    </message>
    <message>
        <source>Java profiler used via the Launch dropdown menu to diagnose CPU or memory bottlenecks inside Minecraft.</source>
        <translation>Инструмент профилирования Java (через меню «Запуск») для поиска причин нагрузки на процессор и память в игре.</translation>
    </message>
    <message>
        <source>Free VisualVM tool for inspecting live Java heap usage and thread activity during launch.</source>
        <translation>Бесплатная утилита VisualVM для просмотра потребления памяти и потоков Java в реальном времени.</translation>
    </message>
    <message>
        <source>Standard Classic model uses 4-pixel wide arms (Steve). Slim model uses 3-pixel arms (Alex).</source>
        <translation>Обычная модель (Classic) — широкие руки 4 пикселя (Стив). Узкая (Slim) — тонкие руки 3 пикселя (Алекс).</translation>
    </message>
    <message>
        <source>Imports a skin (and cape if worn) from an official Java Edition player username.</source>
        <translation>Загружает скин (и плащ, если есть) по нику официального игрока Minecraft Java Edition.</translation>
    </message>
    <message>
        <source>Shows the modpack and server you are currently playing in your Discord profile status. Works automatically when Discord is running.</source>
        <translation>Показывает в профиле Discord сборку и сервер, на котором вы сейчас играете. Работает автоматически, когда запущен Discord.</translation>
    </message>
</context>
</TS>
