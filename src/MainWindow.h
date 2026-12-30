#pragma once

#include "ConfigBackend.h"
#include "Widgets.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void buildUi();
    void rebuildSettingPages();
    void applyStarFallStyle();
    QWidget *buildThemesPage();
    QWidget *buildBordersPage();
    QWidget *buildPanelPage();
    QWidget *buildTrayPage();
    QWidget *buildTransparencyPage();
    QWidget *buildTilingPage();
    QWidget *buildGameModePage();
    QWidget *buildShortcutsPage();

    void populateThemesGrid();
    void populateTrayLists();
    void onThemeClicked(const QString &themeId);
    void scheduleLiveApply(std::function<void()> fn);
    void showToast(const QString &text);
    void refreshHardwareCard();
    void updateColorSwatch();

    ConfigBackend m_backend;
    SystemSettings m_settings;
    QList<ThemePack> m_themes;
    QString m_activeThemeId;
    QColor m_accent;
    QColor m_surface;
    bool m_applyingTheme = false;

    QStackedWidget *m_stack = nullptr;
    QButtonGroup *m_navGroup = nullptr;
    QLabel *m_toast = nullptr;
    QTimer m_toastTimer;
    QTimer m_debounceTimer;
    std::function<void()> m_pendingApply;

    // Themes grid container
    QWidget *m_themesGridHost = nullptr;
    QGridLayout *m_themesGrid = nullptr;

    // Bottom-right tray lists
    TrayState m_trayState;
    QVBoxLayout *m_trayAppsLay = nullptr;
    QVBoxLayout *m_traySysLay = nullptr;
    ToggleRow *m_trayCompactToggle = nullptr;
    SliderRow *m_traySpacingSlider = nullptr;
    ToggleRow *m_trayGmWidgetToggle = nullptr;
    ToggleRow *m_trayM900WidgetToggle = nullptr;
    ToggleRow *m_trayShowDeskToggle = nullptr;

    // Color swatch
    QPushButton *m_colorBtn = nullptr;

    // Live hardware widgets
    FlatToggle *m_gmMasterToggle = nullptr;
    QLabel *m_gmStatusLbl = nullptr;
    QLabel *m_m900StatusLbl = nullptr;
    QLabel *m_m900DetailLbl = nullptr;
    QTimer m_hwRefreshTimer;
};
