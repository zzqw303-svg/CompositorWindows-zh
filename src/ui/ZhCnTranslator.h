#pragma once

#include <QString>

class QApplication;
class QObject;

namespace compositor::ui {

void installZhCnLocalization(QApplication& app);
QString zhCn(const QString& text);
QString zhCn(const char* utf8Text);
QString zhOriginalText(const QObject* object, const QString& fallback = {});
void translateWidgetTree(QObject* root);

}
