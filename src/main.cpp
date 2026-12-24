#include <QApplication>
#include <QIcon>
#include <QLockFile>
#include <QMessageBox>
#include "dexorgan/platform.h"
#include "ui/main_window.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("DexOrgan");
    const auto base = toPath(QCoreApplication::applicationDirPath());
    try {
        const auto data = dex::platform::data_dir();
        std::filesystem::create_directories(data);
        QLockFile lock(qs(data / "app.lock"));
        if (!lock.tryLock(100)) return 0;  // already running
        app.setWindowIcon(QIcon(qs(base / "assets" / "logo" / "dexorgan.ico")));
        app.setStyleSheet(
            "QWidget{color:#f2f2f2;font-family:'Segoe UI';font-size:13px;background:transparent;}"
            "QLineEdit,QComboBox,QSpinBox{background:rgba(0,0,0,90);border:1px solid rgba(255,255,255,55);border-radius:10px;padding:5px 8px;}"
            "QTableView,QTreeWidget,QListWidget{background:rgba(0,0,0,70);border:none;border-radius:16px;gridline-color:transparent;"
            "selection-background-color:rgba(255,255,255,55);selection-color:#ffffff;}"
            "QHeaderView::section{background:#2a2a2d;border:none;padding:5px;}"
            "QDialog,QMessageBox,QMenu,QToolTip,QComboBox QAbstractItemView{background:#222225;}"
            "QMessageBox QPushButton{border:1px solid #777;border-radius:8px;padding:5px 18px;}");
        dex::Database db(data / "dexorgan.db", base / "config");
        dex::Organizer organizer(db, dex::platform::desktop_dir());
        const auto review = organizer.recover();
        std::filesystem::create_directories(data / "custom_icons");
        MainWindow window(db, organizer, data / "custom_icons");
        window.show();
        if (!review.empty()) {
            QString text = "Some moves were interrupted. Please check:";
            for (const auto& line : review) text += "\n" + qs(line);
            QMessageBox::warning(&window, "DexOrgan", text);
        }
        return app.exec();
    } catch (const std::exception& e) {
        QMessageBox::critical(nullptr, "DexOrgan", QString::fromUtf8(e.what()));
        return 1;
    }
}
