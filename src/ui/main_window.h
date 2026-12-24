#pragma once
#include <QAbstractButton>
#include <QEnterEvent>
#include <QFrame>
#include <QLabel>
#include <QPointer>
#include <QThreadPool>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <functional>
#include <stop_token>
#include "dexorgan/core.h"

// Monochrome glass button with hover fade and a short elastic press.
class GlassButton : public QAbstractButton {
public:
    explicit GlassButton(const QString& text, QWidget* parent = nullptr);
    static inline int hoverDuration = 180;  // set from the performance profile
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { animate(hover_, 1.0); }
    void leaveEvent(QEvent*) override { animate(hover_, 0.0); }
    void mousePressEvent(QMouseEvent* e) override { animate(press_, 1.0); QAbstractButton::mousePressEvent(e); }
    void mouseReleaseEvent(QMouseEvent* e) override { animate(press_, 0.0); QAbstractButton::mouseReleaseEvent(e); }
private:
    void animate(QVariantAnimation& a, double to);
    QVariantAnimation hover_, press_;
};

class MainWindow : public QWidget {
public:
    MainWindow(dex::Database& db, dex::Organizer& organizer, std::filesystem::path customIcons);
    ~MainWindow() override;

    dex::Database& db() { return db_; }
    dex::Organizer& organizer() { return organizer_; }
    const std::filesystem::path& customIcons() const { return icons_; }
    int duration() const { return duration_; }  // animation length for the active profile
    bool busy() const { return busy_; }
    void setStatus(const QString& text) { status_->setText(text); }
    void showPage(int index);
    void applySettings();
    // Runs work on the single worker thread; done runs on the UI thread.
    void runAsync(std::function<void(std::stop_token)> work, std::function<void()> done);
    void postStatus(const QString& text);  // safe to call from the worker

protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void closeEvent(QCloseEvent*) override;
    void changeEvent(QEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    bool nativeEvent(const QByteArray&, void* message, qintptr* result) override;

private:
    void toggleMaximize();
    void setBusy(bool);
    int margin() const { return isMaximized() ? 0 : 14; }

    dex::Database& db_;
    dex::Organizer& organizer_;
    std::filesystem::path icons_;
    QThreadPool pool_;
    std::stop_source stop_;
    bool busy_ = false, closing_ = false, closeRequested_ = false, shown_ = false;
    double opening_ = 1.0, glow_ = 0.2;
    int duration_ = 220, alpha_ = 234;  // cached settings, painting never queries the database
    QVariantAnimation openAnimation_, glowAnimation_;
    QVBoxLayout* root_ = nullptr;
    QVBoxLayout* content_ = nullptr;
    QWidget* sidebar_ = nullptr;
    QPointer<QWidget> page_;
    QFrame* indicator_ = nullptr;
    QLabel* status_ = nullptr;
    GlassButton* cancel_ = nullptr;
};

QPixmap iconPixmap(const QString& name, int size, const std::filesystem::path& customDir);
QStringList builtinIconNames();
inline QString qs(const std::string& s) { return QString::fromUtf8(s.data(), qsizetype(s.size())); }
inline QString qs(const std::filesystem::path& p) { return qs(dex::to_utf8(p)); }
inline std::filesystem::path toPath(const QString& s) { return dex::from_utf8(s.toStdString()); }
