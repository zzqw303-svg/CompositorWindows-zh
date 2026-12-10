#include "ZhCnTranslator.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QGroupBox>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>
#include <vector>

static void initializeZhCnResources() { Q_INIT_RESOURCE(zh_cn_i18n); }

namespace compositor::ui {
namespace {

struct PatternRule {
    QRegularExpression regex;
    QString replacement;
    std::vector<int> translateGroups;
};

struct Dictionary {
    bool loaded = false;
    bool disabled = false;
    QHash<QString, QString> exact;
    std::vector<PatternRule> patterns;
};

Dictionary& dictionary() {
    static Dictionary dict;
    return dict;
}

bool containsCjk(const QString& text) {
    for (const QChar ch : text) {
        const ushort code = ch.unicode();
        if ((code >= 0x4E00 && code <= 0x9FFF) || (code >= 0x3400 && code <= 0x4DBF)) {
            return true;
        }
    }
    return false;
}

void mergeJsonFile(Dictionary& dict, const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return;
    QJsonParseError err{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return;
    const auto root = doc.object();

    if (const auto exactVal = root.value(QString::fromUtf8("exact")); exactVal.isObject()) {
        const auto exactObj = exactVal.toObject();
        for (auto it = exactObj.begin(); it != exactObj.end(); ++it) {
            if (it.value().isString()) {
                dict.exact.insert(it.key(), it.value().toString());
            }
        }
    }

    if (const auto patVal = root.value(QString::fromUtf8("patterns")); patVal.isArray()) {
        const auto arr = patVal.toArray();
        for (const auto& item : arr) {
            if (!item.isObject()) continue;
            const auto obj = item.toObject();
            const QString regexStr = obj.value(QString::fromUtf8("regex")).toString();
            const QString replStr = obj.value(QString::fromUtf8("replace")).toString();
            if (regexStr.isEmpty()) continue;
            QRegularExpression rx(regexStr);
            if (!rx.isValid()) continue;
            PatternRule rule{std::move(rx), replStr, {}};
            if (const auto groupsVal = obj.value(QString::fromUtf8("translateGroups")); groupsVal.isArray()) {
                for (const auto& g : groupsVal.toArray()) {
                    if (g.isDouble()) rule.translateGroups.push_back(g.toInt());
                }
            }
            dict.patterns.push_back(std::move(rule));
        }
    }
}

void ensureLoaded() {
    auto& dict = dictionary();
    if (dict.loaded) return;
    dict.loaded = true;
    if (qEnvironmentVariableIntValue("COMPOSITOR_DISABLE_ZH") != 0) {
        dict.disabled = true;
        return;
    }
    initializeZhCnResources();
    mergeJsonFile(dict, QString::fromUtf8(":/assets/i18n/zh_CN.json"));
    if (QCoreApplication::instance()) {
        const QString external = QCoreApplication::applicationDirPath() + QString::fromUtf8("/zh_CN.json");
        if (QFile::exists(external)) {
            mergeJsonFile(dict, external);
        }
    }
}

QString stripMnemonic(const QString& s) {
    QString out;
    out.reserve(s.size());
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (s[i] == QLatin1Char('&')) {
            if (i + 1 < s.size() && s[i + 1] == QLatin1Char('&')) {
                out.append(QLatin1Char('&'));
                ++i;
            }
            continue;
        }
        out.append(s[i]);
    }
    return out;
}

QString translateImpl(const QString& input, int depth) {
    ensureLoaded();
    const auto& dict = dictionary();
    if (dict.disabled || input.isEmpty() || depth > 3) return input;

    if (const auto it = dict.exact.constFind(input); it != dict.exact.constEnd()) {
        return it.value();
    }

    if (containsCjk(input)) return input;

    const QString trimmed = input.trimmed();
    if (trimmed != input && !trimmed.isEmpty()) {
        const QString translatedTrimmed = translateImpl(trimmed, depth + 1);
        if (translatedTrimmed != trimmed) {
            const qsizetype lead = input.indexOf(trimmed);
            const qsizetype trailStart = lead + trimmed.size();
            return input.left(lead) + translatedTrimmed + input.mid(trailStart);
        }
    }

    if (input.contains(QLatin1Char('&'))) {
        const QString plain = stripMnemonic(input);
        if (const auto it = dict.exact.constFind(plain); it != dict.exact.constEnd()) {
            return it.value();
        }
    }

    if (input.endsWith(QLatin1Char(':'))) {
        const QString base = input.left(input.size() - 1);
        if (const auto it = dict.exact.constFind(base); it != dict.exact.constEnd()) {
            return it.value() + QString::fromUtf8("：");
        }
    }

    if (input.endsWith(QString::fromUtf8("..."))) {
        const QString base = input.left(input.size() - 3);
        const QString withEllipsis = base + QString::fromUtf8("…");
        if (const auto it = dict.exact.constFind(withEllipsis); it != dict.exact.constEnd()) {
            return it.value();
        }
        if (const auto it = dict.exact.constFind(base); it != dict.exact.constEnd()) {
            return it.value() + QString::fromUtf8("…");
        }
    } else if (input.endsWith(QString::fromUtf8("…"))) {
        const QString base = input.left(input.size() - 1);
        if (const auto it = dict.exact.constFind(base); it != dict.exact.constEnd()) {
            return it.value() + QString::fromUtf8("…");
        }
    }

    const qsizetype parenPos = input.lastIndexOf(QString::fromUtf8(" ("));
    if (parenPos > 0 && input.endsWith(QLatin1Char(')'))) {
        const QString prefix = input.left(parenPos);
        const QString suffix = input.mid(parenPos);
        if (const auto it = dict.exact.constFind(prefix); it != dict.exact.constEnd()) {
            return it.value() + suffix;
        }
    }

    for (const auto& rule : dict.patterns) {
        const auto match = rule.regex.match(input);
        if (!match.hasMatch()) continue;
        QString out = rule.replacement;
        const int maxCap = match.lastCapturedIndex();
        for (int g = maxCap; g >= 1; --g) {
            QString cap = match.captured(g);
            for (int tg : rule.translateGroups) {
                if (tg == g) {
                    cap = translateImpl(cap, depth + 1);
                    break;
                }
            }
            out.replace(QString::fromUtf8("$%1").arg(g), cap);
        }
        return out;
    }

    return input;
}

bool isInsideFileDialog(const QWidget* widget) {
    for (const QWidget* cur = widget; cur; cur = cur->parentWidget()) {
        if (qobject_cast<const QFileDialog*>(cur)) return true;
    }
    return false;
}

bool isProtectedCombo(const QComboBox* combo) {
    if (!combo) return true;
    const QString name = combo->objectName();
    if (name == QString::fromUtf8("textStyle")
        || name == QString::fromUtf8("cropRatioChoice")
        || name == QString::fromUtf8("jpegMode")) {
        return true;
    }
    if (isInsideFileDialog(combo)) return true;
    return false;
}

bool isProtectedButton(const QAbstractButton* button) {
    if (!button) return true;
    return button->objectName() == QString::fromUtf8("textFont");
}

void saveRawText(QObject* object, const QString& raw) {
    if (object && !raw.isEmpty() && !containsCjk(raw) && !object->property("_zhRawText").isValid()) {
        object->setProperty("_zhRawText", raw);
    }
}

class ZhCnEventFilter final : public QObject {
public:
    using QObject::QObject;

    void translateObject(QObject* object) {
        if (!object || inGuard_) return;
        inGuard_ = true;
        translateObjectInternal(object);
        inGuard_ = false;
    }

    void translateSubtree(QObject* root) {
        if (!root || inGuard_) return;
        inGuard_ = true;
        translateSubtreeInternal(root);
        inGuard_ = false;
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (inGuard_ || !watched || !event) return false;
        switch (event->type()) {
        case QEvent::Polish:
        case QEvent::Show:
        case QEvent::WindowTitleChange:
        case QEvent::ToolTip:
        case QEvent::ToolTipChange:
        case QEvent::ActionAdded:
        case QEvent::ActionChanged:
        case QEvent::LayoutRequest:
            translateObject(watched);
            if (event->type() == QEvent::Show || event->type() == QEvent::Polish) {
                translateSubtree(watched);
            }
            break;
        default:
            break;
        }
        return false;
    }

private:
    void translateAction(QAction* action) {
        if (!action) return;
        const QString text = action->text();
        if (!text.isEmpty()) {
            const QString translated = translateImpl(text, 0);
            if (translated != text) {
                saveRawText(action, text);
                action->setText(translated);
            }
        }
        const QString tip = action->toolTip();
        if (!tip.isEmpty()) {
            const QString translated = translateImpl(tip, 0);
            if (translated != tip) action->setToolTip(translated);
        }
        const QString status = action->statusTip();
        if (!status.isEmpty()) {
            const QString translated = translateImpl(status, 0);
            if (translated != status) action->setStatusTip(translated);
        }
    }

    void translateCombo(QComboBox* combo) {
        if (isProtectedCombo(combo)) return;
        QSignalBlocker block(combo);
        const int count = combo->count();
        for (int i = 0; i < count; ++i) {
            const QString text = combo->itemText(i);
            const QString translated = translateImpl(text, 0);
            if (translated != text) combo->setItemText(i, translated);
        }
        if (auto* edit = combo->lineEdit()) {
            const QString ph = edit->placeholderText();
            const QString translated = translateImpl(ph, 0);
            if (translated != ph) edit->setPlaceholderText(translated);
        }
        if (!combo->property("_zhComboHooked").toBool() && combo->model()) {
            combo->setProperty("_zhComboHooked", true);
            QPointer<QComboBox> safeCombo(combo);
            connect(combo->model(), &QAbstractItemModel::rowsInserted, this, [this, safeCombo] {
                if (safeCombo) translateObject(safeCombo);
            });
        }
    }

    void translateDialogButtonBox(QDialogButtonBox* box) {
        if (!box) return;
        struct StdText { QDialogButtonBox::StandardButton id; const char* text; };
        static constexpr StdText kButtons[] = {
            {QDialogButtonBox::Ok, "确定"},
            {QDialogButtonBox::Cancel, "取消"},
            {QDialogButtonBox::Apply, "应用"},
            {QDialogButtonBox::Close, "关闭"},
            {QDialogButtonBox::Save, "保存"},
            {QDialogButtonBox::Open, "打开"},
            {QDialogButtonBox::Reset, "重置"},
            {QDialogButtonBox::RestoreDefaults, "恢复默认设置"},
            {QDialogButtonBox::Yes, "是"},
            {QDialogButtonBox::No, "否"},
            {QDialogButtonBox::Discard, "放弃"},
        };
        for (const auto& entry : kButtons) {
            if (auto* btn = box->button(entry.id)) {
                const QString current = btn->text();
                const QString desired = QString::fromUtf8(entry.text);
                if (current != desired && !containsCjk(current)) {
                    saveRawText(btn, current);
                    btn->setText(desired);
                }
            }
        }
    }

    void translateObjectInternal(QObject* object) {
        if (auto* action = qobject_cast<QAction*>(object)) {
            translateAction(action);
            return;
        }
        auto* widget = qobject_cast<QWidget*>(object);
        if (!widget) return;

        const QString title = widget->windowTitle();
        if (!title.isEmpty()) {
            const QString translated = translateImpl(title, 0);
            if (translated != title) widget->setWindowTitle(translated);
        }
        const QString tip = widget->toolTip();
        if (!tip.isEmpty()) {
            const QString translated = translateImpl(tip, 0);
            if (translated != tip) widget->setToolTip(translated);
        }
        const QString status = widget->statusTip();
        if (!status.isEmpty()) {
            const QString translated = translateImpl(status, 0);
            if (translated != status) widget->setStatusTip(translated);
        }

        for (auto* action : widget->actions()) {
            translateAction(action);
        }

        if (auto* menu = qobject_cast<QMenu*>(widget)) {
            const QString mtitle = menu->title();
            const QString translated = translateImpl(mtitle, 0);
            if (translated != mtitle) {
                saveRawText(menu->menuAction(), mtitle);
                menu->setTitle(translated);
            }
            if (!menu->property("_zhMenuHooked").toBool()) {
                menu->setProperty("_zhMenuHooked", true);
                QPointer<QMenu> safeMenu(menu);
                connect(menu, &QMenu::aboutToShow, this, [this, safeMenu] {
                    if (safeMenu) translateSubtree(safeMenu);
                });
            }
        } else if (auto* label = qobject_cast<QLabel*>(widget)) {
            const QString text = label->text();
            const QString translated = translateImpl(text, 0);
            if (translated != text) label->setText(translated);
        } else if (auto* button = qobject_cast<QAbstractButton*>(widget)) {
            if (!isProtectedButton(button)) {
                const QString text = button->text();
                const QString translated = translateImpl(text, 0);
                if (translated != text) {
                    saveRawText(button, text);
                    button->setText(translated);
                }
            }
        } else if (auto* group = qobject_cast<QGroupBox*>(widget)) {
            const QString gtitle = group->title();
            const QString translated = translateImpl(gtitle, 0);
            if (translated != gtitle) group->setTitle(translated);
        } else if (auto* line = qobject_cast<QLineEdit*>(widget)) {
            const QString ph = line->placeholderText();
            const QString translated = translateImpl(ph, 0);
            if (translated != ph) line->setPlaceholderText(translated);
        } else if (auto* combo = qobject_cast<QComboBox*>(widget)) {
            translateCombo(combo);
        } else if (auto* box = qobject_cast<QDialogButtonBox*>(widget)) {
            translateDialogButtonBox(box);
        } else if (auto* tabs = qobject_cast<QTabWidget*>(widget)) {
            for (int i = 0; i < tabs->count(); ++i) {
                const QString t = tabs->tabText(i);
                const QString translated = translateImpl(t, 0);
                if (translated != t) tabs->setTabText(i, translated);
            }
        } else if (auto* bar = qobject_cast<QTabBar*>(widget)) {
            for (int i = 0; i < bar->count(); ++i) {
                const QString t = bar->tabText(i);
                const QString translated = translateImpl(t, 0);
                if (translated != t) bar->setTabText(i, translated);
            }
        } else if (auto* statusBar = qobject_cast<QStatusBar*>(widget)) {
            const QString msg = statusBar->currentMessage();
            const QString translated = translateImpl(msg, 0);
            if (translated != msg) statusBar->showMessage(translated);
            if (!statusBar->property("_zhStatusHooked").toBool()) {
                statusBar->setProperty("_zhStatusHooked", true);
                QPointer<QStatusBar> safeBar(statusBar);
                connect(statusBar, &QStatusBar::messageChanged, this, [this, safeBar](const QString& text) {
                    if (!safeBar || inGuard_ || text.isEmpty()) return;
                    const QString tr = translateImpl(text, 0);
                    if (tr != text) {
                        inGuard_ = true;
                        safeBar->showMessage(tr);
                        inGuard_ = false;
                    }
                });
            }
        } else if (auto* table = qobject_cast<QTableWidget*>(widget)) {
            for (int c = 0; c < table->columnCount(); ++c) {
                if (auto* item = table->horizontalHeaderItem(c)) {
                    const QString t = item->text();
                    const QString translated = translateImpl(t, 0);
                    if (translated != t) item->setText(translated);
                }
            }
        } else if (auto* tree = qobject_cast<QTreeWidget*>(widget)) {
            if (auto* hdr = tree->headerItem()) {
                for (int c = 0; c < tree->columnCount(); ++c) {
                    const QString t = hdr->text(c);
                    const QString translated = translateImpl(t, 0);
                    if (translated != t) hdr->setText(c, translated);
                }
            }
        }
    }

    void translateSubtreeInternal(QObject* root) {
        if (!root) return;
        translateObjectInternal(root);
        const auto children = root->children();
        for (QObject* child : children) {
            if (qobject_cast<QWidget*>(child) || qobject_cast<QAction*>(child)) {
                translateSubtreeInternal(child);
            }
        }
    }

    bool inGuard_ = false;
};

ZhCnEventFilter*& globalFilter() {
    static ZhCnEventFilter* instance = nullptr;
    return instance;
}

} // namespace

void installZhCnLocalization(QApplication& app) {
    ensureLoaded();
    if (dictionary().disabled) return;
    if (!globalFilter()) {
        globalFilter() = new ZhCnEventFilter(&app);
        app.installEventFilter(globalFilter());
    }
}

QString zhCn(const QString& text) {
    return translateImpl(text, 0);
}

QString zhCn(const char* utf8Text) {
    return utf8Text ? translateImpl(QString::fromUtf8(utf8Text), 0) : QString{};
}

QString zhOriginalText(const QObject* object, const QString& fallback) {
    if (object) {
        const auto raw = object->property("_zhRawText");
        if (raw.isValid()) return raw.toString();
    }
    return fallback;
}

void translateWidgetTree(QObject* root) {
    if (globalFilter() && root) {
        globalFilter()->translateSubtree(root);
    }
}

} // namespace compositor::ui
