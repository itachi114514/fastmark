#include "settings.h"
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSettings>
#include <QVBoxLayout>

namespace {
constexpr auto languageKey = "interface/language";

QSettings preferences() {
    // CLI help reads preferences before QApplication is constructed.
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, "Fastmark", "fastmark");
}
}

QString savedInterfaceLanguage() {
    const auto code = preferences().value(languageKey).toString();
    return code == "en" || code == "zh_CN" ? code : QStringLiteral("system");
}

bool editSettings(QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle(QCoreApplication::translate("Settings", "Settings"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *general = new QGroupBox(QCoreApplication::translate("Settings", "General"));
    auto *form = new QFormLayout(general);
    auto *language = new QComboBox;
    language->addItem(QCoreApplication::translate("Settings", "Follow system"), "system");
    language->addItem(QStringLiteral("English"), "en");
    language->addItem(QStringLiteral("简体中文"), "zh_CN");
    const auto initial = savedInterfaceLanguage();
    language->setCurrentIndex(language->findData(initial));
    form->addRow(QCoreApplication::translate("Settings", "Interface language"), language);
    layout->addWidget(general);
    layout->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.setMinimumWidth(360);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    if (language->currentData().toString() != initial)
        preferences().setValue(languageKey, language->currentData());
    return true;
}
