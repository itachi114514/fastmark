#include "language.h"
#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

extern "C" bool fastmark_uses_chinese() {
    auto languages = QLocale::system().uiLanguages();
#ifdef Q_OS_WIN
    // The Windows locale backend gets its preferences from the OS.
    const auto preferred = qEnvironmentVariable("LANGUAGE").split(':', Qt::SkipEmptyParts);
    languages = preferred + languages;
#endif
    for (const auto &tag : languages) {
        const auto language = QLocale(tag).language();
        if (language == QLocale::Chinese)
            return true;
        if (language == QLocale::English || tag == "C")
            return false;
    }
    return false;
}

void installTranslations(QCoreApplication &app) {
    if (!fastmark_uses_chinese())
        return;

    Q_INIT_RESOURCE(translations);
    auto *qt = new QTranslator(&app);
    if (qt->load("qtbase_zh_CN", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(qt);
    auto *fastmark = new QTranslator(&app);
    if (fastmark->load(":/fastmark/fastmark_zh_CN.qm"))
        app.installTranslator(fastmark);
}
