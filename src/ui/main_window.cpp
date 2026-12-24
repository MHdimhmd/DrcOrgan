#include "ui/main_window.h"

#include <QCloseEvent>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPropertyAnimation>
#include <QSvgRenderer>
#include <QWindow>
#include <algorithm>
#include <memory>
#include "ui/pages.h"
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
const QMap<QString, QString>& iconBodies() {
    static const QString doc = R"(<path d="M6 3h8l4 4v14H6z"/><path d="M14 3v4h4"/>)";
    static const QMap<QString, QString> m{
        {"image", R"(<rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="9" cy="10" r="1.6"/><path d="M4 18l6-5 4 3 3-3 4 4"/>)"},
        {"video", R"(<rect x="3" y="6" width="13" height="12" rx="2"/><path d="M16 10l5-3v10l-5-3"/>)"},
        {"music", R"(<circle cx="7" cy="18" r="3"/><circle cx="18" cy="16" r="3"/><path d="M10 18V5l11-2v13"/>)"},
        {"file-text", doc + R"(<path d="M9 12h6M9 16h6"/>)"},
        {"briefcase-business", R"(<rect x="3" y="7" width="18" height="13" rx="2"/><path d="M9 7V4h6v3M3 12h18"/>)"},
        {"graduation-cap", R"(<path d="M2 9l10-5 10 5-10 5z"/><path d="M6 11v5c3 3 9 3 12 0v-5M22 9v6"/>)"},
        {"code-2", R"(<path d="M8 7l-5 5 5 5M16 7l5 5-5 5M14 4l-4 16"/>)"},
        {"app-window", R"(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M3 9h18M6 6.5h.1M9 6.5h.1"/>)"},
        {"gamepad-2", R"(<path d="M7 7h10c4 0 6 11 3 11-2 0-3-3-5-3H9c-2 0-3 3-5 3-3 0-1-11 3-11z"/><path d="M8 10v3M6.5 11.5h3M16 11h.1M17.5 13h.1"/>)"},
        {"archive", R"(<rect x="3" y="4" width="18" height="5" rx="1"/><path d="M5 9v11h14V9M10 13h4"/>)"},
        {"download", R"(<path d="M12 3v12M7 11l5 5 5-5M4 20h16"/>)"},
        {"wrench", R"(<path d="M15 3a6 6 0 0 0-5 8L3 18l3 3 7-7a6 6 0 0 0 8-7l-4 4-4-4 4-4z"/>)"},
        {"monitor", R"(<rect x="3" y="4" width="18" height="13" rx="2"/><path d="M8 21h8M12 17v4"/>)"},
        {"folder", R"(<path d="M3 6h6l2 3h10v11H3z"/>)"}};
    return m;
}
const char* kPages[] = {"Dashboard", "Organize", "Categories && Icons", "Rules", "History", "Settings"};
}  // namespace

QStringList builtinIconNames() { return iconBodies().keys(); }

QPixmap iconPixmap(const QString& name, int size, const std::filesystem::path& dir) {
    const QString key = QString("dex:%1:%2").arg(name).arg(size);
    QPixmap out;
    if (QPixmapCache::find(key, &out)) return out;
    if (name.startsWith("custom:")) {
        const auto file = dir / toPath(name.mid(7)).filename();
        out = QPixmap(qs(file)).scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else {
        const QString svg = QString(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#e8e8e8" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">%1</svg>)")
                                .arg(iconBodies().value(name, iconBodies().value("folder")));
        out = QPixmap(size, size);
        out.fill(Qt::transparent);
        QPainter painter(&out);
        QSvgRenderer(svg.toUtf8()).render(&painter);
        painter.end();
    }
    QPixmapCache::insert(key, out);
    return out;
}

// ---- GlassButton
GlassButton::GlassButton(const QString& text, QWidget* parent) : QAbstractButton(parent) {
    setText(text);
    setCursor(Qt::PointingHandCursor);
    for (auto* a : {&hover_, &press_}) {
        a->setStartValue(0.0);
        a->setEndValue(0.0);
        connect(a, &QVariantAnimation::valueChanged, this, [this] { update(); });
    }
}
void GlassButton::animate(QVariantAnimation& a, double to) {
    const double from = a.currentValue().toDouble();
    a.stop();
    a.setStartValue(from);
    a.setEndValue(to);
    a.setDuration(std::max(1, hoverDuration));
    a.setEasingCurve(to > from ? QEasingCurve::OutCubic : QEasingCurve::OutBack);
    a.start();
}
QSize GlassButton::sizeHint() const { return {fontMetrics().horizontalAdvance(text()) + 34, 34}; }
void GlassButton::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double h = hover_.currentValue().toDouble(), d = press_.currentValue().toDouble();
    const QRectF r = QRectF(rect()).adjusted(1 + d * 3, 1 + d * 2, -1 - d * 3, -1 - d * 2);
    p.setBrush(QColor(255, 255, 255, isEnabled() ? int(20 + h * 35) : 8));
    p.setPen(QColor(255, 255, 255, int(55 + h * 80)));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setPen(QColor(245, 245, 245, isEnabled() ? 255 : 90));
    p.drawText(r, Qt::AlignCenter, text());
}

// ---- MainWindow
MainWindow::MainWindow(dex::Database& db, dex::Organizer& organizer, std::filesystem::path icons)
    : db_(db), organizer_(organizer), icons_(std::move(icons)) {
    pool_.setMaxThreadCount(1);
    setWindowTitle("DexOrgan");
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowMinMaxButtonsHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMinimumSize(880, 600);
    resize(1040, 700);

    root_ = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout;
    auto* title = new QLabel("DexOrgan");
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    title->setStyleSheet("font-size:17px; font-weight:600;");
    bar->addWidget(title);
    bar->addStretch();
    auto* minimize = new GlassButton(QString::fromUtf8("−"), this);
    auto* maximize = new GlassButton(QString::fromUtf8("□"), this);
    auto* close = new GlassButton(QString::fromUtf8("×"), this);
    for (auto* b : {minimize, maximize, close}) { b->setFixedSize(40, 30); bar->addWidget(b); }
    connect(minimize, &QAbstractButton::clicked, this, [this] { showMinimized(); });
    connect(maximize, &QAbstractButton::clicked, this, [this] { toggleMaximize(); });
    connect(close, &QAbstractButton::clicked, this, [this] { this->close(); });
    root_->addLayout(bar);

    auto* body = new QHBoxLayout;
    sidebar_ = new QWidget;
    sidebar_->setFixedWidth(180);
    indicator_ = new QFrame(sidebar_);
    indicator_->setStyleSheet("background:rgba(255,255,255,40); border-radius:17px;");
    auto* nav = new QVBoxLayout(sidebar_);
    for (int i = 0; i < 6; ++i) {
        auto* b = new GlassButton(kPages[i], sidebar_);
        connect(b, &QAbstractButton::clicked, this, [this, b, i] {
            auto* slide = new QPropertyAnimation(indicator_, "geometry", indicator_);
            slide->setDuration(duration());
            slide->setEndValue(b->geometry());
            slide->setEasingCurve(QEasingCurve::OutBack);
            slide->start(QAbstractAnimation::DeleteWhenStopped);
            showPage(i);
        });
        nav->addWidget(b);
    }
    nav->addStretch();
    body->addWidget(sidebar_);
    content_ = new QVBoxLayout;
    body->addLayout(content_, 1);
    root_->addLayout(body, 1);

    auto* footer = new QHBoxLayout;
    status_ = new QLabel("No file is moved without your confirmation.");
    status_->setWordWrap(true);
    cancel_ = new GlassButton("Cancel", this);
    cancel_->hide();
    connect(cancel_, &QAbstractButton::clicked, this, [this] { stop_.request_stop(); setStatus("Cancelling..."); });
    footer->addWidget(status_, 1);
    footer->addWidget(cancel_);
    root_->addLayout(footer);

    openAnimation_.setStartValue(0.0);
    openAnimation_.setEndValue(1.0);
    openAnimation_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&openAnimation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        opening_ = v.toDouble();
        setWindowOpacity(opening_);
        update();
    });
    connect(&glowAnimation_, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& v) { glow_ = v.toDouble(); update(); });
    applySettings();
    showPage(0);
}

MainWindow::~MainWindow() {
    stop_.request_stop();
    pool_.waitForDone();
}

void MainWindow::applySettings() {
    const int margins = margin() + 14;
    root_->setContentsMargins(margins, margins, margins, margins);
    QPixmapCache::setCacheLimit(db_.setting("profile") == "ultra" ? 1024 : 4096);  // KB
    const auto profile = db_.setting("profile", "balanced");
    duration_ = profile == "ultra" ? 0 : profile == "liquid" ? 360 : 220;
    GlassButton::hoverDuration = duration_ ? duration_ * 4 / 5 : 1;
    alpha_ = std::clamp(qs(db_.setting("opacity", "92")).toInt(), 60, 100) * 255 / 100;
    update();
}

void MainWindow::showPage(int index) {
    if (busy_) return;
    if (page_) {
        page_->hide();
        page_->deleteLater();  // hidden pages are not kept
    }
    page_ = makePage(index, *this);
    content_->addWidget(page_);
    if (duration() == 0) return;
    auto* effect = new QGraphicsOpacityEffect(page_);
    page_->setGraphicsEffect(effect);
    auto* fade = new QPropertyAnimation(effect, "opacity", effect);
    fade->setDuration(duration());
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    connect(fade, &QPropertyAnimation::finished, page_.data(), [page = page_.data()] { page->setGraphicsEffect(nullptr); },
            Qt::QueuedConnection);
    fade->start();
    glowAnimation_.stop();
    glowAnimation_.setDuration(duration() * 2);
    glowAnimation_.setStartValue(glow_);
    glowAnimation_.setEndValue(0.15 + index * 0.13);
    glowAnimation_.start();
}

void MainWindow::setBusy(bool busy) {
    busy_ = busy;
    sidebar_->setEnabled(!busy);
    if (page_) page_->setEnabled(!busy);
    cancel_->setVisible(busy);
}

void MainWindow::runAsync(std::function<void(std::stop_token)> work, std::function<void()> done) {
    if (busy_) return;
    stop_ = std::stop_source();
    setBusy(true);
    pool_.start([this, token = stop_.get_token(), work = std::move(work), done = std::move(done)] {
        auto error = std::make_shared<std::string>();
        try { work(token); } catch (const std::exception& e) { *error = e.what(); }
        QMetaObject::invokeMethod(this, [this, done, error] {
            setBusy(false);
            if (error->empty()) done(); else setStatus(qs(*error));
            if (closeRequested_) close();
        }, Qt::QueuedConnection);
    });
}

void MainWindow::postStatus(const QString& text) {
    QMetaObject::invokeMethod(this, [this, text] { setStatus(text); }, Qt::QueuedConnection);
}

void MainWindow::toggleMaximize() { isMaximized() ? showNormal() : showMaximized(); }

void MainWindow::changeEvent(QEvent* e) {
    if (e->type() == QEvent::WindowStateChange && root_) {
        const int margins = margin() + 14;
        root_->setContentsMargins(margins, margins, margins, margins);
        if (isMinimized()) { openAnimation_.stop(); glowAnimation_.stop(); setWindowOpacity(1.0); opening_ = 1.0; }
    }
    QWidget::changeEvent(e);
}

void MainWindow::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (shown_ || duration() == 0) return;
    shown_ = true;
    openAnimation_.setDuration(duration());
    openAnimation_.start();
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (busy_) {  // finish the current file safely, then close
        stop_.request_stop();
        closeRequested_ = true;
        e->ignore();
        return;
    }
    if (closing_ || duration() == 0) { e->accept(); return; }
    e->ignore();
    auto* fade = new QPropertyAnimation(this, "windowOpacity", this);
    fade->setDuration(duration() / 2);
    fade->setEndValue(0.0);
    connect(fade, &QPropertyAnimation::finished, this, [this] { closing_ = true; close(); });
    fade->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || !windowHandle()) return;
    const QPointF p = e->position();
    const int edge = margin() + 8;
    Qt::Edges edges;
    if (!isMaximized()) {
        if (p.x() < edge) edges |= Qt::LeftEdge;
        if (p.x() > width() - edge) edges |= Qt::RightEdge;
        if (p.y() < edge) edges |= Qt::TopEdge;
        if (p.y() > height() - edge) edges |= Qt::BottomEdge;
    }
    if (edges) windowHandle()->startSystemResize(edges);
    else if (p.y() < margin() + 56) windowHandle()->startSystemMove();
}

void MainWindow::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && e->position().y() < margin() + 56) toggleMaximize();
}

bool MainWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    auto* msg = static_cast<MSG*>(message);
    if (msg->message == WM_GETMINMAXINFO) {  // keep a maximized frameless window off the taskbar
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST), &info)) {
            auto* mm = reinterpret_cast<MINMAXINFO*>(msg->lParam);
            mm->ptMaxPosition = {info.rcWork.left - info.rcMonitor.left, info.rcWork.top - info.rcMonitor.top};
            mm->ptMaxSize = {info.rcWork.right - info.rcWork.left, info.rcWork.bottom - info.rcWork.top};
            mm->ptMinTrackSize = {LONG(minimumWidth() * devicePixelRatioF()), LONG(minimumHeight() * devicePixelRatioF())};
            *result = 0;
            return true;
        }
    }
#endif
    return QWidget::nativeEvent(type, message, result);
}

void MainWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double m = margin() + (1.0 - opening_) * 18;
    const QRectF r = QRectF(rect()).adjusted(m, m, -m, -m);
    const double radius = isMaximized() ? 0 : 30 + (1.0 - opening_) * 60;
    p.setPen(Qt::NoPen);
    for (int i = margin(); i > 0; i -= 2) {  // soft, limited shadow
        p.setBrush(QColor(0, 0, 0, 6));
        p.drawRoundedRect(r.adjusted(-i, -i, i, i), radius + i, radius + i);
    }
    QLinearGradient base(r.topLeft(), r.bottomRight());
    base.setColorAt(0, QColor(72, 72, 76, alpha_));
    base.setColorAt(0.45, QColor(32, 32, 35, alpha_));
    base.setColorAt(1, QColor(14, 14, 16, alpha_));
    p.setBrush(base);
    p.setPen(QColor(255, 255, 255, 70));
    p.drawRoundedRect(r, radius, radius);
    QRadialGradient light(QPointF(r.left() + r.width() * glow_, r.top()), r.width() * 0.5);
    light.setColorAt(0, QColor(255, 255, 255, 45));
    light.setColorAt(1, QColor(255, 255, 255, 0));
    p.setBrush(light);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(r, radius, radius);
}
