#include "language.h"
#include "settings.h"
#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <atomic>

static bool useChinese() {
    const auto preference = savedInterfaceLanguage();
    if (preference != "system")
        return preference == "zh_CN";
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

static std::atomic_bool &activeChinese() {
    static std::atomic_bool chinese{useChinese()};
    return chinese;
}

extern "C" bool fastmark_uses_chinese() {
    return activeChinese().load();
}

Translations::Translations() {
    Q_INIT_RESOURCE(translations);
    apply();
}

void Translations::apply() {
    const bool chinese = useChinese();
    activeChinese().store(chinese);
    if (chinese == installed)
        return;
    if (chinese) {
        if (!qt.isEmpty() || qt.load("qtbase_zh_CN", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
            QCoreApplication::installTranslator(&qt);
        if (!fastmark.isEmpty() || fastmark.load(":/fastmark/fastmark_zh_CN.qm"))
            QCoreApplication::installTranslator(&fastmark);
    } else {
        QCoreApplication::removeTranslator(&fastmark);
        QCoreApplication::removeTranslator(&qt);
    }
    installed = chinese;
}
