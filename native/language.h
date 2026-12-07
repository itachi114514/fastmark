#pragma once
#include <QTranslator>

class Translations {
  public:
    Translations();
    void apply();

  private:
    QTranslator qt, fastmark;
    bool installed = false;
};

extern "C" bool fastmark_uses_chinese();
