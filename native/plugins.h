#pragma once
#include "fastmarkplugin.h"
#include <QMap>
#include <QDir>
#include <memory>
#include <map>

class Editor;
class QSplitter;

class Plugins {
  public:
    Plugins(Editor &editor, QSplitter *splitter, FastmarkContext context, bool bypass, const QString &directory);
    ~Plugins();
    void manage();
    void restoreTranslations();

  private:
    struct Package;
    Editor &editor;
    QSplitter *splitter;
    FastmarkContext context;
    QFont sourceFont;
    bool bypass;
    QList<QDir> roots;
    QPalette appliedPalette;
    QString appliedSourceFont, appliedPreviewFont, appliedSplit;
    std::map<QString, std::unique_ptr<Package>> active;
    QMap<QString, QString> failures;
    void apply(const QStringList &ids);
};
