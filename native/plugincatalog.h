#pragma once

#include <QDir>
#include <QUrl>
class QTemporaryDir;

class QWidget;

bool validPluginId(const QString &id);
bool pluginInstalled(const QList<QDir> &roots, const QString &id);
QString installStagedPlugin(const QList<QDir> &roots, const QTemporaryDir &staging, const QString &id);
QString installPluginFolder(const QList<QDir> &roots, const QString &path);
QStringList browsePluginCatalog(QWidget *parent, const QList<QDir> &roots, const QUrl &catalog = {});
