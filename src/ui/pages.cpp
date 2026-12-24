#include "ui/pages.h"

#include <QAbstractTableModel>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QSlider>
#include <QSpinBox>
#include <QTableView>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include "dexorgan/platform.h"
#include "ui/main_window.h"

using namespace dex;

namespace {
const char* statusText(PlanStatus s) {
    switch (s) {
        case PlanStatus::Unknown: return "Unknown, stays in place";
        case PlanStatus::Ready: return "Ready";
        case PlanStatus::Renamed: return "Name conflict, will be renamed";
        case PlanStatus::InvalidDestination: return "Destination not allowed";
        case PlanStatus::Moved: return "Moved";
        case PlanStatus::Skipped: return "Skipped (changed or in use)";
        case PlanStatus::Failed: return "Failed";
    }
    return "";
}
QString size(std::uintmax_t bytes) { return QLocale(QLocale::English).formattedDataSize(qint64(bytes)); }

GlassButton* button(QHBoxLayout* row, MainWindow& w, const QString& text, std::function<void()> action) {
    auto* b = new GlassButton(text);
    QObject::connect(b, &QAbstractButton::clicked, b, [&w, action = std::move(action)] {
        try { action(); } catch (const std::exception& e) { w.setStatus(qs(std::string(e.what()))); }
    });
    row->addWidget(b);
    return b;
}

bool confirmed(QWidget* parent, const QString& question) {
    return QMessageBox::question(parent, "DexOrgan", question) == QMessageBox::Yes;
}

class PlanModel : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;
    std::vector<PlanItem> items;
    void set(std::vector<PlanItem> next) { beginResetModel(); items = std::move(next); endResetModel(); }
    void refresh() { beginResetModel(); endResetModel(); }
    int rowCount(const QModelIndex& p = {}) const override { return p.isValid() ? 0 : int(items.size()); }
    int columnCount(const QModelIndex& = {}) const override { return 7; }
    QVariant headerData(int s, Qt::Orientation o, int role) const override {
        static const char* names[] = {"File", "Type", "Size", "Category", "Current path", "Destination", "Status"};
        if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
        return QString(names[s]);
    }
    Qt::ItemFlags flags(const QModelIndex& i) const override {
        Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (i.column() == 0 && !items[i.row()].destination.empty()) f |= Qt::ItemIsUserCheckable;
        return f;
    }
    QVariant data(const QModelIndex& i, int role) const override {
        const auto& x = items[i.row()];
        if (role == Qt::CheckStateRole && i.column() == 0) return x.selected ? Qt::Checked : Qt::Unchecked;
        if (role != Qt::DisplayRole && role != Qt::ToolTipRole) return {};
        switch (i.column()) {
            case 0: return qs(x.entry.path.filename());
            case 1: return qs(x.entry.path.extension());
            case 2: return size(x.entry.size);
            case 3: return qs(x.category);
            case 4: return qs(x.entry.path.parent_path());
            case 5: return qs(x.destination);
            default: return x.detail.empty() ? QString(statusText(x.status)) : qs(x.detail);
        }
    }
    bool setData(const QModelIndex& i, const QVariant& v, int role) override {
        if (role != Qt::CheckStateRole || items[i.row()].destination.empty()) return false;
        items[i.row()].selected = v.toInt() == Qt::Checked;
        emit dataChanged(i, i);
        return true;
    }
};

QWidget* dashboard(MainWindow& w) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* label = new QLabel("Scanning...");
    label->setWordWrap(true);
    layout->addWidget(label);
    layout->addStretch();
    auto items = std::make_shared<std::vector<PlanItem>>();
    QPointer<QLabel> target(label);
    w.runAsync([&w, items](std::stop_token stop) { *items = w.organizer().plan(stop); },
        [&w, items, target] {
            if (!target) return;
            std::size_t known = 0, links = 0, organized = 0;
            std::uintmax_t bytes = 0;
            for (const auto& i : *items) {
                known += !i.category.empty();
                links += i.entry.path.extension() == ".lnk" || i.entry.path.extension() == ".url";
                bytes += i.entry.size;
            }
            QString recent;
            for (const auto& op : w.db().operations(1000)) organized += op.status == "done";
            for (const auto& op : w.db().operations(5))
                recent += "<br>" + qs(op.timestamp + "  " + op.status + "  " + to_utf8(op.source.filename())).toHtmlEscaped();
            target->setText(QString("<h2>Dashboard</h2>Files on desktop: %1<br>Recognised: %2<br>Unknown: %3<br>"
                                    "Shortcuts: %4<br>Storage used: %5<br>Organized (recent history): %6<br>"
                                    "Desktop: %7<h3>Recent operations</h3>%8")
                .arg(items->size()).arg(known).arg(items->size() - known).arg(links).arg(size(bytes)).arg(organized)
                .arg(qs(w.organizer().desktop()).toHtmlEscaped(), recent));
        });
    return page;
}

QWidget* organize(MainWindow& w) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* top = new QHBoxLayout;
    auto* bottom = new QHBoxLayout;
    auto* table = new QTableView;
    auto* model = new PlanModel(page);
    table->setModel(model);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    auto* category = new QComboBox;
    for (const auto& c : w.db().categories()) category->addItem(qs(c.id));
    QPointer<PlanModel> guard(model);

    button(top, w, "Scan Desktop", [&w, guard] {
        auto items = std::make_shared<std::vector<PlanItem>>();
        w.runAsync([&w, items](std::stop_token stop) { *items = w.organizer().plan(stop); },
            [&w, items, guard] {
                w.setStatus(QString("%1 files found. Review the preview.").arg(items->size()));
                if (guard) guard->set(std::move(*items));
            });
    });
    button(top, w, "Organize Selected...", [&w, guard, page] {
        if (!guard) return;
        int count = 0;
        for (const auto& i : guard->items) count += i.selected;
        if (!count || !confirmed(page, QString("Move %1 file(s) to the destinations shown?").arg(count))) return;
        auto items = std::make_shared<std::vector<PlanItem>>(guard->items);
        auto result = std::make_shared<Result>();
        w.runAsync([&w, items, result](std::stop_token stop) {
                *result = w.organizer().execute(*items, stop, [&w](std::size_t done, std::size_t total) {
                    w.postStatus(QString("Moving %1 of %2").arg(done).arg(total));
                });
            },
            [&w, items, result, guard] {
                QString text = QString("%1 file(s) moved.").arg(result->moved);
                for (const auto& e : result->errors) text += " " + qs(e);
                w.setStatus(text);
                if (guard) guard->set(std::move(*items));
            });
    });
    top->addStretch();

    const auto apply = [&w, guard, table](const std::function<void(PlanItem&, std::set<fs::path>&)>& change) {
        if (!guard) return;
        std::set<int> rows;
        for (const auto& i : table->selectionModel()->selectedRows()) rows.insert(i.row());
        std::set<fs::path> taken;
        for (int r = 0; r < guard->rowCount(); ++r)
            if (!rows.count(r) && !guard->items[r].destination.empty()) taken.insert(guard->items[r].destination);
        for (int r : rows) change(guard->items[r], taken);
        guard->refresh();
    };
    bottom->addWidget(category);
    button(bottom, w, "Set Category", [&w, category, apply] {
        const auto id = category->currentText().toStdString();
        apply([&](PlanItem& item, std::set<fs::path>& taken) { w.organizer().set_category(item, id, taken); });
    });
    button(bottom, w, "Set Destination...", [&w, apply, page] {
        const auto folder = QFileDialog::getExistingDirectory(page, "Destination folder");
        if (folder.isEmpty()) return;
        apply([&](PlanItem& item, std::set<fs::path>& taken) { w.organizer().set_destination(item, toPath(folder), taken); });
    });
    bottom->addStretch();
    layout->addLayout(top);
    layout->addWidget(table, 1);
    layout->addLayout(bottom);
    return page;
}

QWidget* categories(MainWindow& w) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    auto* name = new QLineEdit;
    name->setPlaceholderText("Category name");
    auto* search = new QLineEdit;
    search->setPlaceholderText("Search icons");
    auto* gallery = new QListWidget;
    gallery->setViewMode(QListView::IconMode);
    gallery->setResizeMode(QListView::Adjust);
    gallery->setIconSize({32, 32});
    gallery->setMaximumHeight(120);
    auto* preview = new QLabel;
    preview->setFixedSize(52, 52);

    const auto current = [tree] {
        return tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole).toString().toStdString() : std::string();
    };
    const auto fill = [&w, tree] {
        const QString keep = tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole).toString() : QString();
        tree->clear();
        const auto all = w.db().categories();
        std::function<void(const std::string&, QTreeWidgetItem*)> add = [&](const std::string& parent, QTreeWidgetItem* at) {
            for (const auto& c : all) {
                if (c.parent != parent) continue;
                auto* item = at ? new QTreeWidgetItem(at) : new QTreeWidgetItem(tree);
                item->setText(0, qs(c.name));
                item->setIcon(0, iconPixmap(qs(c.icon), 24, w.customIcons()));
                item->setData(0, Qt::UserRole, qs(c.id));
                add(c.id, item);
                if (qs(c.id) == keep) tree->setCurrentItem(item);
            }
        };
        add("", nullptr);
        tree->expandAll();
    };
    const auto icons = [&w, gallery, search] {
        gallery->clear();
        QStringList names = builtinIconNames();
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(w.customIcons(), ec)) names << "custom:" + qs(e.path().filename());
        for (const auto& n : names) {
            if (!n.contains(search->text(), Qt::CaseInsensitive)) continue;
            auto* item = new QListWidgetItem(iconPixmap(n, 32, w.customIcons()), "", gallery);
            item->setData(Qt::UserRole, n);
            item->setToolTip(n);
        }
    };
    QObject::connect(search, &QLineEdit::textChanged, page, icons);
    QObject::connect(gallery, &QListWidget::currentItemChanged, page, [&w, preview](QListWidgetItem* item) {
        if (item) preview->setPixmap(iconPixmap(item->data(Qt::UserRole).toString(), 48, w.customIcons()));
    });

    auto* row = new QHBoxLayout;
    button(row, w, "Add", [&w, name, fill] { w.db().add_category(name->text().toStdString()); fill(); });
    button(row, w, "Add Sub", [&w, name, current, fill] {
        if (!current().empty()) { w.db().add_category(name->text().toStdString(), current()); fill(); }
    });
    button(row, w, "Rename", [&w, name, current, fill] {
        if (!current().empty()) { w.db().rename_category(current(), name->text().toStdString()); fill(); }
    });
    button(row, w, "Delete", [&w, current, fill, page] {
        if (!current().empty() && confirmed(page, "Delete this category, its subcategories and rules? Files are not touched.")) {
            w.db().delete_category(current());
            fill();
        }
    });
    button(row, w, "Up", [&w, current, fill] { w.db().move_category(current(), -1); fill(); });
    button(row, w, "Down", [&w, current, fill] { w.db().move_category(current(), 1); fill(); });
    button(row, w, "Destination...", [&w, current, page] {
        if (current().empty()) return;
        const auto folder = QFileDialog::getExistingDirectory(page, "Destination (cancel to keep the current one)");
        if (folder.isEmpty()) return;
        if (!is_allowed_destination(toPath(folder))) { w.setStatus("That folder is protected."); return; }
        w.db().set_destination(current(), folder.toStdString());
    });

    auto* iconRow = new QHBoxLayout;
    button(iconRow, w, "Assign Icon", [&w, gallery, current, fill] {
        if (current().empty() || !gallery->currentItem()) return;
        w.db().set_icon(current(), gallery->currentItem()->data(Qt::UserRole).toString().toStdString());
        fill();
    });
    button(iconRow, w, "Default Icon", [&w, current, fill] {
        if (current().empty()) return;
        w.db().reset_icon(current());
        remove_folder_icon(w.organizer().folder_for(current()));
        fill();
    });
    button(iconRow, w, "Import PNG/ICO...", [&w, icons, page] {
        const auto file = QFileDialog::getOpenFileName(page, "Import icon", {}, "Icons (*.png *.ico)");
        if (!file.isEmpty()) { import_icon(toPath(file), w.customIcons()); icons(); }
    });
    button(iconRow, w, "Apply to Explorer Folder", [&w, current] {
        if (current().empty()) return;
        const auto folder = w.organizer().folder_for(current());
        if (!fs::is_directory(folder)) { w.setStatus("Move a file there first; the folder does not exist yet."); return; }
        const QString icon = qs(w.db().category(current())->icon);
        std::string ico;
        if (icon.startsWith("custom:") && icon.endsWith(".ico")) {
            std::ifstream in(w.customIcons() / toPath(icon.mid(7)).filename(), std::ios::binary);
            ico.assign(std::istreambuf_iterator<char>(in), {});
        } else {
            std::vector<std::string> pngs;
            for (int s : {16, 32, 48, 256}) {
                QByteArray bytes;
                QBuffer buffer(&bytes);
                buffer.open(QIODevice::WriteOnly);
                iconPixmap(icon, s, w.customIcons()).save(&buffer, "PNG");
                pngs.push_back(bytes.toStdString());
            }
            ico = pack_ico(pngs);
        }
        apply_folder_icon(folder, ico);
        w.setStatus("Folder icon applied.");
    });

    layout->addWidget(tree, 1);
    layout->addWidget(name);
    layout->addLayout(row);
    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(preview);
    searchRow->addWidget(search);
    layout->addLayout(searchRow);
    layout->addWidget(gallery);
    layout->addLayout(iconRow);
    fill();
    icons();
    return page;
}

QWidget* rules(MainWindow& w) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* list = new QListWidget;
    auto* tier = new QComboBox;
    tier->addItems({"User", "Name", "Extension", "Metadata"});
    auto* category = new QComboBox;
    for (const auto& c : w.db().categories()) category->addItem(qs(c.id));
    auto* extensions = new QLineEdit;
    extensions->setPlaceholderText("Extensions, space separated: .pdf .docx");
    auto* keywords = new QLineEdit;
    keywords->setPlaceholderText("Keywords, comma separated");
    auto* minMb = new QSpinBox;
    auto* older = new QSpinBox;
    auto* priority = new QSpinBox;
    minMb->setRange(0, 100000); minMb->setPrefix("Min MB: ");
    older->setRange(0, 36500); older->setPrefix("Older than days: ");
    priority->setRange(0, 100000); priority->setPrefix("Priority: ");
    auto* enabled = new QCheckBox("Enabled");
    enabled->setChecked(true);
    auto cache = std::make_shared<std::vector<Rule>>();

    const auto fill = [&w, list, cache] {
        *cache = w.db().rules();
        list->clear();
        for (const auto& r : *cache) {
            static const char* t[] = {"User", "Name", "Extension", "Metadata"};
            list->addItem(QString("%1 #%2 -> %3: %4 %5%6").arg(t[int(r.tier)]).arg(r.priority)
                              .arg(qs(r.category), qs(r.keywords), qs(r.extensions), r.enabled ? QString() : QString(" (disabled)")));
        }
    };
    const auto selected = [list, cache]() -> Rule {
        const int i = list->currentRow();
        return i >= 0 && i < int(cache->size()) ? (*cache)[i] : Rule{};
    };
    QObject::connect(list, &QListWidget::currentRowChanged, page, [=](int i) {
        if (i < 0 || i >= int(cache->size())) return;
        const Rule& r = (*cache)[i];
        tier->setCurrentIndex(int(r.tier));
        category->setCurrentText(qs(r.category));
        extensions->setText(qs(r.extensions));
        keywords->setText(qs(r.keywords));
        minMb->setValue(int(r.min_size >> 20));
        older->setValue(r.older_than_days);
        priority->setValue(r.priority);
        enabled->setChecked(r.enabled);
    });
    const auto save = [=, &w](Rule r) {
        r.tier = static_cast<Tier>(tier->currentIndex());
        r.category = category->currentText().toStdString();
        r.extensions = extensions->text().trimmed().toStdString();
        r.keywords = keywords->text().replace(QChar(0x060C), QChar(',')).toStdString();
        r.min_size = std::uintmax_t(minMb->value()) << 20;
        r.older_than_days = older->value();
        r.priority = priority->value();
        r.enabled = enabled->isChecked();
        if (r.extensions.empty() && r.keywords.empty() && !r.min_size && !r.older_than_days) {
            w.setStatus("Add at least one condition.");
            return;
        }
        w.db().save_rule(r);
        fill();
    };
    auto* row = new QHBoxLayout;
    button(row, w, "Add", [save] { save(Rule{}); });
    button(row, w, "Save Changes", [save, selected] { const Rule r = selected(); if (r.id) save(r); });
    button(row, w, "Delete", [&w, selected, fill, page] {
        const Rule r = selected();
        if (r.id && confirmed(page, "Delete this rule?")) { w.db().delete_rule(r.id); fill(); }
    });
    row->addStretch();

    layout->addWidget(list, 1);
    auto* first = new QHBoxLayout;
    first->addWidget(tier); first->addWidget(category, 1); first->addWidget(priority); first->addWidget(enabled);
    layout->addLayout(first);
    layout->addWidget(extensions);
    layout->addWidget(keywords);
    auto* second = new QHBoxLayout;
    second->addWidget(minMb); second->addWidget(older);
    layout->addLayout(second);
    layout->addLayout(row);
    fill();
    return page;
}

QWidget* history(MainWindow& w) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* list = new QListWidget;
    const auto fill = [&w, list] {
        list->clear();
        for (const auto& op : w.db().operations()) {
            auto* item = new QListWidgetItem(QString("#%1  %2  %3  [%4]").arg(op.transaction)
                .arg(qs(op.timestamp), qs(op.source.filename()), qs(op.status)), list);
            item->setData(Qt::UserRole, qlonglong(op.id));
            item->setToolTip(qs(op.source) + "\n-> " + qs(op.destination) + "\n" + qs(op.detail));
        }
    };
    QPointer<QListWidget> alive(list);
    auto* row = new QHBoxLayout;
    const auto run = [&w, fill, alive](std::function<Result()> action) {
        auto result = std::make_shared<Result>();
        w.runAsync([action, result](std::stop_token) { *result = action(); }, [&w, result, fill, alive] {
            QString text = QString("%1 file(s) restored.").arg(result->moved);
            for (const auto& e : result->errors) text += " " + qs(e);
            w.setStatus(text);
            if (alive) fill();
        });
    };
    button(row, w, "Undo Last Operation", [&w, run] { run([&w] { return w.organizer().undo_last(); }); });
    button(row, w, "Undo Selected", [&w, run, list] {
        if (!list->currentItem()) return;
        const auto id = list->currentItem()->data(Qt::UserRole).toLongLong();
        run([&w, id] { w.organizer().undo(id); return Result{1, {}}; });
    });
    button(row, w, "Details", [list, page] {
        if (list->currentItem()) QMessageBox::information(page, "Operation", list->currentItem()->toolTip());
    });
    row->addStretch();
    layout->addWidget(list, 1);
    layout->addLayout(row);
    fill();
    return page;
}

QWidget* settings(MainWindow& w) {
    auto* page = new QWidget;
    auto* form = new QFormLayout(page);
    auto* profile = new QComboBox;
    profile->addItem("Ultra Low Memory", "ultra");
    profile->addItem("Balanced", "balanced");
    profile->addItem("Liquid", "liquid");
    profile->setCurrentIndex(std::max(0, profile->findData(qs(w.db().setting("profile", "balanced")))));
    auto* opacity = new QSlider(Qt::Horizontal);
    opacity->setRange(60, 100);
    opacity->setValue(qs(w.db().setting("opacity", "92")).toInt());
    auto* root = new QLineEdit(qs(w.db().setting("organize_root")));
    root->setPlaceholderText(qs(w.organizer().root()));
    auto* startup = new QCheckBox("Start with Windows");
    startup->setChecked(platform::startup_enabled());
    auto* row = new QHBoxLayout;
    button(row, w, "Save", [&w, profile, opacity, root, startup] {
        const auto chosen = root->text().trimmed();
        if (!chosen.isEmpty() && !is_allowed_destination(toPath(chosen))) {
            w.setStatus("The organize folder must be an absolute, unprotected path.");
            return;
        }
        w.db().set_setting("profile", profile->currentData().toString().toStdString());
        w.db().set_setting("opacity", std::to_string(opacity->value()));
        w.db().set_setting("organize_root", chosen.toStdString());
        platform::set_startup(startup->isChecked());
        w.applySettings();
        w.setStatus("Settings saved.");
    });
    button(row, w, "Back Up Database...", [&w, page] {
        const auto file = QFileDialog::getSaveFileName(page, "Backup", "dexorgan-backup.db", "Database (*.db)");
        if (file.isEmpty()) return;
        if (fs::exists(toPath(file))) { w.setStatus("Choose a new file name."); return; }
        w.db().backup(toPath(file));
        w.setStatus("Backup created.");
    });
    form->addRow("Performance profile", profile);
    form->addRow("Glass opacity", opacity);
    form->addRow("Organize folder", root);
    form->addRow(startup);
    form->addRow(row);
    return page;
}
}  // namespace

QWidget* makePage(int index, MainWindow& w) {
    switch (index) {
        case 1: return organize(w);
        case 2: return categories(w);
        case 3: return rules(w);
        case 4: return history(w);
        case 5: return settings(w);
        default: return dashboard(w);
    }
}
