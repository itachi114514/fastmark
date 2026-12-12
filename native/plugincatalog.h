#pragma once

#include <QDir>
#include <QUrl>
#include <functional>
class QTemporaryDir;

class QWidget;

bool validPluginId(const QString &id);
bool pluginInstalled(const QList<QDir> &roots, const QString &id);
QString installStagedPlugin(const QList<QDir> &roots, const QTemporaryDir &staging, const QString &id);
QString installPluginFolder(const QList<QDir> &roots, const QString &path);
QWidget *createPluginCatalog(QWidget *parent, const QList<QDir> &roots, std::function<void(const QString &)> installed,
                             const QUrl &catalog = {});
