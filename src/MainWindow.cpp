#include "MainWindow.h"

#include <KWindowEffects>
#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QPainter>
#include <QScrollArea>
#include <QShowEvent>
#include <QVBoxLayout>
#include <QWindow>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("StarFall Settings"));
    QIcon appIcon(QStringLiteral(":/starfall-settings.png"));
    if (appIcon.isNull()) {
        appIcon = QIcon::fromTheme(QStringLiteral("starfall-settings"));
    }
    setWindowIcon(appIcon);
    resize(920, 650);
    setMinimumSize(780, 540);

    // True Wayland translucent background + KWin native blur
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAutoFillBackground(false);

    m_settings = m_backend.loadAll();
    m_activeThemeId = m_backend.activeThemeId();
    m_accent = m_backend.currentAccentColor();
    m_surface = m_backend.currentSurfaceColor();

    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(120);
    connect(&m_debounceTimer, &QTimer::timeout, this, [this]() {
        if (m_pendingApply) {
            auto fn = m_pendingApply;
            m_pendingApply = nullptr;
            fn();
        }
    });

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(2600);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        if (m_toast) m_toast->setText(QString());
    });

    buildUi();
    applyStarFallStyle();
    refreshHardwareCard();

    m_hwRefreshTimer.setInterval(2000);
    connect(&m_hwRefreshTimer, &QTimer::timeout, this, [this]() {
        if (m_stack && m_stack->currentIndex() == 6) {
            refreshHardwareCard();
        }
    });
    m_hwRefreshTimer.start();
}

void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    if (windowHandle()) {
        KWindowEffects::enableBlurBehind(windowHandle(), true);
    }
}

void MainWindow::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QColor bg = m_surface.isValid() ? m_surface : QColor(15, 18, 27);
    bg.setAlpha(186);
    p.fillRect(rect(), bg);

    // Subtle StarFall celestial glow in the upper-right sky
    QRadialGradient nebula(width() * 0.82, height() * 0.08, qMax(width(), height()) * 0.55);
    QColor glow = m_accent.isValid() ? m_accent : QColor(143, 168, 255);
    glow.setAlpha(28);
    nebula.setColorAt(0.0, glow);
    nebula.setColorAt(1.0, Qt::transparent);
    p.fillRect(rect(), nebula);
}

void MainWindow::scheduleLiveApply(std::function<void()> fn) {
    m_pendingApply = std::move(fn);
    m_debounceTimer.start();
}

void MainWindow::showToast(const QString &text) {
    if (!m_toast) return;
    m_toast->setText(text);
    m_toastTimer.start();
}

void MainWindow::applyStarFallStyle() {
    const QString acc = m_accent.name();
    QColor accLight = m_accent.lighter(120);
    const QString accL = accLight.name();

    const QString qss = QStringLiteral(R"(
        * {
            font-family: "Noto Sans", sans-serif;
            color: #eef2fa;
            outline: none;
        }
        QScrollArea, QScrollArea > QWidget > QWidget {
            background: transparent;
            border: none;
        }
        QFrame#Sidebar {
            background-color: rgba(9, 12, 22, 120);
            border-right: 1px solid rgba(180, 202, 255, 26);
        }
        QLabel#AppTitle {
            font-size: 16px;
            font-weight: 700;
            color: #f6f9ff;
            letter-spacing: 0.4px;
        }
        QLabel#AppSub {
            font-size: 11px;
            color: rgba(196, 212, 248, 150);
        }
        QPushButton#NavBtn {
            text-align: left;
            padding: 9px 12px;
            border-radius: 7px;
            border: 1px solid transparent;
            background: transparent;
            color: rgba(226, 234, 250, 195);
            font-size: 13px;
            font-weight: 500;
        }
        QPushButton#NavBtn:hover {
            background: rgba(180, 202, 255, 18);
            color: #ffffff;
        }
        QPushButton#NavBtn:checked {
            background: rgba(180, 202, 255, 30);
            border: 1px solid rgba(180, 202, 255, 42);
            color: #ffffff;
            font-weight: 600;
        }
        QLabel#PageHeader {
            font-size: 20px;
            font-weight: 700;
            color: #f6f9ff;
        }
        QLabel#PageSub {
            font-size: 12px;
            color: rgba(212, 222, 244, 155);
            margin-bottom: 4px;
        }
        QFrame#SectionCard, QFrame#ThemeCard {
            background-color: rgba(196, 214, 255, 13);
            border: 1px solid rgba(196, 214, 255, 24);
            border-radius: 10px;
        }
        QFrame#ThemeCard:hover {
            background-color: rgba(196, 214, 255, 22);
            border: 1px solid rgba(196, 214, 255, 52);
        }
        QLabel#CardTitle {
            font-size: 13px;
            font-weight: 600;
            color: #f4f7ff;
        }
        QLabel#CardSub {
            font-size: 11px;
            color: rgba(212, 222, 244, 145);
        }
        QLabel#RowLabel {
            font-size: 13px;
            color: #e8eef8;
        }
        QLabel#RowDesc {
            font-size: 11px;
            color: rgba(212, 222, 244, 135);
        }
        QLabel#ValueBadge {
            background-color: rgba(196, 214, 255, 18);
            border-radius: 5px;
            padding: 3px 6px;
            font-size: 12px;
            font-weight: 600;
            color: #f2f6ff;
        }
        QLabel#Toast {
            font-size: 12px;
            color: #7ce8ff;
            font-weight: 600;
        }
        QSlider::groove:horizontal {
            height: 4px;
            background: rgba(255, 255, 255, 32);
            border-radius: 2px;
        }
        QSlider::sub-page:horizontal {
            background: %1;
            border-radius: 2px;
        }
        QSlider::handle:horizontal {
            background: #f4f7fb;
            border: none;
            width: 14px;
            height: 14px;
            margin: -5px 0;
            border-radius: 7px;
        }
        QSlider::handle:horizontal:hover {
            background: %2;
        }
        QPushButton#ActionBtn {
            background-color: rgba(255, 255, 255, 20);
            border: 1px solid rgba(255, 255, 255, 26);
            border-radius: 6px;
            padding: 7px 13px;
            font-size: 12px;
            font-weight: 600;
            color: #f2f5fa;
        }
        QPushButton#ActionBtn:hover {
            background-color: rgba(255, 255, 255, 32);
        }
        QPushButton#PrimaryBtn {
            background-color: %1;
            border: none;
            border-radius: 6px;
            padding: 7px 15px;
            font-size: 12px;
            font-weight: 600;
            color: #ffffff;
        }
        QPushButton#PrimaryBtn:hover {
            background-color: %2;
        }
        QPushButton#DangerBtn {
            background-color: rgba(220, 68, 76, 42);
            border: 1px solid rgba(220, 68, 76, 95);
            border-radius: 6px;
            padding: 7px 14px;
            font-size: 12px;
            font-weight: 600;
            color: #ffd5d8;
        }
        QPushButton#DangerBtn:hover {
            background-color: rgba(220, 68, 76, 68);
        }
        QComboBox {
            background-color: rgba(255, 255, 255, 18);
            border: 1px solid rgba(255, 255, 255, 26);
            border-radius: 6px;
            padding: 5px 10px;
            font-size: 12px;
            min-width: 130px;
        }
        QComboBox::drop-down { border: none; }
        QComboBox QAbstractItemView {
            background-color: #161a20;
            border: 1px solid rgba(255, 255, 255, 26);
            selection-background-color: rgba(255, 255, 255, 32);
        }
        QScrollBar:vertical {
            background: transparent;
            width: 6px;
            margin: 2px 0;
        }
        QScrollBar::handle:vertical {
            background: rgba(255, 255, 255, 45);
            border-radius: 3px;
            min-height: 24px;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
    )").arg(acc, accL);

    setStyleSheet(qss);

    // Refresh custom StarFall outline tab icons with current theme accent
    if (m_navGroup) {
        const QColor normalCol(202, 214, 240, 200);
        const QColor activeCol = m_accent.isValid() ? m_accent.lighter(130) : QColor(175, 202, 255);
        for (int i = 0; i < 8; ++i) {
            if (auto *btn = m_navGroup->button(i)) {
                btn->setIcon(makeStarFallNavIcon(i, normalCol, activeCol));
            }
        }
    }
    update();
}

static QScrollArea *wrapScroll(QWidget *content, QWidget *parent) {
    auto *sc = new QScrollArea(parent);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    sc->setWidget(content);
    return sc;
}

void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    auto *rootLay = new QHBoxLayout(central);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    // Sidebar
    auto *sidebar = new QFrame(central);
    sidebar->setObjectName(QStringLiteral("Sidebar"));
    sidebar->setFixedWidth(216);
    auto *sideLay = new QVBoxLayout(sidebar);
    sideLay->setContentsMargins(14, 18, 14, 14);
    sideLay->setSpacing(4);

    auto *brandRow = new QHBoxLayout();
    brandRow->setContentsMargins(2, 0, 0, 0);
    brandRow->setSpacing(10);

    auto *logoLbl = new QLabel(sidebar);
    QPixmap logoPm(QStringLiteral(":/starfall-settings.png"));
    if (!logoPm.isNull()) {
        logoPm = logoPm.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        logoPm.setDevicePixelRatio(2.0);
        logoLbl->setPixmap(logoPm);
    }
    logoLbl->setFixedSize(32, 32);

    auto *brandText = new QVBoxLayout();
    brandText->setContentsMargins(0, 0, 0, 0);
    brandText->setSpacing(1);
    auto *title = new QLabel(QStringLiteral("StarFall Settings"), sidebar);
    title->setObjectName(QStringLiteral("AppTitle"));
    auto *sub = new QLabel(QStringLiteral("Celestial Plasma 6"), sidebar);
    sub->setObjectName(QStringLiteral("AppSub"));
    brandText->addWidget(title);
    brandText->addWidget(sub);

    brandRow->addWidget(logoLbl, 0, Qt::AlignVCenter);
    brandRow->addLayout(brandText, 1);
    sideLay->addLayout(brandRow);
    sideLay->addSpacing(14);

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);

    const char *labels[8] = {
        "Themes",
        "Borders && Corners",
        "Panel && Blur",
        "Bottom-Right Icons",
        "Terminal && Dolphin",
        "Tiling && Animations",
        "GameMode && Mouse",
        "Shortcuts",
    };

    const QColor normalIconCol(202, 214, 240, 200);
    const QColor activeIconCol = m_accent.isValid() ? m_accent.lighter(130) : QColor(175, 202, 255);

    for (int i = 0; i < 8; ++i) {
        auto *btn = new QPushButton(makeStarFallNavIcon(i, normalIconCol, activeIconCol),
                                    QStringLiteral("  ") + QString::fromLatin1(labels[i]), sidebar);
        btn->setObjectName(QStringLiteral("NavBtn"));
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setIconSize(QSize(18, 18));
        m_navGroup->addButton(btn, i);
        sideLay->addWidget(btn);
        if (i == 0) btn->setChecked(true);
    }

    sideLay->addStretch(1);

    m_toast = new QLabel(sidebar);
    m_toast->setObjectName(QStringLiteral("Toast"));
    m_toast->setWordWrap(true);
    sideLay->addWidget(m_toast);

    // Right stacked pages
    m_stack = new QStackedWidget(central);
    m_stack->addWidget(wrapScroll(buildThemesPage(), m_stack));
    rebuildSettingPages();

    connect(m_navGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_stack->setCurrentIndex(id);
        if (id == 3) populateTrayLists();
        if (id == 6) refreshHardwareCard();
    });

    rootLay->addWidget(sidebar);
    rootLay->addWidget(m_stack, 1);
    setCentralWidget(central);
}

void MainWindow::rebuildSettingPages() {
    // Keep page 0 (Themes) and rebuild pages 1..6 so sliders always reflect freshly applied themes
    const int cur = m_stack->currentIndex();
    while (m_stack->count() > 1) {
        QWidget *w = m_stack->widget(1);
        m_stack->removeWidget(w);
        w->deleteLater();
    }
    m_colorBtn = nullptr;
    m_trayAppsLay = nullptr;
    m_traySysLay = nullptr;
    m_trayCompactToggle = nullptr;
    m_traySpacingSlider = nullptr;
    m_trayGmWidgetToggle = nullptr;
    m_trayM900WidgetToggle = nullptr;
    m_trayShowDeskToggle = nullptr;
    m_gmMasterToggle = nullptr;
    m_gmStatusLbl = nullptr;
    m_m900StatusLbl = nullptr;
    m_m900DetailLbl = nullptr;

    m_stack->addWidget(wrapScroll(buildBordersPage(), m_stack));
    m_stack->addWidget(wrapScroll(buildPanelPage(), m_stack));
    m_stack->addWidget(wrapScroll(buildTrayPage(), m_stack));
    m_stack->addWidget(wrapScroll(buildTransparencyPage(), m_stack));
    m_stack->addWidget(wrapScroll(buildTilingPage(), m_stack));
    m_stack->addWidget(wrapScroll(buildGameModePage(), m_stack));
    m_stack->addWidget(wrapScroll(buildShortcutsPage(), m_stack));
    m_stack->setCurrentIndex(qBound(0, cur, m_stack->count() - 1));
    refreshHardwareCard();
}

static QWidget *makePageShell(const QString &title, const QString &subtitle, QVBoxLayout **outLay) {
    auto *w = new QWidget();
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(24, 20, 24, 24);
    lay->setSpacing(14);

    auto *h = new QLabel(title, w);
    h->setObjectName(QStringLiteral("PageHeader"));
    auto *s = new QLabel(subtitle, w);
    s->setObjectName(QStringLiteral("PageSub"));
    s->setWordWrap(true);

    lay->addWidget(h);
    lay->addWidget(s);
    *outLay = lay;
    return w;
}

QWidget *MainWindow::buildThemesPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Themes"),
        QStringLiteral("Click any theme preview image below to switch your entire desktop immediately. Drop theme folders into ~/.local/share/starfall-themes/ (legacy ~/.local/share/caelestia-themes/ also supported)."),
        &lay);

    // Top action bar
    auto *bar = new QHBoxLayout();
    bar->setSpacing(8);

    auto *refreshBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), QStringLiteral(" Refresh"), page);
    refreshBtn->setObjectName(QStringLiteral("ActionBtn"));
    refreshBtn->setCursor(Qt::PointingHandCursor);
    connect(refreshBtn, &QPushButton::clicked, this, [this]() {
        populateThemesGrid();
        showToast(QStringLiteral("Scanned themes folder"));
    });

    auto *saveBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save")), QStringLiteral(" Save Current as Theme"), page);
    saveBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    saveBtn->setCursor(Qt::PointingHandCursor);
    connect(saveBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        QString name = QInputDialog::getText(this, QStringLiteral("Save Current Theme"),
                                             QStringLiteral("Theme name (will appear as a clickable card):"),
                                             QLineEdit::Normal, QStringLiteral("My StarFall Theme"), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            QString newId;
            if (m_backend.saveCurrentAsTheme(name, m_settings, m_accent, &newId)) {
                m_activeThemeId = newId;
                populateThemesGrid();
                showToast(QStringLiteral("Saved theme: ") + name.trimmed());
            }
        }
    });

    auto *folderBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")), QStringLiteral(" Themes Folder"), page);
    folderBtn->setObjectName(QStringLiteral("ActionBtn"));
    folderBtn->setCursor(Qt::PointingHandCursor);
    connect(folderBtn, &QPushButton::clicked, this, [this]() {
        m_backend.launchTestApp(QStringLiteral("themes_dir"));
    });

    auto *promptBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-copy")), QStringLiteral(" Copy Agent Prompt"), page);
    promptBtn->setObjectName(QStringLiteral("ActionBtn"));
    promptBtn->setCursor(Qt::PointingHandCursor);
    promptBtn->setToolTip(QStringLiteral("Copies a ready-to-paste prompt pointing other AI agents to THEME_AUTHORING_GUIDE.md"));
    connect(promptBtn, &QPushButton::clicked, this, [this]() {
        const QString prompt = QStringLiteral(
            "Read %1 and create a new StarFall Settings theme called \"<Theme Name>\" inspired by <style/colors>. Save theme.json and a 640x360 preview.png inside %2/<theme-id>/ and validate the JSON.")
            .arg(m_backend.guideFilePath(), m_backend.themesDir());
        QApplication::clipboard()->setText(prompt);
        showToast(QStringLiteral("Agent prompt copied to clipboard!"));
    });

    bar->addWidget(saveBtn);
    bar->addWidget(refreshBtn);
    bar->addStretch(1);
    bar->addWidget(folderBtn);
    bar->addWidget(promptBtn);
    lay->addLayout(bar);

    // Visual 2-column theme grid
    m_themesGridHost = new QWidget(page);
    m_themesGrid = new QGridLayout(m_themesGridHost);
    m_themesGrid->setContentsMargins(0, 4, 0, 0);
    m_themesGrid->setHorizontalSpacing(14);
    m_themesGrid->setVerticalSpacing(14);
    m_themesGrid->setColumnStretch(0, 1);
    m_themesGrid->setColumnStretch(1, 1);
    lay->addWidget(m_themesGridHost);

    // Helpful agent guide footer card
    auto *guideCard = new SectionCard(
        QStringLiteral("Create Themes with AI Agents"),
        QStringLiteral("Instruction file: ~/.local/share/starfall-themes/THEME_AUTHORING_GUIDE.md — click \"Copy Agent Prompt\" above or open the guide directly."));
    auto *openGuideBtn = new QPushButton(QStringLiteral("Open THEME_AUTHORING_GUIDE.md"), guideCard);
    openGuideBtn->setObjectName(QStringLiteral("ActionBtn"));
    openGuideBtn->setCursor(Qt::PointingHandCursor);
    connect(openGuideBtn, &QPushButton::clicked, this, [this]() {
        m_backend.launchTestApp(QStringLiteral("guide"));
    });
    guideCard->body()->addWidget(openGuideBtn, 0, Qt::AlignLeft);
    lay->addWidget(guideCard);

    lay->addStretch(1);
    populateThemesGrid();
    return page;
}

void MainWindow::populateThemesGrid() {
    if (!m_themesGrid) return;
    while (QLayoutItem *it = m_themesGrid->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    m_themes = m_backend.discoverThemes();
    for (int i = 0; i < m_themes.size(); ++i) {
        const ThemePack &t = m_themes[i];
        const QColor bCol = (t.borderColorMode == QStringLiteral("custom")) ? t.borderCustomColor : t.accent;
        const QList<QColor> swatches = {t.surface, t.accent, bCol};
        auto *card = new ThemeCard(t.id, t.name, t.description, t.previewPath,
                                   swatches, t.accent, t.id == m_activeThemeId, m_themesGridHost);
        connect(card, &ThemeCard::clicked, this, &MainWindow::onThemeClicked);
        m_themesGrid->addWidget(card, i / 2, i % 2);
    }
}

void MainWindow::onThemeClicked(const QString &themeId) {
    if (m_applyingTheme) return;
    for (const ThemePack &t : m_themes) {
        if (t.id == themeId) {
            m_applyingTheme = true;
            showToast(QStringLiteral("Applying ") + t.name + QStringLiteral("..."));
            QApplication::processEvents();

            SystemSettings updated;
            if (m_backend.applyThemePack(t, &updated)) {
                m_settings = updated;
                m_activeThemeId = t.id;
                m_surface = t.surface;
                m_accent = t.adaptAccentFromWallpaper ? m_backend.currentAccentColor() : t.accent;
                if (m_accent.lightness() < 95) {
                    m_accent = m_accent.lighter(140);
                }
                applyStarFallStyle();
                populateThemesGrid();
                rebuildSettingPages();
                showToast(QStringLiteral("Applied: ") + t.name);
            }
            m_applyingTheme = false;
            return;
        }
    }
}

void MainWindow::updateColorSwatch() {
    if (!m_colorBtn) return;
    m_colorBtn->setEnabled(!m_settings.adaptBorderToWallpaper);
    m_colorBtn->setText(m_settings.adaptBorderToWallpaper
                            ? QStringLiteral("Following Wallpaper")
                            : m_settings.customBorderColor.name().toUpper());
    if (!m_settings.adaptBorderToWallpaper) {
        m_colorBtn->setStyleSheet(QStringLiteral(
            "background-color: %1; color: %2; border: 1px solid rgba(255,255,255,60); border-radius: 6px; padding: 6px 14px; font-weight: 600;")
            .arg(m_settings.customBorderColor.name(),
                 m_settings.customBorderColor.lightness() > 140 ? QStringLiteral("#12151a") : QStringLiteral("#ffffff")));
    } else {
        m_colorBtn->setStyleSheet(QString());
    }
}

QWidget *MainWindow::buildBordersPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Borders & Corners"),
        QStringLiteral("Live KWin rounded corners, active window edge thickness, glow, and wallpaper color adaptation."),
        &lay);

    auto applyLive = [this]() {
        scheduleLiveApply([this]() {
            m_backend.applyBordersAndCorners(m_settings);
            showToast(QStringLiteral("Borders updated live"));
        });
    };

    auto *card1 = new SectionCard(QStringLiteral("Window Geometry & Edge"));
    auto *enToggle = new ToggleRow(QStringLiteral("Enable Rounded Corners & Active Border"),
                                   QStringLiteral("Uses KDE-Rounded-Corners (kwin4_effect_shapecorners)"),
                                   m_settings.roundCornersEnabled);
    enToggle->toggle()->setAccentColor(m_accent);
    connect(enToggle, &ToggleRow::toggled, this, [this, applyLive](bool on) {
        m_settings.roundCornersEnabled = on;
        applyLive();
    });
    card1->body()->addWidget(enToggle);

    auto *radSlider = new SliderRow(QStringLiteral("Window Corner Radius"), 0, 24, m_settings.cornerRadius, QStringLiteral(" px"));
    connect(radSlider, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.cornerRadius = v; applyLive(); });
    card1->body()->addWidget(radSlider);

    auto *thickSlider = new SliderRow(QStringLiteral("Active Border Thickness"), 0, 16,
                                      qRound(m_settings.outlineThickness * 4.0), QStringLiteral(" px"), 0.25, 2);
    connect(thickSlider, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.outlineThickness = v * 0.25; applyLive(); });
    card1->body()->addWidget(thickSlider);

    auto *alphaSlider = new SliderRow(QStringLiteral("Active Border Brightness"), 0, 255, m_settings.outlineAlpha);
    connect(alphaSlider, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.outlineAlpha = v; applyLive(); });
    card1->body()->addWidget(alphaSlider);
    lay->addWidget(card1);

    auto *card2 = new SectionCard(QStringLiteral("Soft Bloom & Glow"));
    auto *rimThick = new SliderRow(QStringLiteral("Inner/Outer Bloom Thickness"), 0, 12,
                                   qRound(m_settings.rimThickness * 4.0), QStringLiteral(" px"), 0.25, 2);
    connect(rimThick, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.rimThickness = v * 0.25; applyLive(); });
    card2->body()->addWidget(rimThick);

    auto *rimAlpha = new SliderRow(QStringLiteral("Bloom Opacity"), 0, 140, m_settings.rimAlpha);
    connect(rimAlpha, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.rimAlpha = v; applyLive(); });
    card2->body()->addWidget(rimAlpha);

    auto *glowSize = new SliderRow(QStringLiteral("Outer Glow Radius"), 0, 40, m_settings.glowSize, QStringLiteral(" px"));
    connect(glowSize, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.glowSize = v; applyLive(); });
    card2->body()->addWidget(glowSize);

    auto *glowAlpha = new SliderRow(QStringLiteral("Outer Glow Opacity"), 0, 150, m_settings.glowAlpha);
    connect(glowAlpha, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.glowAlpha = v; applyLive(); });
    card2->body()->addWidget(glowAlpha);
    lay->addWidget(card2);

    auto *card3 = new SectionCard(QStringLiteral("Border Color"));
    auto *adaptToggle = new ToggleRow(QStringLiteral("Adapt Automatically to Wallpaper"),
                                      QStringLiteral("Tracks KDE Plasma's accent color extracted from your wallpaper"),
                                      m_settings.adaptBorderToWallpaper);
    adaptToggle->toggle()->setAccentColor(m_accent);
    card3->body()->addWidget(adaptToggle);

    auto *colorRow = new QHBoxLayout();
    auto *cLbl = new QLabel(QStringLiteral("Custom Border Color"), card3);
    cLbl->setObjectName(QStringLiteral("RowLabel"));
    m_colorBtn = new QPushButton(card3);
    m_colorBtn->setObjectName(QStringLiteral("ActionBtn"));
    m_colorBtn->setCursor(Qt::PointingHandCursor);
    updateColorSwatch();
    colorRow->addWidget(cLbl, 1);
    colorRow->addWidget(m_colorBtn);
    card3->body()->addLayout(colorRow);

    connect(adaptToggle, &ToggleRow::toggled, this, [this, applyLive](bool on) {
        m_settings.adaptBorderToWallpaper = on;
        updateColorSwatch();
        applyLive();
    });
    connect(m_colorBtn, &QPushButton::clicked, this, [this, applyLive]() {
        QColor chosen = QColorDialog::getColor(m_settings.customBorderColor, this, QStringLiteral("Choose Active Border Color"));
        if (chosen.isValid()) {
            m_settings.customBorderColor = chosen;
            updateColorSwatch();
            applyLive();
        }
    });

    lay->addWidget(card3);
    lay->addStretch(1);
    return page;
}

QWidget *MainWindow::buildPanelPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Panel & Blur"),
        QStringLiteral("Tune your transparent bottom panels, popups, glass sheen, and KWin system blur strength."),
        &lay);

    auto *blurCard = new SectionCard(QStringLiteral("KWin Native Blur"),
                                     QStringLiteral("Applies instantaneously to panels, popups, Konsole, Dolphin, and this window."));
    auto applyBlurLive = [this]() {
        scheduleLiveApply([this]() {
            m_backend.applyBlur(m_settings.blurStrength, m_settings.blurNoise);
            showToast(QStringLiteral("Blur updated live"));
        });
    };

    auto *blurSlider = new SliderRow(QStringLiteral("Blur Strength"), 1, 15, m_settings.blurStrength);
    connect(blurSlider, &SliderRow::valueChanged, this, [this, applyBlurLive](int v) { m_settings.blurStrength = v; applyBlurLive(); });
    blurCard->body()->addWidget(blurSlider);

    auto *noiseSlider = new SliderRow(QStringLiteral("Blur Grain / Noise"), 0, 5, m_settings.blurNoise);
    connect(noiseSlider, &SliderRow::valueChanged, this, [this, applyBlurLive](int v) { m_settings.blurNoise = v; applyBlurLive(); });
    blurCard->body()->addWidget(noiseSlider);
    lay->addWidget(blurCard);

    auto *panelCard = new SectionCard(QStringLiteral("Bottom Panel & Popups (LiquidGlass-Mist)"),
                                      QStringLiteral("Regenerates translucent SVG frames cleanly and reloads Plasma panels."));
    auto *pOp = new SliderRow(QStringLiteral("Panel Opacity"), 15, 95, m_settings.panelOpacityPct, QStringLiteral("%"));
    connect(pOp, &SliderRow::valueChanged, this, [this](int v) { m_settings.panelOpacityPct = v; });
    panelCard->body()->addWidget(pOp);

    auto *pRad = new SliderRow(QStringLiteral("Panel Corner Radius"), 2, 16, m_settings.panelRadius, QStringLiteral(" px"));
    connect(pRad, &SliderRow::valueChanged, this, [this](int v) { m_settings.panelRadius = v; });
    panelCard->body()->addWidget(pRad);

    auto *bOp = new SliderRow(QStringLiteral("Panel Hairline Border"), 0, 35, m_settings.panelBorderOpacityPct, QStringLiteral("%"));
    connect(bOp, &SliderRow::valueChanged, this, [this](int v) { m_settings.panelBorderOpacityPct = v; });
    panelCard->body()->addWidget(bOp);

    auto *shOp = new SliderRow(QStringLiteral("Top Glass Sheen (0 = Flat)"), 0, 18, m_settings.panelSheenOpacityPct, QStringLiteral("%"));
    connect(shOp, &SliderRow::valueChanged, this, [this](int v) { m_settings.panelSheenOpacityPct = v; });
    panelCard->body()->addWidget(shOp);

    auto *dOp = new SliderRow(QStringLiteral("Popup / Menu Opacity"), 30, 95, m_settings.popupOpacityPct, QStringLiteral("%"));
    connect(dOp, &SliderRow::valueChanged, this, [this](int v) { m_settings.popupOpacityPct = v; });
    panelCard->body()->addWidget(dOp);

    auto *dRad = new SliderRow(QStringLiteral("Popup Corner Radius"), 2, 16, m_settings.popupRadius, QStringLiteral(" px"));
    connect(dRad, &SliderRow::valueChanged, this, [this](int v) { m_settings.popupRadius = v; });
    panelCard->body()->addWidget(dRad);

    auto *btnRow = new QHBoxLayout();
    auto *applyBtn = new QPushButton(QStringLiteral("Apply & Reload Panels"), panelCard);
    applyBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    applyBtn->setCursor(Qt::PointingHandCursor);
    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        m_backend.applyPanelTheme(m_settings, true);
        showToast(QStringLiteral("Panels reloaded!"));
    });

    auto *restoreBtn = new QPushButton(QStringLiteral("Restore Pre-Theme Backup"), panelCard);
    restoreBtn->setObjectName(QStringLiteral("DangerBtn"));
    restoreBtn->setCursor(Qt::PointingHandCursor);
    connect(restoreBtn, &QPushButton::clicked, this, [this]() {
        auto ans = QMessageBox::question(this, QStringLiteral("Restore Backup"),
                                         QStringLiteral("Revert Plasma theme and colors back to your pre-LiquidGlass backup?"));
        if (ans == QMessageBox::Yes && m_backend.restoreLiquidGlassBackup()) {
            showToast(QStringLiteral("Restoring backup..."));
        }
    });

    btnRow->addWidget(applyBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(restoreBtn);
    panelCard->body()->addLayout(btnRow);

    lay->addWidget(panelCard);
    lay->addStretch(1);
    return page;
}

QWidget *MainWindow::buildTransparencyPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Terminal & Dolphin"),
        QStringLiteral("Adjust Konsole and Dolphin blurred background transparency (takes effect on newly opened windows)."),
        &lay);

    auto applyTrans = [this]() {
        scheduleLiveApply([this]() {
            m_backend.applyTransparency(m_settings);
            showToast(QStringLiteral("Saved (open new window to preview)"));
        });
    };

    auto *kCard = new SectionCard(QStringLiteral("Konsole (Terminal — Translucent)"));
    auto *kOp = new SliderRow(QStringLiteral("Terminal Background Opacity"), 20, 100, m_settings.konsoleOpacityPct, QStringLiteral("%"));
    connect(kOp, &SliderRow::valueChanged, this, [this, applyTrans](int v) { m_settings.konsoleOpacityPct = v; applyTrans(); });
    kCard->body()->addWidget(kOp);

    auto *kBlur = new ToggleRow(QStringLiteral("Blur Behind Terminal"),
                                QStringLiteral("Uses KWin's native blur behind Konsole"),
                                m_settings.konsoleBlur);
    kBlur->toggle()->setAccentColor(m_accent);
    connect(kBlur, &ToggleRow::toggled, this, [this, applyTrans](bool on) { m_settings.konsoleBlur = on; applyTrans(); });
    kCard->body()->addWidget(kBlur);

    auto *testK = new QPushButton(QStringLiteral("Open Test Konsole"), kCard);
    testK->setObjectName(QStringLiteral("ActionBtn"));
    testK->setCursor(Qt::PointingHandCursor);
    connect(testK, &QPushButton::clicked, this, [this]() {
        m_backend.applyTransparency(m_settings);
        m_backend.launchTestApp(QStringLiteral("konsole"));
    });
    kCard->body()->addWidget(testK, 0, Qt::AlignLeft);
    lay->addWidget(kCard);

    auto *dCard = new SectionCard(QStringLiteral("Dolphin (File Manager — Kvantum)"));
    auto *dTrans = new SliderRow(QStringLiteral("Dolphin Transparency"), 0, 85, m_settings.dolphinTransparencyPct, QStringLiteral("%"));
    connect(dTrans, &SliderRow::valueChanged, this, [this, applyTrans](int v) { m_settings.dolphinTransparencyPct = v; applyTrans(); });
    dCard->body()->addWidget(dTrans);

    auto *mTrans = new SliderRow(QStringLiteral("Context Menu Transparency"), 0, 60, m_settings.dolphinMenuTransparencyPct, QStringLiteral("%"));
    connect(mTrans, &SliderRow::valueChanged, this, [this, applyTrans](int v) { m_settings.dolphinMenuTransparencyPct = v; applyTrans(); });
    dCard->body()->addWidget(mTrans);

    auto *dView = new ToggleRow(QStringLiteral("Transparent File View"),
                                QStringLiteral("Keeps folder icons and text 100% opaque while making the view background transparent"),
                                m_settings.dolphinTransparentView);
    dView->toggle()->setAccentColor(m_accent);
    connect(dView, &ToggleRow::toggled, this, [this, applyTrans](bool on) { m_settings.dolphinTransparentView = on; applyTrans(); });
    dCard->body()->addWidget(dView);

    auto *dBlur = new ToggleRow(QStringLiteral("Blur Behind Dolphin & Menus"),
                                QStringLiteral("Enables KWin blur on Kvantum-styled windows"),
                                m_settings.kvantumBlur);
    dBlur->toggle()->setAccentColor(m_accent);
    connect(dBlur, &ToggleRow::toggled, this, [this, applyTrans](bool on) { m_settings.kvantumBlur = on; applyTrans(); });
    dCard->body()->addWidget(dBlur);

    auto *testD = new QPushButton(QStringLiteral("Open Test Dolphin"), dCard);
    testD->setObjectName(QStringLiteral("ActionBtn"));
    testD->setCursor(Qt::PointingHandCursor);
    connect(testD, &QPushButton::clicked, this, [this]() {
        m_backend.applyTransparency(m_settings);
        m_backend.launchTestApp(QStringLiteral("dolphin"));
    });
    dCard->body()->addWidget(testD, 0, Qt::AlignLeft);
    lay->addWidget(dCard);

    lay->addStretch(1);
    return page;
}

QWidget *MainWindow::buildTilingPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Tiling & Animations"),
        QStringLiteral("Control Krohnkite Hyprland-spiral gaps, behavior, Alt+Tab scope, and smooth animation speeds."),
        &lay);

    auto applyLive = [this]() {
        scheduleLiveApply([this]() {
            m_backend.applyTilingAndAnimations(m_settings);
            showToast(QStringLiteral("Tiling & animations updated"));
        });
    };

    auto *gapCard = new SectionCard(QStringLiteral("Window Gaps (Krohnkite Spiral)"));
    auto *gBet = new SliderRow(QStringLiteral("Gap Between Windows"), 0, 32, m_settings.gapBetween, QStringLiteral(" px"));
    connect(gBet, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.gapBetween = v; applyLive(); });
    gapCard->body()->addWidget(gBet);

    auto *gOut = new SliderRow(QStringLiteral("Top & Side Screen Gaps"), 0, 32, m_settings.gapOuter, QStringLiteral(" px"));
    connect(gOut, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.gapOuter = v; applyLive(); });
    gapCard->body()->addWidget(gOut);

    auto *gBot = new SliderRow(QStringLiteral("Bottom Panel Gap"), 0, 48, m_settings.gapBottom, QStringLiteral(" px"));
    connect(gBot, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.gapBottom = v; applyLive(); });
    gapCard->body()->addWidget(gBot);
    lay->addWidget(gapCard);

    auto *behCard = new SectionCard(QStringLiteral("Window Behavior & Alt+Tab"));
    auto addT = [&](const QString &lbl, const QString &desc, bool init, std::function<void(bool)> setter) {
        auto *t = new ToggleRow(lbl, desc, init);
        t->toggle()->setAccentColor(m_accent);
        connect(t, &ToggleRow::toggled, this, [setter, applyLive](bool on) { setter(on); applyLive(); });
        behCard->body()->addWidget(t);
    };
    addT(QStringLiteral("Transparent Drag Snap Preview"), QStringLiteral("Shows frosted target box when dragging tiled windows"),
         m_settings.dragPreview, [this](bool v) { m_settings.dragPreview = v; });
    addT(QStringLiteral("Hide Titlebars on Tiled Windows"), QStringLiteral("Cleaner Hyprland-style frameless tiles"),
         m_settings.noTileBorder, [this](bool v) { m_settings.noTileBorder = v; });
    addT(QStringLiteral("Follow Window Across Workspaces"), QStringLiteral("Meta+Shift+1..5 moves you to the destination workspace too"),
         m_settings.followMovedWindow, [this](bool v) { m_settings.followMovedWindow = v; });
    addT(QStringLiteral("Hold Meta+X / Meta+Z Drag & Resize"), QStringLiteral("Shows hand/resize cursor and blocks typing while held"),
         m_settings.metaXZDragResize, [this](bool v) { m_settings.metaXZDragResize = v; });
    addT(QStringLiteral("Alt+Tab Includes All Workspaces"), QStringLiteral("Switch directly to windows on any virtual desktop"),
         m_settings.altTabAllWorkspaces, [this](bool v) { m_settings.altTabAllWorkspaces = v; });
    addT(QStringLiteral("Alt+Tab Includes Both Monitors"), QStringLiteral("Shows windows from both screens in the switcher"),
         m_settings.altTabAllMonitors, [this](bool v) { m_settings.altTabAllMonitors = v; });
    lay->addWidget(behCard);

    auto *animCard = new SectionCard(QStringLiteral("Animations"));
    auto *gSpeed = new SliderRow(QStringLiteral("Global Animation Scale"), 2, 25,
                                 qRound(m_settings.animSpeedFactor * 10.0), QStringLiteral("x"), 0.1, 1);
    connect(gSpeed, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.animSpeedFactor = v * 0.1; applyLive(); });
    animCard->body()->addWidget(gSpeed);

    auto *tileDur = new SliderRow(QStringLiteral("Tile Resize Duration"), 100, 800, m_settings.hyprTileDuration, QStringLiteral(" ms"));
    connect(tileDur, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.hyprTileDuration = v; applyLive(); });
    animCard->body()->addWidget(tileDur);

    auto *openDur = new SliderRow(QStringLiteral("Window Open / Unfold"), 100, 800, m_settings.popinContractDuration, QStringLiteral(" ms"));
    connect(openDur, &SliderRow::valueChanged, this, [this, applyLive](int v) {
        m_settings.popinContractDuration = v;
        m_settings.popinInDuration = qMax(100, v - 40);
        applyLive();
    });
    animCard->body()->addWidget(openDur);

    auto *closeDur = new SliderRow(QStringLiteral("Window Close Pop-out"), 100, 600, m_settings.popinOutDuration, QStringLiteral(" ms"));
    connect(closeDur, &SliderRow::valueChanged, this, [this, applyLive](int v) { m_settings.popinOutDuration = v; applyLive(); });
    animCard->body()->addWidget(closeDur);
    lay->addWidget(animCard);

    lay->addStretch(1);
    return page;
}

void MainWindow::refreshHardwareCard() {
    const LiveHardwareState st = m_backend.queryHardwareState();
    if (m_gmMasterToggle) {
        m_gmMasterToggle->setCheckedInstant(st.gameModeManual);
    }
    if (m_gmStatusLbl) {
        const bool active = st.gameModeClients > 0 || st.gameModeManual;
        const int games = qMax(0, st.gameModeClients - (st.gameModeManual ? 1 : 0));
        if (!active) {
            m_gmStatusLbl->setText(QStringLiteral("Status: Off (0 active clients)"));
            m_gmStatusLbl->setStyleSheet(QStringLiteral("color: rgba(235, 238, 242, 160); font-weight: 600;"));
        } else if (st.gameModeManual && games > 0) {
            m_gmStatusLbl->setText(QStringLiteral("Status: ACTIVE — Manual + %1 game(s)").arg(games));
            m_gmStatusLbl->setStyleSheet(QStringLiteral("color: #2be4a7; font-weight: 700;"));
        } else if (st.gameModeManual) {
            m_gmStatusLbl->setText(QStringLiteral("Status: ACTIVE (Manual toggle ON)"));
            m_gmStatusLbl->setStyleSheet(QStringLiteral("color: #2be4a7; font-weight: 700;"));
        } else {
            m_gmStatusLbl->setText(QStringLiteral("Status: ACTIVE (Auto: %1 game(s))").arg(games));
            m_gmStatusLbl->setStyleSheet(QStringLiteral("color: #2be4a7; font-weight: 700;"));
        }
    }
    if (m_m900StatusLbl && m_m900DetailLbl) {
        if (st.m900Percent >= 0) {
            m_m900StatusLbl->setText(QStringLiteral("Delux M900 PAW3395 — %1%2%")
                                         .arg(st.m900Charging ? QStringLiteral("⚡ ") : QString())
                                         .arg(st.m900Percent));
        } else {
            m_m900StatusLbl->setText(QStringLiteral("Delux M900 PAW3395 — Waiting for packet"));
        }
        if (!st.m900Connected) {
            m_m900DetailLbl->setText(QStringLiteral("Receiver disconnected"));
        } else if (st.m900Wired) {
            m_m900DetailLbl->setText(QStringLiteral("Connected via Wired USB • Charging"));
        } else if (st.m900Sleeping) {
            m_m900DetailLbl->setText(QStringLiteral("8K Wireless Receiver • Sleeping (last known level)"));
        } else {
            m_m900DetailLbl->setText(QStringLiteral("8K Wireless Receiver • Active (0.0% idle CPU daemon)"));
        }
    }
}

QWidget *MainWindow::buildGameModePage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("GameMode & Mouse"),
        QStringLiteral("Live control for Feral GameMode (synced with your bottom panel) and Delux M900 mouse monitor."),
        &lay);

    auto *gmLive = new SectionCard(QStringLiteral("Feral GameMode (Live Toggle)"));
    auto *topRow = new QHBoxLayout();
    auto *infoCol = new QVBoxLayout();
    infoCol->setSpacing(2);
    m_gmStatusLbl = new QLabel(QStringLiteral("Checking..."), gmLive);
    auto *tip = new QLabel(QStringLiteral("Synced live with the bottom panel pill. Steam tip: gamemoderun %command%"), gmLive);
    tip->setObjectName(QStringLiteral("RowDesc"));
    infoCol->addWidget(m_gmStatusLbl);
    infoCol->addWidget(tip);

    m_gmMasterToggle = new FlatToggle(gmLive);
    m_gmMasterToggle->setAccentColor(QColor(43, 228, 167));
    connect(m_gmMasterToggle, &FlatToggle::toggled, this, [this](bool on) {
        m_backend.setGameModeManual(on);
        QTimer::singleShot(180, this, &MainWindow::refreshHardwareCard);
        showToast(on ? QStringLiteral("GameMode turned ON") : QStringLiteral("GameMode turned OFF"));
    });

    topRow->addLayout(infoCol, 1);
    topRow->addWidget(m_gmMasterToggle, 0, Qt::AlignVCenter);
    gmLive->body()->addLayout(topRow);
    lay->addWidget(gmLive);

    auto *gmCfg = new SectionCard(QStringLiteral("GameMode Tuning (~/.config/gamemode.ini)"));
    auto applyGm = [this]() {
        scheduleLiveApply([this]() {
            m_backend.applyGameModeConfig(m_settings);
            showToast(QStringLiteral("gamemode.ini saved & reloaded"));
        });
    };

    auto *govRow = new QHBoxLayout();
    auto *govLbl = new QLabel(QStringLiteral("CPU Governor When Active"), gmCfg);
    govLbl->setObjectName(QStringLiteral("RowLabel"));
    auto *govBox = new QComboBox(gmCfg);
    govBox->addItems({QStringLiteral("performance"), QStringLiteral("powersave")});
    govBox->setCurrentText(m_settings.desiredGov);
    connect(govBox, &QComboBox::currentTextChanged, this, [this, applyGm](const QString &txt) { m_settings.desiredGov = txt; applyGm(); });
    govRow->addWidget(govLbl, 1);
    govRow->addWidget(govBox);
    gmCfg->body()->addLayout(govRow);

    auto *reniceSlider = new SliderRow(QStringLiteral("Process Priority (renice)"), 0, 20, m_settings.renice);
    connect(reniceSlider, &SliderRow::valueChanged, this, [this, applyGm](int v) { m_settings.renice = v; applyGm(); });
    gmCfg->body()->addWidget(reniceSlider);

    auto *scrToggle = new ToggleRow(QStringLiteral("Prevent Screen Blanking While Active"),
                                    QStringLiteral("Inhibits idle screensaver/sleep during gaming sessions"),
                                    m_settings.inhibitScreensaver);
    scrToggle->toggle()->setAccentColor(m_accent);
    connect(scrToggle, &ToggleRow::toggled, this, [this, applyGm](bool on) { m_settings.inhibitScreensaver = on; applyGm(); });
    gmCfg->body()->addWidget(scrToggle);

    auto *rtToggle = new ToggleRow(QStringLiteral("Soft Realtime Scheduling"),
                                   QStringLiteral("Enables SCHED_ISO / soft realtime when supported"),
                                   m_settings.softRealtime);
    rtToggle->toggle()->setAccentColor(m_accent);
    connect(rtToggle, &ToggleRow::toggled, this, [this, applyGm](bool on) { m_settings.softRealtime = on; applyGm(); });
    gmCfg->body()->addWidget(rtToggle);
    lay->addWidget(gmCfg);

    auto *mCard = new SectionCard(QStringLiteral("Delux M900 Battery Daemon"));
    m_m900StatusLbl = new QLabel(QStringLiteral("Loading..."), mCard);
    m_m900StatusLbl->setObjectName(QStringLiteral("CardTitle"));
    m_m900DetailLbl = new QLabel(mCard);
    m_m900DetailLbl->setObjectName(QStringLiteral("RowDesc"));
    mCard->body()->addWidget(m_m900StatusLbl);
    mCard->body()->addWidget(m_m900DetailLbl);

    auto *mBtns = new QHBoxLayout();
    auto *refBtn = new QPushButton(QStringLiteral("Refresh Status"), mCard);
    refBtn->setObjectName(QStringLiteral("ActionBtn"));
    refBtn->setCursor(Qt::PointingHandCursor);
    connect(refBtn, &QPushButton::clicked, this, [this]() {
        refreshHardwareCard();
        showToast(QStringLiteral("Refreshed hardware status"));
    });

    auto *rstBtn = new QPushButton(QStringLiteral("Restart Battery Daemon"), mCard);
    rstBtn->setObjectName(QStringLiteral("ActionBtn"));
    rstBtn->setCursor(Qt::PointingHandCursor);
    connect(rstBtn, &QPushButton::clicked, this, [this]() {
        m_backend.restartM900Daemon();
        QTimer::singleShot(400, this, &MainWindow::refreshHardwareCard);
        showToast(QStringLiteral("Restarted m900-battery.service"));
    });

    mBtns->addWidget(refBtn);
    mBtns->addWidget(rstBtn);
    mBtns->addStretch(1);
    mCard->body()->addLayout(mBtns);
    lay->addWidget(mCard);

    lay->addStretch(1);
    return page;
}

QWidget *MainWindow::buildShortcutsPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Desktop Shortcuts"),
        QStringLiteral("Quick reference for your StarFall / Hyprland-style controls."),
        &lay);

    auto addGroup = [&](const QString &title, const QList<QPair<QString, QString>> &rows) {
        auto *card = new SectionCard(title);
        auto *grid = new QGridLayout();
        grid->setHorizontalSpacing(18);
        grid->setVerticalSpacing(7);
        for (int i = 0; i < rows.size(); ++i) {
            auto *k = new QLabel(rows[i].first, card);
            k->setObjectName(QStringLiteral("ValueBadge"));
            k->setAlignment(Qt::AlignCenter);
            k->setMinimumWidth(145);
            auto *d = new QLabel(rows[i].second, card);
            d->setObjectName(QStringLiteral("RowLabel"));
            grid->addWidget(k, i, 0, Qt::AlignLeft);
            grid->addWidget(d, i, 1);
        }
        grid->setColumnStretch(1, 1);
        card->body()->addLayout(grid);
        lay->addWidget(card);
    };

    addGroup(QStringLiteral("Workspaces & Monitors"), {
        {QStringLiteral("Meta + 1..5"), QStringLiteral("Switch persistent workspace on the focused monitor (independent per screen)")},
        {QStringLiteral("Meta + 6..0"), QStringLiteral("Create & switch dynamic workspace 6..10 on demand (auto-cleans when empty)")},
        {QStringLiteral("Meta + Shift + 1..0"), QStringLiteral("Send focused window to workspace 1..10 and follow it")},
        {QStringLiteral("Alt + Tab"), QStringLiteral("Switch between all open windows across all workspaces & monitors")},
        {QStringLiteral("Scroll on Workspace Pill"), QStringLiteral("Step through workspaces on that monitor")},
    });

    addGroup(QStringLiteral("Windows & Tiling"), {
        {QStringLiteral("Hold Meta + X + Drag"), QStringLiteral("Move window (hand cursor immediately, keyboard blocked)")},
        {QStringLiteral("Hold Meta + Z + Drag"), QStringLiteral("Resize window (resize cursor immediately, keyboard blocked)")},
        {QStringLiteral("Meta + Q"), QStringLiteral("Close active window")},
        {QStringLiteral("Meta + F / Meta + M"), QStringLiteral("Toggle fullscreen / maximize")},
        {QStringLiteral("Meta + T / Ctrl+Alt+T"), QStringLiteral("Open Konsole (translucent terminal)")},
        {QStringLiteral("Meta + W"), QStringLiteral("Open Zen Browser")},
        {QStringLiteral("Meta + Shift + S"), QStringLiteral("Rectangular screenshot (Spectacle)")},
    });

    auto *openKcm = new QPushButton(QStringLiteral("Open KDE Shortcuts Settings..."), page);
    openKcm->setObjectName(QStringLiteral("ActionBtn"));
    openKcm->setCursor(Qt::PointingHandCursor);
    connect(openKcm, &QPushButton::clicked, this, [this]() {
        m_backend.launchTestApp(QStringLiteral("shortcuts"));
    });
    lay->addWidget(openKcm, 0, Qt::AlignLeft);

    lay->addStretch(1);
    return page;
}

static void clearLayoutItems(QLayout *lay) {
    if (!lay) return;
    while (QLayoutItem *item = lay->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->deleteLater();
        } else if (QLayout *child = item->layout()) {
            clearLayoutItems(child);
        }
        delete item;
    }
}

QWidget *MainWindow::buildTrayPage() {
    QVBoxLayout *lay = nullptr;
    QWidget *page = makePageShell(
        QStringLiteral("Bottom-Right Icons"),
        QStringLiteral("Control which apps, system icons, and widgets appear directly on your bottom-right panel vs inside the ^ hidden icons popup. Changes apply live to both monitors."),
        &lay);

    // Top action bar
    auto *bar = new QHBoxLayout();
    bar->setSpacing(8);

    auto *refreshBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), QStringLiteral(" Refresh Live Icons"), page);
    refreshBtn->setObjectName(QStringLiteral("ActionBtn"));
    refreshBtn->setCursor(Qt::PointingHandCursor);
    connect(refreshBtn, &QPushButton::clicked, this, [this]() {
        populateTrayLists();
        showToast(QStringLiteral("Refreshed live tray icons"));
    });

    auto *hideAllBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-hidden")), QStringLiteral(" Hide All Background Apps"), page);
    hideAllBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    hideAllBtn->setCursor(Qt::PointingHandCursor);
    connect(hideAllBtn, &QPushButton::clicked, this, [this]() {
        QStringList ids;
        for (const auto &it : m_trayState.appItems) {
            ids.append(it.id);
        }
        m_backend.hideAllTrayApps(ids);
        QTimer::singleShot(150, this, &MainWindow::populateTrayLists);
        showToast(QStringLiteral("Moved all background apps to ^ hidden icons"));
    });

    bar->addWidget(refreshBtn);
    bar->addWidget(hideAllBtn);
    bar->addStretch(1);
    lay->addLayout(bar);

    // Card 1: Size, spacing & custom right-side widgets
    auto *widgetsCard = new SectionCard(
        QStringLiteral("Tray Size & Right-Side Widgets"),
        QStringLiteral("Adjust tray icon size/spacing and toggle custom pills on both monitors."));

    m_trayCompactToggle = new ToggleRow(
        QStringLiteral("Compact Tray Icons (Match Widget Size)"),
        QStringLiteral("Keeps system tray icons crisp at 16px to match GameMode & M900 pills instead of stretching to panel height"),
        true);
    m_trayCompactToggle->toggle()->setAccentColor(m_accent);
    connect(m_trayCompactToggle, &ToggleRow::toggled, this, [this](bool on) {
        m_trayState.compactIcons = on;
        m_backend.setTrayAppearance(m_trayState.compactIcons, m_trayState.iconSpacing);
        showToast(on ? QStringLiteral("Compact 16px tray icons enabled") : QStringLiteral("Full-height tray icons enabled"));
    });
    widgetsCard->body()->addWidget(m_trayCompactToggle);

    m_traySpacingSlider = new SliderRow(QStringLiteral("Icon Spacing"), 0, 4, 1);
    connect(m_traySpacingSlider, &SliderRow::valueChanged, this, [this](int v) {
        m_trayState.iconSpacing = v;
        scheduleLiveApply([this]() {
            m_backend.setTrayAppearance(m_trayState.compactIcons, m_trayState.iconSpacing);
            showToast(QStringLiteral("Updated tray icon spacing"));
        });
    });
    widgetsCard->body()->addWidget(m_traySpacingSlider);

    m_trayGmWidgetToggle = new ToggleRow(
        QStringLiteral("GameMode Toggle Pill"),
        QStringLiteral("Show the quick GameMode ON/Off pill next to the tray on both monitors"),
        true);
    m_trayGmWidgetToggle->toggle()->setAccentColor(m_accent);
    connect(m_trayGmWidgetToggle, &ToggleRow::toggled, this, [this](bool on) {
        m_trayState.showGameModeWidget = on;
        m_backend.setRightPanelWidgetVisible(QStringLiteral("org.caelestia.gamemode"), on);
        showToast(on ? QStringLiteral("Added GameMode pill to panels") : QStringLiteral("Removed GameMode pill"));
    });
    widgetsCard->body()->addWidget(m_trayGmWidgetToggle);

    m_trayM900WidgetToggle = new ToggleRow(
        QStringLiteral("Delux M900 Battery Pill"),
        QStringLiteral("Show live wireless/charging mouse battery percentage next to the tray"),
        true);
    m_trayM900WidgetToggle->toggle()->setAccentColor(m_accent);
    connect(m_trayM900WidgetToggle, &ToggleRow::toggled, this, [this](bool on) {
        m_trayState.showM900Widget = on;
        m_backend.setRightPanelWidgetVisible(QStringLiteral("org.caelestia.m900battery"), on);
        showToast(on ? QStringLiteral("Added M900 Battery pill to panels") : QStringLiteral("Removed M900 Battery pill"));
    });
    widgetsCard->body()->addWidget(m_trayM900WidgetToggle);

    m_trayShowDeskToggle = new ToggleRow(
        QStringLiteral("Show Desktop Button"),
        QStringLiteral("Compact circular button at the far right edge to peek at desktop"),
        true);
    m_trayShowDeskToggle->toggle()->setAccentColor(m_accent);
    connect(m_trayShowDeskToggle, &ToggleRow::toggled, this, [this](bool on) {
        m_trayState.showDesktopWidget = on;
        m_backend.setRightPanelWidgetVisible(QStringLiteral("org.caelestia.showdesktop"), on);
        showToast(on ? QStringLiteral("Added Show Desktop button") : QStringLiteral("Removed Show Desktop button"));
    });
    widgetsCard->body()->addWidget(m_trayShowDeskToggle);

    lay->addWidget(widgetsCard);

    // Card 2: Background & Running Programs (StatusNotifierItems)
    auto *appsCard = new SectionCard(
        QStringLiteral("Background & Running Apps"),
        QStringLiteral("New programs automatically tuck into ^ Hidden Icons unless you set them to Always Show here."));
    m_trayAppsLay = new QVBoxLayout();
    m_trayAppsLay->setContentsMargins(0, 2, 0, 2);
    m_trayAppsLay->setSpacing(6);
    appsCard->body()->addLayout(m_trayAppsLay);
    lay->addWidget(appsCard);

    // Card 3: Built-in System Icons
    auto *sysCard = new SectionCard(
        QStringLiteral("System Icons"),
        QStringLiteral("Choose whether each Plasma system indicator stays on the panel, auto-shows when relevant, hides in ^, or is disabled."));
    m_traySysLay = new QVBoxLayout();
    m_traySysLay->setContentsMargins(0, 2, 0, 2);
    m_traySysLay->setSpacing(6);
    sysCard->body()->addLayout(m_traySysLay);
    lay->addWidget(sysCard);

    populateTrayLists();

    lay->addStretch(1);
    return page;
}

void MainWindow::populateTrayLists() {
    if (!m_trayAppsLay || !m_traySysLay) return;

    m_trayState = m_backend.loadTrayState();

    if (m_trayCompactToggle) m_trayCompactToggle->setCheckedSilent(m_trayState.compactIcons);
    if (m_traySpacingSlider) m_traySpacingSlider->setValueSilent(m_trayState.iconSpacing);
    if (m_trayGmWidgetToggle) m_trayGmWidgetToggle->setCheckedSilent(m_trayState.showGameModeWidget);
    if (m_trayM900WidgetToggle) m_trayM900WidgetToggle->setCheckedSilent(m_trayState.showM900Widget);
    if (m_trayShowDeskToggle) m_trayShowDeskToggle->setCheckedSilent(m_trayState.showDesktopWidget);

    clearLayoutItems(m_trayAppsLay);
    clearLayoutItems(m_traySysLay);

    auto buildItemRow = [this](const TrayItemEntry &entry, bool isApp) -> QWidget * {
        auto *row = new QWidget();
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 2, 0, 2);
        h->setSpacing(10);

        auto *ic = new QLabel(row);
        QIcon icon = QIcon::fromTheme(entry.iconName);
        if (icon.isNull()) icon = QIcon::fromTheme(isApp ? QStringLiteral("application-x-executable") : QStringLiteral("preferences-system"));
        ic->setPixmap(icon.pixmap(18, 18));
        ic->setFixedSize(20, 20);
        ic->setAlignment(Qt::AlignCenter);

        auto *textBox = new QVBoxLayout();
        textBox->setContentsMargins(0, 0, 0, 0);
        textBox->setSpacing(1);

        QString titleText = entry.label;
        if (isApp && entry.isRunning) {
            titleText += QStringLiteral("  •  Running");
        }
        auto *lbl = new QLabel(titleText, row);
        lbl->setObjectName(QStringLiteral("RowLabel"));
        textBox->addWidget(lbl);

        auto *sub = new QLabel(entry.id, row);
        sub->setObjectName(QStringLiteral("RowDesc"));
        textBox->addWidget(sub);

        auto *combo = new QComboBox(row);
        combo->setMinimumWidth(148);
        combo->setCursor(Qt::PointingHandCursor);
        if (isApp) {
            combo->addItem(QStringLiteral("Always Show"), QStringLiteral("shown"));
            combo->addItem(QStringLiteral("Auto"), QStringLiteral("auto"));
            combo->addItem(QStringLiteral("Hidden in ^"), QStringLiteral("hidden"));
        } else {
            combo->addItem(QStringLiteral("Always Show"), QStringLiteral("shown"));
            combo->addItem(QStringLiteral("Auto (Relevant)"), QStringLiteral("auto"));
            combo->addItem(QStringLiteral("Hidden in ^"), QStringLiteral("hidden"));
            combo->addItem(QStringLiteral("Disabled"), QStringLiteral("disabled"));
        }
        int idx = combo->findData(entry.mode);
        combo->setCurrentIndex(idx >= 0 ? idx : 1);

        const QString itemId = entry.id;
        const QString itemLabel = entry.label;
        connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, itemId, itemLabel, isApp](int i) {
            const QString mode = combo->itemData(i).toString();
            m_backend.setTrayItemMode(itemId, isApp, mode);
            showToast(itemLabel + QStringLiteral(" → ") + combo->itemText(i));
        });

        h->addWidget(ic);
        h->addLayout(textBox, 1);
        h->addWidget(combo);
        return row;
    };

    if (m_trayState.appItems.isEmpty()) {
        auto *emptyLbl = new QLabel(QStringLiteral("No background tray apps detected yet. Open an app with a tray icon and click Refresh."));
        emptyLbl->setObjectName(QStringLiteral("RowDesc"));
        emptyLbl->setWordWrap(true);
        m_trayAppsLay->addWidget(emptyLbl);
    } else {
        for (const auto &entry : m_trayState.appItems) {
            m_trayAppsLay->addWidget(buildItemRow(entry, true));
        }
    }

    for (const auto &entry : m_trayState.systemItems) {
        m_traySysLay->addWidget(buildItemRow(entry, false));
    }
}
