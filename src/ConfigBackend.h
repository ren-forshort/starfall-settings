#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

struct SystemSettings {
    // Borders & Corners (kwinrc [Round-Corners] + kdeglobals)
    bool roundCornersEnabled = true;
    int cornerRadius = 8;
    double outlineThickness = 1.75;
    int outlineAlpha = 225;
    double rimThickness = 0.75;
    int rimAlpha = 52;
    int glowSize = 20;
    int glowAlpha = 55;
    bool adaptBorderToWallpaper = true;
    QColor customBorderColor = QColor(255, 255, 255);

    // Panel & Blur (LiquidGlass-Mist SVGs + kwinrc [Effect-blur])
    QString panelSurfaceHex = QStringLiteral("#0f121b");
    QString panelBorderHex = QStringLiteral("#c6d8ff");
    int panelOpacityPct = 46;
    int panelRadius = 6;
    int panelBorderOpacityPct = 8;
    int panelSheenOpacityPct = 0;
    int popupOpacityPct = 70;
    int popupRadius = 9;
    int blurStrength = 5;
    int blurNoise = 0;

    // Transparency (Konsole + Dolphin Kvantum)
    int konsoleOpacityPct = 50;
    bool konsoleBlur = true;
    QString konsoleBgHex = QStringLiteral("#0f121b");
    int dolphinTransparencyPct = 66;
    int dolphinMenuTransparencyPct = 22;
    bool dolphinTransparentView = true;
    bool kvantumBlur = true;
    QString dolphinBgHex = QStringLiteral("#0f121b");
    QString dolphinAccentHex = QStringLiteral("#8fa8ff");

    // Tiling & Animations (kwinrc + kdeglobals)
    int gapBetween = 10;
    int gapOuter = 10;
    int gapBottom = 20;
    bool dragPreview = true;
    bool noTileBorder = true;
    bool movePointerOnFocus = true;
    bool followMovedWindow = true;
    bool metaXZDragResize = true;
    bool altTabAllWorkspaces = true;
    bool altTabAllMonitors = true;
    double animSpeedFactor = 1.2;
    int hyprTileDuration = 480;
    int popinInDuration = 440;
    int popinContractDuration = 480;
    int popinOutDuration = 300;

    // GameMode (gamemode.ini)
    QString desiredGov = QStringLiteral("performance");
    int renice = 10;
    bool inhibitScreensaver = true;
    bool softRealtime = true;
};

struct ThemePack {
    QString id;
    QString name;
    QString description;
    QString author;
    QString folderPath;
    QString previewPath;
    QString wallpaperPath;

    // Palette
    QColor surface = QColor(QStringLiteral("#0f121b"));
    QColor surfaceAlt = QColor(QStringLiteral("#161b29"));
    QColor text = QColor(QStringLiteral("#eef2fa"));
    QColor accent = QColor(QStringLiteral("#8fa8ff"));
    bool adaptAccentFromWallpaper = true;

    // Panel
    int panelOpacity = 46;
    int panelRadius = 6;
    QColor panelBorderColor = QColor(QStringLiteral("#ffffff"));
    int panelBorderOpacity = 8;
    int panelSheenOpacity = 0;
    int popupOpacity = 70;
    int popupRadius = 9;
    int blurStrength = 5;
    int blurNoise = 0;

    // Borders
    bool bordersEnabled = true;
    int windowRadius = 8;
    double borderThickness = 1.75;
    int borderAlpha = 225;
    QString borderColorMode = QStringLiteral("wallpaper"); // wallpaper | accent | custom
    QColor borderCustomColor = QColor(QStringLiteral("#ffffff"));
    double rimThickness = 0.75;
    int rimAlpha = 55;
    int glowSize = 20;
    int glowAlpha = 55;

    // Apps
    int konsoleOpacity = 50;
    bool konsoleBlur = true;
    QColor konsoleBg = QColor(QStringLiteral("#12151a"));
    int dolphinTransparency = 66;
    int dolphinMenuTransparency = 22;
    bool dolphinTransparentView = true;
    bool kvantumBlur = true;
    QColor dolphinBg = QColor(QStringLiteral("#12151a"));
    QColor dolphinAccent = QColor(QStringLiteral("#4a5568"));

    // Optional gaps
    bool hasGaps = false;
    int gapBetween = 10;
    int gapOuter = 10;
    int gapBottom = 20;
};

struct LiveHardwareState {
    int gameModeClients = 0;
    bool gameModeManual = false;
    bool m900Connected = false;
    bool m900Wired = false;
    bool m900Sleeping = false;
    bool m900Charging = false;
    int m900Percent = -1;
};

struct TrayItemEntry {
    QString id;
    QString label;
    QString iconName;
    bool isApp = false;
    bool isRunning = false;
    QString mode; // "shown", "auto", "hidden", "disabled"
};

struct TrayState {
    bool compactIcons = true;
    int iconSpacing = 1;
    bool showGameModeWidget = true;
    bool showM900Widget = true;
    bool showDesktopWidget = true;
    QList<TrayItemEntry> appItems;
    QList<TrayItemEntry> systemItems;
};

class ConfigBackend : public QObject {
    Q_OBJECT
public:
    explicit ConfigBackend(QObject *parent = nullptr);

    QString themesDir() const;
    QString legacyThemesDir() const;
    QString configFilePath() const;
    QString guideFilePath() const;
    QString activeThemeId() const;
    QList<ThemePack> discoverThemes() const;
    static bool parseThemeJson(const QByteArray &jsonBytes, const QString &folder, const QString &dirName, ThemePack *outPack);
    static QHash<QString, QHash<QString, QString>> parseIniFile(const QString &file);
    static QString escapeJsLiteral(const QString &s);
    static QByteArray buildFlatFrameSvg(int r, const QString &fillColor, double fillOp,
                                        const QString &borderColor, double borderOp, double sheenOp,
                                        int shadowSize, double shadowAlpha,
                                        int marginV, int marginH);
    bool applyThemePack(const ThemePack &pack, SystemSettings *outSettings = nullptr);
    bool saveCurrentAsTheme(const QString &displayName, const SystemSettings &s, const QColor &accent, QString *outId = nullptr);

    SystemSettings loadAll() const;
    LiveHardwareState queryHardwareState() const;
    QColor currentAccentColor() const;
    QColor currentSurfaceColor() const;

    bool applyBordersAndCorners(const SystemSettings &s);
    bool applyBlur(int strength, int noise);
    bool applyPanelTheme(const SystemSettings &s, bool restartPlasma);
    bool applyTransparency(const SystemSettings &s);
    bool applyTilingAndAnimations(const SystemSettings &s);
    bool applyGameModeConfig(const SystemSettings &s);

    bool setGameModeManual(bool enable);
    bool restartM900Daemon();
    bool restoreLiquidGlassBackup();
    void launchTestApp(const QString &app);

    // Bottom-right system tray & right-panel widgets
    TrayState loadTrayState() const;
    bool setTrayAppearance(bool compactIcons, int iconSpacing);
    bool setTrayItemMode(const QString &id, bool isApp, const QString &mode);
    bool hideAllTrayApps(const QStringList &appIds);
    bool setRightPanelWidgetVisible(const QString &pluginId, bool visible);

private:
    QString home() const;
    QString readConfigFilePath() const;
    QString readIniKey(const QString &file, const QString &group, const QString &key, const QString &def = {}) const;
    bool writeKConfig(const QString &file, const QString &group, const QString &key, const QString &val) const;
    void kwinReconfigure() const;
    void kwinReconfigureEffect(const QString &effect) const;
    void kwinSetEffectLoaded(const QString &effect, bool loaded) const;
    void setPlasmaWallpaper(const QString &imagePath) const;
    bool writeGzipFile(const QString &path, const QByteArray &data) const;
    QByteArray buildFlatTasksSvg(int r, const QString &accentHex) const;
};
