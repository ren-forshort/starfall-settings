#include "ConfigBackend.h"

#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTextStream>
#include <QUrl>

#include <algorithm>
#include <zlib.h>

ConfigBackend::ConfigBackend(QObject *parent) : QObject(parent) {}

QString ConfigBackend::home() const {
    return QDir::homePath();
}

QString ConfigBackend::themesDir() const {
    return home() + QStringLiteral("/.local/share/starfall-themes");
}

QString ConfigBackend::legacyThemesDir() const {
    return home() + QStringLiteral("/.local/share/caelestia-themes");
}

QString ConfigBackend::configFilePath() const {
    return home() + QStringLiteral("/.config/starfall-settings.ini");
}

QString ConfigBackend::readConfigFilePath() const {
    const QString primary = configFilePath();
    if (QFile::exists(primary)) return primary;
    const QString legacy = home() + QStringLiteral("/.config/caelestia-control.ini");
    if (QFile::exists(legacy)) return legacy;
    return primary;
}

QString ConfigBackend::guideFilePath() const {
    const QStringList candidates = {
        themesDir() + QStringLiteral("/THEME_AUTHORING_GUIDE.md"),
        home() + QStringLiteral("/.local/share/starfall-settings/THEME_AUTHORING_GUIDE.md"),
        QStringLiteral("/usr/local/share/starfall-settings/THEME_AUTHORING_GUIDE.md"),
        QStringLiteral("/usr/share/starfall-settings/THEME_AUTHORING_GUIDE.md"),
        legacyThemesDir() + QStringLiteral("/THEME_AUTHORING_GUIDE.md"),
    };
    for (const QString &path : candidates) {
        if (QFile::exists(path)) return path;
    }
    return candidates.first();
}

QString ConfigBackend::activeThemeId() const {
    return readIniKey(readConfigFilePath(),
                      QStringLiteral("Theme"), QStringLiteral("ActiveId"), QStringLiteral("starfall-midnight"));
}

QHash<QString, QHash<QString, QString>> ConfigBackend::parseIniFile(const QString &file) {
    QHash<QString, QHash<QString, QString>> sections;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return sections;
    }
    QTextStream in(&f);
    QString currentGroup;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';')) {
            continue;
        }
        if (line.startsWith('[') && line.endsWith(']')) {
            currentGroup = line.mid(1, line.size() - 2);
            continue;
        }
        const int eq = line.indexOf('=');
        if (eq > 0) {
            const QString key = line.left(eq).trimmed();
            if (!key.isEmpty()) {
                sections[currentGroup].insert(key, line.mid(eq + 1).trimmed());
            }
        }
    }
    return sections;
}

QString ConfigBackend::escapeJsLiteral(const QString &s) {
    QString out;
    out.reserve(s.size() + 8);
    for (const QChar ch : s) {
        if (ch == QLatin1Char('\\')) out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('\'')) out += QStringLiteral("\\'");
        else if (ch == QLatin1Char('"')) out += QStringLiteral("\\\"");
        else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) continue;
        else out += ch;
    }
    return out;
}

QString ConfigBackend::readIniKey(const QString &file, const QString &group,
                                  const QString &key, const QString &def) const {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return def;
    }
    QTextStream in(&f);
    QString currentGroup;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';')) {
            continue;
        }
        if (line.startsWith('[') && line.endsWith(']')) {
            currentGroup = line.mid(1, line.size() - 2);
            continue;
        }
        if (currentGroup == group) {
            const int eq = line.indexOf('=');
            if (eq > 0 && line.left(eq).trimmed() == key) {
                return line.mid(eq + 1).trimmed();
            }
        }
    }
    return def;
}

bool ConfigBackend::writeKConfig(const QString &file, const QString &group,
                                 const QString &key, const QString &val) const {
    QStringList args = {QStringLiteral("--file"), file,
                        QStringLiteral("--group"), group,
                        QStringLiteral("--key"), key, val};
    return QProcess::execute(QStringLiteral("kwriteconfig6"), args) == 0;
}

void ConfigBackend::kwinReconfigure() const {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/KWin"),
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("reconfigure"));
    QDBusConnection::sessionBus().asyncCall(msg);
}

void ConfigBackend::kwinReconfigureEffect(const QString &effect) const {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("reconfigureEffect"));
    msg << effect;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void ConfigBackend::kwinSetEffectLoaded(const QString &effect, bool loaded) const {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        loaded ? QStringLiteral("loadEffect") : QStringLiteral("unloadEffect"));
    msg << effect;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void ConfigBackend::setPlasmaWallpaper(const QString &imagePath) const {
    if (imagePath.isEmpty() || !QFile::exists(imagePath)) return;
    const QString uri = escapeJsLiteral(QUrl::fromLocalFile(imagePath).toString());
    const QString script = QStringLiteral(
        "var allDesktops = desktops();"
        "for (var i = 0; i < allDesktops.length; i++) {"
        "  var d = allDesktops[i];"
        "  d.wallpaperPlugin = 'org.kde.image';"
        "  d.currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General'];"
        "  d.writeConfig('Image', '%1');"
        "}").arg(uri);
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/PlasmaShell"),
        QStringLiteral("org.kde.PlasmaShell"),
        QStringLiteral("evaluateScript"));
    msg << script;
    QDBusConnection::sessionBus().asyncCall(msg);
}

QColor ConfigBackend::currentAccentColor() const {
    const QString kdeglobals = home() + QStringLiteral("/.config/kdeglobals");
    QString raw = readIniKey(kdeglobals, QStringLiteral("General"), QStringLiteral("AccentColor"));
    if (raw.isEmpty()) {
        raw = readIniKey(kdeglobals, QStringLiteral("Colors:Selection"), QStringLiteral("BackgroundNormal"));
    }
    const QStringList parts = raw.split(',');
    if (parts.size() >= 3) {
        QColor c(parts[0].toInt(), parts[1].toInt(), parts[2].toInt());
        if (c.isValid()) {
            if (c.lightness() < 95) {
                c = c.lighter(140);
            }
            return c;
        }
    }
    return QColor(143, 168, 255);
}

QColor ConfigBackend::currentSurfaceColor() const {
    const QString hex = readIniKey(readConfigFilePath(),
                                   QStringLiteral("Panel"), QStringLiteral("SurfaceHex"), QStringLiteral("#0f121b"));
    QColor c(hex);
    return c.isValid() ? c : QColor(15, 18, 27);
}

static QColor parseColorObj(const QJsonObject &obj, const char *key, const QColor &def) {
    const QString s = obj.value(QLatin1String(key)).toString();
    if (!s.isEmpty()) {
        QColor c(s);
        if (c.isValid()) return c;
    }
    return def;
}

bool ConfigBackend::parseThemeJson(const QByteArray &jsonBytes, const QString &folder,
                                   const QString &dirName, ThemePack *outPack) {
    if (!outPack) return false;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    const QJsonObject o = doc.object();
    ThemePack p;
    p.folderPath = folder;
    p.id = o.value(QStringLiteral("id")).toString(dirName);
    p.name = o.value(QStringLiteral("name")).toString(p.id);
    p.description = o.value(QStringLiteral("description")).toString();
    p.author = o.value(QStringLiteral("author")).toString(QStringLiteral("Custom"));

    const QString prevRel = o.value(QStringLiteral("preview")).toString(QStringLiteral("preview.png"));
    p.previewPath = QFileInfo(prevRel).isAbsolute() ? prevRel : (folder + QLatin1Char('/') + prevRel);

    const QString wp = o.value(QStringLiteral("wallpaper")).toString();
    if (!wp.isEmpty()) {
        p.wallpaperPath = QFileInfo(wp).isAbsolute() ? wp : (folder + QLatin1Char('/') + wp);
    }

    const QJsonObject pal = o.value(QStringLiteral("palette")).toObject();
    p.surface = parseColorObj(pal, "surface", p.surface);
    p.surfaceAlt = parseColorObj(pal, "surface_alt", p.surface.lighter(120));
    p.text = parseColorObj(pal, "text", p.text);
    p.accent = parseColorObj(pal, "accent", p.accent);
    p.adaptAccentFromWallpaper = pal.value(QStringLiteral("adapt_accent_from_wallpaper")).toBool(false);

    const QJsonObject pan = o.value(QStringLiteral("panel")).toObject();
    p.panelOpacity = qBound(15, pan.value(QStringLiteral("opacity")).toInt(46), 95);
    p.panelRadius = qBound(2, pan.value(QStringLiteral("radius")).toInt(6), 18);
    p.panelBorderColor = parseColorObj(pan, "border_color", QColor(255, 255, 255));
    p.panelBorderOpacity = qBound(0, pan.value(QStringLiteral("border_opacity")).toInt(8), 40);
    p.panelSheenOpacity = qBound(0, pan.value(QStringLiteral("sheen_opacity")).toInt(0), 20);
    p.popupOpacity = qBound(30, pan.value(QStringLiteral("popup_opacity")).toInt(70), 98);
    p.popupRadius = qBound(2, pan.value(QStringLiteral("popup_radius")).toInt(9), 18);
    p.blurStrength = qBound(1, pan.value(QStringLiteral("blur_strength")).toInt(5), 15);
    p.blurNoise = qBound(0, pan.value(QStringLiteral("blur_noise")).toInt(0), 5);

    const QJsonObject bor = o.value(QStringLiteral("borders")).toObject();
    p.bordersEnabled = bor.value(QStringLiteral("enabled")).toBool(true);
    p.windowRadius = qBound(0, bor.value(QStringLiteral("window_radius")).toInt(8), 24);
    p.borderThickness = qBound(0.0, bor.value(QStringLiteral("thickness")).toDouble(1.75), 4.0);
    p.borderAlpha = qBound(0, bor.value(QStringLiteral("alpha")).toInt(225), 255);
    p.borderColorMode = bor.value(QStringLiteral("color_mode")).toString(
        p.adaptAccentFromWallpaper ? QStringLiteral("wallpaper") : QStringLiteral("accent"));
    p.borderCustomColor = parseColorObj(bor, "custom_color", p.accent);
    p.rimThickness = qBound(0.0, bor.value(QStringLiteral("rim_thickness")).toDouble(0.75), 3.0);
    p.rimAlpha = qBound(0, bor.value(QStringLiteral("rim_alpha")).toInt(55), 140);
    p.glowSize = qBound(0, bor.value(QStringLiteral("glow_size")).toInt(20), 40);
    p.glowAlpha = qBound(0, bor.value(QStringLiteral("glow_alpha")).toInt(55), 150);

    const QJsonObject apps = o.value(QStringLiteral("apps")).toObject();
    p.konsoleOpacity = qBound(20, apps.value(QStringLiteral("konsole_opacity")).toInt(50), 100);
    p.konsoleBlur = apps.value(QStringLiteral("konsole_blur")).toBool(true);
    p.konsoleBg = parseColorObj(apps, "konsole_bg", p.surface);
    p.dolphinTransparency = qBound(0, apps.value(QStringLiteral("dolphin_transparency")).toInt(66), 85);
    p.dolphinMenuTransparency = qBound(0, apps.value(QStringLiteral("dolphin_menu_transparency")).toInt(22), 60);
    p.dolphinTransparentView = apps.value(QStringLiteral("dolphin_transparent_view")).toBool(true);
    p.kvantumBlur = apps.value(QStringLiteral("kvantum_blur")).toBool(true);
    p.dolphinBg = parseColorObj(apps, "dolphin_bg", p.surface);
    p.dolphinAccent = parseColorObj(apps, "dolphin_accent", p.accent);

    if (o.contains(QStringLiteral("gaps")) && o.value(QStringLiteral("gaps")).isObject()) {
        const QJsonObject g = o.value(QStringLiteral("gaps")).toObject();
        p.hasGaps = true;
        p.gapBetween = qBound(0, g.value(QStringLiteral("between")).toInt(10), 32);
        p.gapOuter = qBound(0, g.value(QStringLiteral("outer")).toInt(10), 32);
        p.gapBottom = qBound(0, g.value(QStringLiteral("bottom")).toInt(20), 48);
    }

    *outPack = p;
    return true;
}

QList<ThemePack> ConfigBackend::discoverThemes() const {
    QList<ThemePack> list;
    QSet<QString> seenIds;

    const QStringList roots = {
        themesDir(),
        legacyThemesDir(),
    };

    for (const QString &rootPath : roots) {
        QDir root(rootPath);
        if (!root.exists()) continue;

        const QStringList subdirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &dirName : subdirs) {
            const QString folder = root.filePath(dirName);
            const QString jsonPath = folder + QStringLiteral("/theme.json");
            QFile f(jsonPath);
            if (!f.open(QIODevice::ReadOnly)) continue;

            ThemePack p;
            if (!parseThemeJson(f.readAll(), folder, dirName, &p)) continue;
            if (seenIds.contains(p.id)) continue;
            seenIds.insert(p.id);
            list.append(p);
        }
    }

    std::sort(list.begin(), list.end(), [](const ThemePack &a, const ThemePack &b) {
        if (a.id == QStringLiteral("starfall-midnight")) return true;
        if (b.id == QStringLiteral("starfall-midnight")) return false;
        if (a.id == QStringLiteral("flatmist")) return true;
        if (b.id == QStringLiteral("flatmist")) return false;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return list;
}

static bool patchKeyInFile(const QString &path, const QString &key, const QString &value) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QString content = QString::fromUtf8(f.readAll());
    f.close();

    QRegularExpression rx(QStringLiteral("^%1=.*$").arg(QRegularExpression::escape(key)),
                          QRegularExpression::MultilineOption);
    if (rx.match(content).hasMatch()) {
        content.replace(rx, QStringLiteral("%1=%2").arg(key, value));
    } else {
        content.append(QStringLiteral("\n%1=%2\n").arg(key, value));
    }

    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) return false;
    f.write(content.toUtf8());
    return true;
}

static bool patchIniSectionKey(const QString &path, const QString &section, const QString &key, const QString &value) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
    f.close();

    QString curSec;
    bool updated = false;
    for (QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('[') && trimmed.endsWith(']')) {
            curSec = trimmed.mid(1, trimmed.size() - 2);
            continue;
        }
        if (curSec == section && trimmed.startsWith(key + QLatin1Char('='))) {
            line = key + QLatin1Char('=') + value;
            updated = true;
            break;
        }
    }
    if (!updated) return false;

    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) return false;
    f.write(lines.join('\n').toUtf8());
    return true;
}

bool ConfigBackend::applyThemePack(const ThemePack &pack, SystemSettings *outSettings) {
    SystemSettings s = loadAll();

    // Update settings struct from ThemePack
    s.roundCornersEnabled = pack.bordersEnabled;
    s.cornerRadius = pack.windowRadius;
    s.outlineThickness = pack.borderThickness;
    s.outlineAlpha = pack.borderAlpha;
    s.rimThickness = pack.rimThickness;
    s.rimAlpha = pack.rimAlpha;
    s.glowSize = pack.glowSize;
    s.glowAlpha = pack.glowAlpha;
    s.adaptBorderToWallpaper = (pack.borderColorMode == QStringLiteral("wallpaper"));
    s.customBorderColor = (pack.borderColorMode == QStringLiteral("accent")) ? pack.accent : pack.borderCustomColor;

    s.panelSurfaceHex = pack.surface.name();
    s.panelBorderHex = pack.panelBorderColor.name();
    s.panelOpacityPct = pack.panelOpacity;
    s.panelRadius = pack.panelRadius;
    s.panelBorderOpacityPct = pack.panelBorderOpacity;
    s.panelSheenOpacityPct = pack.panelSheenOpacity;
    s.popupOpacityPct = pack.popupOpacity;
    s.popupRadius = pack.popupRadius;
    s.blurStrength = pack.blurStrength;
    s.blurNoise = pack.blurNoise;

    s.konsoleOpacityPct = pack.konsoleOpacity;
    s.konsoleBlur = pack.konsoleBlur;
    s.konsoleBgHex = pack.konsoleBg.name();
    s.dolphinTransparencyPct = pack.dolphinTransparency;
    s.dolphinMenuTransparencyPct = pack.dolphinMenuTransparency;
    s.dolphinTransparentView = pack.dolphinTransparentView;
    s.kvantumBlur = pack.kvantumBlur;
    s.dolphinBgHex = pack.dolphinBg.name();
    s.dolphinAccentHex = pack.dolphinAccent.name();

    if (pack.hasGaps) {
        s.gapBetween = pack.gapBetween;
        s.gapOuter = pack.gapOuter;
        s.gapBottom = pack.gapBottom;
    }

    // 1. Apply KDE accent color (either wallpaper-adaptive or explicit hex)
    if (pack.adaptAccentFromWallpaper) {
        writeKConfig(QStringLiteral("kdeglobals"), QStringLiteral("General"),
                     QStringLiteral("accentColorFromWallpaper"), QStringLiteral("true"));
    } else {
        writeKConfig(QStringLiteral("kdeglobals"), QStringLiteral("General"),
                     QStringLiteral("accentColorFromWallpaper"), QStringLiteral("false"));
        QProcess::execute(QStringLiteral("plasma-apply-colorscheme"),
                          {QStringLiteral("--accent-color"), pack.accent.name(), QStringLiteral("LiquidGlassMist")});
    }

    // 2. Apply Borders & Corners live
    applyBordersAndCorners(s);

    // 3. Apply Konsole & Dolphin Kvantum colors + translucency
    applyTransparency(s);

    // 4. Optional gaps
    if (pack.hasGaps) {
        applyTilingAndAnimations(s);
    }

    // 5. Save active theme ID + panel metadata
    const QString meta = configFilePath();
    QSettings ms(meta, QSettings::IniFormat);
    ms.beginGroup(QStringLiteral("Theme"));
    ms.setValue(QStringLiteral("ActiveId"), pack.id);
    ms.endGroup();
    ms.sync();

    // 6. Optional bundled wallpaper
    if (!pack.wallpaperPath.isEmpty() && QFile::exists(pack.wallpaperPath)) {
        setPlasmaWallpaper(pack.wallpaperPath);
    }

    // 7. Regenerate Panel SVGs + Blur + Reload Plasma panels
    applyPanelTheme(s, true);

    if (outSettings) {
        *outSettings = s;
    }
    return true;
}

bool ConfigBackend::saveCurrentAsTheme(const QString &displayName, const SystemSettings &s,
                                       const QColor &accent, QString *outId) {
    QString slug = displayName.toLower().trimmed();
    slug.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("-"));
    slug.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (slug.isEmpty()) slug = QStringLiteral("custom-theme");

    const QString folder = themesDir() + QLatin1Char('/') + slug;
    QDir().mkpath(folder);

    const QColor surf(s.panelSurfaceHex);
    const QColor borderCol = s.adaptBorderToWallpaper ? accent : s.customBorderColor;

    QJsonObject root;
    root[QStringLiteral("id")] = slug;
    root[QStringLiteral("name")] = displayName.trimmed();
    root[QStringLiteral("description")] = QStringLiteral("Saved custom snapshot from StarFall Settings.");
    root[QStringLiteral("author")] = qEnvironmentVariable("USER", QStringLiteral("Custom"));
    root[QStringLiteral("preview")] = QStringLiteral("preview.png");

    QJsonObject pal;
    pal[QStringLiteral("surface")] = surf.name();
    pal[QStringLiteral("surface_alt")] = surf.lighter(122).name();
    pal[QStringLiteral("text")] = QStringLiteral("#ebeef2");
    pal[QStringLiteral("accent")] = accent.name();
    pal[QStringLiteral("adapt_accent_from_wallpaper")] = s.adaptBorderToWallpaper;
    root[QStringLiteral("palette")] = pal;

    QJsonObject pan;
    pan[QStringLiteral("opacity")] = s.panelOpacityPct;
    pan[QStringLiteral("radius")] = s.panelRadius;
    pan[QStringLiteral("border_color")] = s.panelBorderHex;
    pan[QStringLiteral("border_opacity")] = s.panelBorderOpacityPct;
    pan[QStringLiteral("sheen_opacity")] = s.panelSheenOpacityPct;
    pan[QStringLiteral("popup_opacity")] = s.popupOpacityPct;
    pan[QStringLiteral("popup_radius")] = s.popupRadius;
    pan[QStringLiteral("blur_strength")] = s.blurStrength;
    pan[QStringLiteral("blur_noise")] = s.blurNoise;
    root[QStringLiteral("panel")] = pan;

    QJsonObject bor;
    bor[QStringLiteral("enabled")] = s.roundCornersEnabled;
    bor[QStringLiteral("window_radius")] = s.cornerRadius;
    bor[QStringLiteral("thickness")] = s.outlineThickness;
    bor[QStringLiteral("alpha")] = s.outlineAlpha;
    bor[QStringLiteral("color_mode")] = s.adaptBorderToWallpaper ? QStringLiteral("wallpaper") : QStringLiteral("custom");
    bor[QStringLiteral("custom_color")] = s.customBorderColor.name();
    bor[QStringLiteral("rim_thickness")] = s.rimThickness;
    bor[QStringLiteral("rim_alpha")] = s.rimAlpha;
    bor[QStringLiteral("glow_size")] = s.glowSize;
    bor[QStringLiteral("glow_alpha")] = s.glowAlpha;
    root[QStringLiteral("borders")] = bor;

    QJsonObject apps;
    apps[QStringLiteral("konsole_opacity")] = s.konsoleOpacityPct;
    apps[QStringLiteral("konsole_blur")] = s.konsoleBlur;
    apps[QStringLiteral("konsole_bg")] = s.konsoleBgHex;
    apps[QStringLiteral("dolphin_transparency")] = s.dolphinTransparencyPct;
    apps[QStringLiteral("dolphin_menu_transparency")] = s.dolphinMenuTransparencyPct;
    apps[QStringLiteral("dolphin_transparent_view")] = s.dolphinTransparentView;
    apps[QStringLiteral("kvantum_blur")] = s.kvantumBlur;
    apps[QStringLiteral("dolphin_bg")] = s.dolphinBgHex;
    apps[QStringLiteral("dolphin_accent")] = s.dolphinAccentHex;
    root[QStringLiteral("apps")] = apps;

    QFile jf(folder + QStringLiteral("/theme.json"));
    if (!jf.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    jf.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    jf.close();

    // Render clean 640x360 preview.png natively with QPainter
    QImage img(640, 360, QImage::Format_ARGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient bg(0, 0, 0, 360);
    bg.setColorAt(0.0, surf.lighter(165));
    bg.setColorAt(1.0, surf.darker(125));
    p.fillRect(img.rect(), bg);

    QRadialGradient orb(420, 90, 220);
    QColor orbC = accent;
    orbC.setAlpha(75);
    orb.setColorAt(0.0, orbC);
    orb.setColorAt(1.0, Qt::transparent);
    p.fillRect(img.rect(), orb);

    const int wr = qBound(4, s.cornerRadius, 18);
    const int pr = qBound(4, s.panelRadius, 16);

    // Active left window
    QColor winFill = surf.lighter(112);
    winFill.setAlpha(230);
    QColor bPen = borderCol;
    bPen.setAlpha(qBound(80, s.outlineAlpha, 245));
    p.setPen(QPen(bPen, qMax(1.5, s.outlineThickness)));
    p.setBrush(winFill);
    p.drawRoundedRect(QRectF(34, 28, 326, 246), wr, wr);

    // Mini inner lines
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 65));
    p.drawRoundedRect(QRectF(46, 44, 72, 216), 5, 5);
    QColor aFill = accent;
    aFill.setAlpha(185);
    p.setBrush(aFill);
    p.drawRoundedRect(QRectF(54, 58, 56, 15), 4, 4);
    for (int i = 0; i < 3; ++i) {
        p.setBrush(QColor(255, 255, 255, 16));
        p.drawRoundedRect(QRectF(132, 78 + i * 56, 212, 42), 6, 6);
        p.setBrush(aFill);
        p.drawRoundedRect(QRectF(144, 96 + i * 56, 85 + i * 22, 6), 3, 3);
    }

    // Translucent right Konsole + Dolphin
    QColor kFill(s.konsoleBgHex);
    kFill.setAlpha(qBound(70, int(255 * s.konsoleOpacityPct / 100.0), 235));
    p.setPen(QPen(QColor(255, 255, 255, 34), 1));
    p.setBrush(kFill);
    p.drawRoundedRect(QRectF(376, 28, 230, 124), wr, wr);

    QColor dFill(s.dolphinBgHex);
    dFill.setAlpha(qBound(65, int(255 * (100 - s.dolphinTransparencyPct) / 100.0) + 40, 230));
    p.setBrush(dFill);
    p.drawRoundedRect(QRectF(376, 166, 230, 108), wr, wr);

    // Floating bottom panel
    QColor panFill = surf;
    panFill.setAlpha(qBound(55, int(255 * s.panelOpacityPct / 100.0), 240));
    QColor panBorder(s.panelBorderHex);
    panBorder.setAlpha(qBound(24, int(255 * s.panelBorderOpacityPct / 100.0), 180));
    p.setPen(QPen(panBorder, 1));
    p.setBrush(panFill);
    p.drawRoundedRect(QRectF(24, 304, 592, 40), pr, pr);

    p.setPen(Qt::NoPen);
    p.setBrush(aFill);
    p.drawRoundedRect(QRectF(52, 319, 26, 10), 5, 5);
    p.setBrush(QColor(43, 228, 167, 85));
    p.drawRoundedRect(QRectF(466, 313, 54, 22), 11, 11);
    p.setBrush(QColor(255, 255, 255, 25));
    p.drawRoundedRect(QRectF(528, 313, 58, 22), 11, 11);

    p.end();
    img.save(folder + QStringLiteral("/preview.png"), "PNG");

    if (outId) *outId = slug;
    return true;
}

SystemSettings ConfigBackend::loadAll() const {
    SystemSettings s;
    const auto kwin = parseIniFile(home() + QStringLiteral("/.config/kwinrc"));
    const auto globals = parseIniFile(home() + QStringLiteral("/.config/kdeglobals"));
    const auto konsole = parseIniFile(home() + QStringLiteral("/.local/share/konsole/FlatMist.colorscheme"));
    const auto kvantum = parseIniFile(home() + QStringLiteral("/.config/Kvantum/FlatMist/FlatMist.kvconfig"));
    const auto gamemode = parseIniFile(home() + QStringLiteral("/.config/gamemode.ini"));
    const auto panelMeta = parseIniFile(readConfigFilePath());

    auto getKey = [](const QHash<QString, QHash<QString, QString>> &ini,
                     const QString &group, const QString &key, const QString &def = {}) -> QString {
        const auto git = ini.constFind(group);
        if (git == ini.constEnd()) return def;
        const auto kit = git.value().constFind(key);
        return (kit != git.value().constEnd()) ? kit.value() : def;
    };

    auto toBool = [](const QString &v, bool def) {
        if (v.isEmpty()) return def;
        return v.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0 || v == QStringLiteral("1");
    };

    // Borders & Corners
    s.roundCornersEnabled = toBool(getKey(kwin, QStringLiteral("Plugins"), QStringLiteral("kwin4_effect_shapecornersEnabled")), true);
    s.cornerRadius = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("Size"), QStringLiteral("8")).toInt();
    s.outlineThickness = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("OutlineThickness"), QStringLiteral("1.75")).toDouble();
    s.outlineAlpha = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("ActiveOutlineAlpha"), QStringLiteral("225")).toInt();
    s.rimThickness = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("OuterOutlineThickness"), QStringLiteral("0.75")).toDouble();
    s.rimAlpha = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("ActiveOuterOutlineAlpha"), QStringLiteral("55")).toInt();
    s.glowSize = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("ShadowSize"), QStringLiteral("20")).toInt();
    s.glowAlpha = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("ActiveShadowAlpha"), QStringLiteral("55")).toInt();
    s.adaptBorderToWallpaper = toBool(getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("ActiveOutlineUsePalette")), true);

    const QString colRaw = getKey(kwin, QStringLiteral("Round-Corners"), QStringLiteral("OutlineColor"), QStringLiteral("255,255,255"));
    const QStringList cp = colRaw.split(',');
    if (cp.size() >= 3) {
        s.customBorderColor = QColor(cp[0].toInt(), cp[1].toInt(), cp[2].toInt());
    }

    // Panel & Blur
    s.panelSurfaceHex = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("SurfaceHex"), QStringLiteral("#0f121b"));
    s.panelBorderHex = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("BorderHex"), QStringLiteral("#c6d8ff"));
    s.panelOpacityPct = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("OpacityPct"), QStringLiteral("46")).toInt();
    s.panelRadius = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("Radius"), QStringLiteral("6")).toInt();
    s.panelBorderOpacityPct = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("BorderOpacityPct"), QStringLiteral("8")).toInt();
    s.panelSheenOpacityPct = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("SheenOpacityPct"), QStringLiteral("0")).toInt();
    s.popupOpacityPct = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("PopupOpacityPct"), QStringLiteral("70")).toInt();
    s.popupRadius = getKey(panelMeta, QStringLiteral("Panel"), QStringLiteral("PopupRadius"), QStringLiteral("9")).toInt();
    s.blurStrength = getKey(kwin, QStringLiteral("Effect-blur"), QStringLiteral("BlurStrength"), QStringLiteral("5")).toInt();
    s.blurNoise = getKey(kwin, QStringLiteral("Effect-blur"), QStringLiteral("NoiseStrength"), QStringLiteral("0")).toInt();

    // Transparency
    s.konsoleOpacityPct = qRound(getKey(konsole, QStringLiteral("General"), QStringLiteral("Opacity"), QStringLiteral("0.50")).toDouble() * 100.0);
    s.konsoleBlur = toBool(getKey(konsole, QStringLiteral("General"), QStringLiteral("Blur")), true);
    const QString kBgRaw = getKey(konsole, QStringLiteral("Background"), QStringLiteral("Color"), QStringLiteral("15,18,27"));
    const QStringList kp = kBgRaw.split(',');
    if (kp.size() >= 3) {
        s.konsoleBgHex = QColor(kp[0].toInt(), kp[1].toInt(), kp[2].toInt()).name();
    }
    s.dolphinTransparencyPct = getKey(kvantum, QStringLiteral("%General"), QStringLiteral("reduce_window_opacity"), QStringLiteral("66")).toInt();
    s.dolphinMenuTransparencyPct = getKey(kvantum, QStringLiteral("%General"), QStringLiteral("reduce_menu_opacity"), QStringLiteral("22")).toInt();
    s.dolphinTransparentView = toBool(getKey(kvantum, QStringLiteral("Hacks"), QStringLiteral("transparent_dolphin_view")), true);
    s.kvantumBlur = toBool(getKey(kvantum, QStringLiteral("%General"), QStringLiteral("blurring")), true);
    s.dolphinBgHex = getKey(kvantum, QStringLiteral("GeneralColors"), QStringLiteral("window.color"), QStringLiteral("#0f121b"));
    s.dolphinAccentHex = getKey(kvantum, QStringLiteral("GeneralColors"), QStringLiteral("highlight.color"), QStringLiteral("#8fa8ff"));

    // Tiling & Animations
    const QString krohn = QStringLiteral("Script-krohnkite-caelestia-v3");
    s.gapBetween = getKey(kwin, krohn, QStringLiteral("screenGapBetween"), QStringLiteral("10")).toInt();
    s.gapOuter = getKey(kwin, krohn, QStringLiteral("screenGapTop"), QStringLiteral("10")).toInt();
    s.gapBottom = getKey(kwin, krohn, QStringLiteral("screenGapBottom"), QStringLiteral("20")).toInt();
    s.dragPreview = toBool(getKey(kwin, krohn, QStringLiteral("dragPreview")), true);
    s.noTileBorder = toBool(getKey(kwin, krohn, QStringLiteral("noTileBorder")), true);
    s.movePointerOnFocus = toBool(getKey(kwin, krohn, QStringLiteral("movePointerOnFocus")), true);
    s.followMovedWindow = toBool(getKey(kwin, QStringLiteral("Plugins"), QStringLiteral("follow-moved-windowEnabled")), true);
    s.metaXZDragResize = toBool(getKey(kwin, QStringLiteral("Plugins"), QStringLiteral("meta-xz-drag-resize-v3Enabled")), true);
    s.altTabAllWorkspaces = getKey(kwin, QStringLiteral("TabBox"), QStringLiteral("DesktopMode"), QStringLiteral("0")).toInt() == 0;
    s.altTabAllMonitors = getKey(kwin, QStringLiteral("TabBox"), QStringLiteral("MultiScreenMode"), QStringLiteral("0")).toInt() == 0;

    s.animSpeedFactor = getKey(globals, QStringLiteral("KDE"), QStringLiteral("AnimationDurationFactor"), QStringLiteral("1.2")).toDouble();
    s.hyprTileDuration = getKey(kwin, QStringLiteral("Effect-kwin4_effect_hyprtile"), QStringLiteral("Duration"), QStringLiteral("480")).toInt();
    s.popinInDuration = getKey(kwin, QStringLiteral("Effect-kwin4_effect_caelestia_popin"), QStringLiteral("InDuration"), QStringLiteral("440")).toInt();
    s.popinContractDuration = getKey(kwin, QStringLiteral("Effect-kwin4_effect_caelestia_popin"), QStringLiteral("ContractDuration"), QStringLiteral("480")).toInt();
    s.popinOutDuration = getKey(kwin, QStringLiteral("Effect-kwin4_effect_caelestia_popin"), QStringLiteral("OutDuration"), QStringLiteral("300")).toInt();

    // GameMode
    s.desiredGov = getKey(gamemode, QStringLiteral("general"), QStringLiteral("desiredgov"), QStringLiteral("performance"));
    s.renice = getKey(gamemode, QStringLiteral("general"), QStringLiteral("renice"), QStringLiteral("10")).toInt();
    s.inhibitScreensaver = toBool(getKey(gamemode, QStringLiteral("general"), QStringLiteral("inhibit_screensaver")), true);
    s.softRealtime = getKey(gamemode, QStringLiteral("general"), QStringLiteral("softrealtime"), QStringLiteral("auto")) == QStringLiteral("auto");

    return s;
}

LiveHardwareState ConfigBackend::queryHardwareState() const {
    LiveHardwareState st;
    auto bus = QDBusConnection::sessionBus();

    {
        QDBusInterface iface(QStringLiteral("com.feralinteractive.GameMode"),
                             QStringLiteral("/com/feralinteractive/GameMode"),
                             QStringLiteral("org.freedesktop.DBus.Properties"), bus);
        QDBusReply<QDBusVariant> rep = iface.call(QStringLiteral("Get"),
                                                  QStringLiteral("com.feralinteractive.GameMode"),
                                                  QStringLiteral("ClientCount"));
        if (rep.isValid()) st.gameModeClients = rep.value().variant().toInt();
    }

    {
        QDBusInterface mgr(QStringLiteral("org.freedesktop.systemd1"),
                           QStringLiteral("/org/freedesktop/systemd1"),
                           QStringLiteral("org.freedesktop.systemd1.Manager"), bus);
        mgr.call(QStringLiteral("LoadUnit"), QStringLiteral("gamemode-manual.service"));

        QDBusInterface unit(QStringLiteral("org.freedesktop.systemd1"),
                            QStringLiteral("/org/freedesktop/systemd1/unit/gamemode_2dmanual_2eservice"),
                            QStringLiteral("org.freedesktop.DBus.Properties"), bus);
        QDBusReply<QDBusVariant> rep = unit.call(QStringLiteral("Get"),
                                                 QStringLiteral("org.freedesktop.systemd1.Unit"),
                                                 QStringLiteral("ActiveState"));
        if (rep.isValid()) {
            const QString stateStr = rep.value().variant().toString();
            st.gameModeManual = (stateStr == QStringLiteral("active") || stateStr == QStringLiteral("activating"));
        }
    }

    {
        QDBusInterface iface(QStringLiteral("org.caelestia.M900Battery"),
                             QStringLiteral("/org/caelestia/M900Battery"),
                             QStringLiteral("org.freedesktop.DBus.Properties"), bus);
        QDBusReply<QVariantMap> rep = iface.call(QStringLiteral("GetAll"),
                                                 QStringLiteral("org.caelestia.M900Battery"));
        if (rep.isValid()) {
            const QVariantMap m = rep.value();
            st.m900Connected = m.value(QStringLiteral("Connected")).toBool();
            st.m900Wired = m.value(QStringLiteral("Wired")).toBool();
            st.m900Sleeping = m.value(QStringLiteral("Sleeping")).toBool();
            st.m900Charging = m.value(QStringLiteral("Charging")).toBool();
            st.m900Percent = m.value(QStringLiteral("Percent"), -1).toInt();
        }
    }

    return st;
}

bool ConfigBackend::applyBordersAndCorners(const SystemSettings &s) {
    const QString kwinrc = QStringLiteral("kwinrc");
    const QString rc = QStringLiteral("Round-Corners");

    writeKConfig(kwinrc, QStringLiteral("Plugins"), QStringLiteral("kwin4_effect_shapecornersEnabled"),
                 s.roundCornersEnabled ? QStringLiteral("true") : QStringLiteral("false"));
    writeKConfig(kwinrc, rc, QStringLiteral("Size"), QString::number(s.cornerRadius));
    writeKConfig(kwinrc, rc, QStringLiteral("InactiveCornerRadius"), QString::number(s.cornerRadius));
    writeKConfig(kwinrc, rc, QStringLiteral("OutlineThickness"), QString::number(s.outlineThickness, 'f', 2));
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveOutlineAlpha"), QString::number(s.outlineAlpha));
    writeKConfig(kwinrc, rc, QStringLiteral("OuterOutlineThickness"), QString::number(s.rimThickness, 'f', 2));
    writeKConfig(kwinrc, rc, QStringLiteral("SecondOutlineThickness"), QString::number(s.rimThickness, 'f', 2));
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveOuterOutlineAlpha"), QString::number(s.rimAlpha));
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveSecondOutlineAlpha"), QString::number(qMax(0, s.rimAlpha - 5)));
    writeKConfig(kwinrc, rc, QStringLiteral("ShadowSize"), QString::number(s.glowSize));
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveShadowAlpha"), QString::number(s.glowAlpha));

    const QString usePal = s.adaptBorderToWallpaper ? QStringLiteral("true") : QStringLiteral("false");
    const QString useCust = s.adaptBorderToWallpaper ? QStringLiteral("false") : QStringLiteral("true");
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveOutlineUsePalette"), usePal);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveOutlineUseCustom"), useCust);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveOuterOutlineUsePalette"), usePal);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveOuterOutlineUseCustom"), useCust);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveSecondOutlineUsePalette"), usePal);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveSecondOutlineUseCustom"), useCust);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveShadowUsePalette"), usePal);
    writeKConfig(kwinrc, rc, QStringLiteral("ActiveShadowUseCustom"), useCust);

    const QString rgb = QStringLiteral("%1,%2,%3")
                            .arg(s.customBorderColor.red())
                            .arg(s.customBorderColor.green())
                            .arg(s.customBorderColor.blue());
    writeKConfig(kwinrc, rc, QStringLiteral("OutlineColor"), rgb);
    writeKConfig(kwinrc, rc, QStringLiteral("OuterOutlineColor"), rgb);
    writeKConfig(kwinrc, rc, QStringLiteral("SecondOutlineColor"), rgb);
    writeKConfig(kwinrc, rc, QStringLiteral("ShadowColor"), rgb);

    writeKConfig(QStringLiteral("kdeglobals"), QStringLiteral("General"),
                 QStringLiteral("accentColorFromWallpaper"), usePal);

    kwinSetEffectLoaded(QStringLiteral("kwin4_effect_shapecorners"), s.roundCornersEnabled);
    kwinReconfigure();
    if (s.roundCornersEnabled) {
        kwinReconfigureEffect(QStringLiteral("kwin4_effect_shapecorners"));
    }
    return true;
}

bool ConfigBackend::applyBlur(int strength, int noise) {
    writeKConfig(QStringLiteral("kwinrc"), QStringLiteral("Effect-blur"),
                 QStringLiteral("BlurStrength"), QString::number(strength));
    writeKConfig(QStringLiteral("kwinrc"), QStringLiteral("Effect-blur"),
                 QStringLiteral("NoiseStrength"), QString::number(noise));
    kwinReconfigure();
    kwinReconfigureEffect(QStringLiteral("blur"));
    return true;
}

bool ConfigBackend::writeGzipFile(const QString &path, const QByteArray &data) const {
    QDir().mkpath(QFileInfo(path).absolutePath());
    gzFile gz = gzopen(path.toLocal8Bit().constData(), "wb");
    if (!gz) return false;
    int written = gzwrite(gz, data.constData(), static_cast<unsigned int>(data.size()));
    gzclose(gz);
    return written == data.size();
}

QByteArray ConfigBackend::buildFlatFrameSvg(int r, const QString &fillColor, double fillOp,
                                            const QString &borderColor, double borderOp, double sheenOp,
                                            int shadowSize, double shadowAlpha,
                                            int marginV, int marginH) {
    const int rad = qMax(2, r);
    const int c = 32;
    const int x0 = 0, y0 = 20;
    const int shC = shadowSize + rad;
    const int sOffX = 120, sOffY = 20;
    const int mOffX = 260, mOffY = 20;
    const int ri = rad - 1;
    const double shR = double(qMax(1, shC));
    const double inRatio = rad / shR;
    const double midRatio = (rad + shadowSize * 0.5) / shR;
    const double inPlus = qMin(0.99, inRatio + 0.01);

    auto fmt = [](double v, int d = 3) { return QString::number(v, 'f', d); };
    const double topBorderOp = sheenOp > 0.0 ? qMin(0.55, borderOp * 1.45) : borderOp;
    const QString topSheenRect = sheenOp > 0.0
        ? QStringLiteral("<rect width=\"%1\" height=\"%2\" fill=\"url(#top-sheen)\"/>").arg(c).arg(rad)
        : QString();
    const QString tlSheen = sheenOp > 0.0
        ? QStringLiteral("<path d=\"M 0,%1 A %1,%1 0 0 1 %1,0 L %1,%1 Z\" fill=\"url(#top-sheen)\"/>").arg(rad)
        : QString();
    const QString trSheen = sheenOp > 0.0
        ? QStringLiteral("<path d=\"M 0,0 A %1,%1 0 0 1 %1,%1 L 0,%1 Z\" fill=\"url(#top-sheen)\"/>").arg(rad)
        : QString();

    QString svg;
    QTextStream out(&svg);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"380\" height=\"140\" viewBox=\"0 0 380 140\">\n"
        << "  <defs>\n"
        << "    <linearGradient id=\"top-sheen\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"" << rad << "\" gradientUnits=\"userSpaceOnUse\">"
        << "<stop offset=\"0\" stop-color=\"#ffffff\" stop-opacity=\"" << fmt(sheenOp) << "\"/>"
        << "<stop offset=\"1\" stop-color=\"#ffffff\" stop-opacity=\"0\"/></linearGradient>\n"
        << "    <linearGradient id=\"sh-top\" x1=\"0\" y1=\"" << shadowSize << "\" x2=\"0\" y2=\"0\" gradientUnits=\"userSpaceOnUse\">"
        << "<stop offset=\"0\" stop-color=\"#000000\" stop-opacity=\"" << fmt(shadowAlpha) << "\"/>"
        << "<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0\"/></linearGradient>\n"
        << "    <linearGradient id=\"sh-bot\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"" << shadowSize << "\" gradientUnits=\"userSpaceOnUse\">"
        << "<stop offset=\"0\" stop-color=\"#000000\" stop-opacity=\"" << fmt(shadowAlpha) << "\"/>"
        << "<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0\"/></linearGradient>\n"
        << "    <linearGradient id=\"sh-left\" x1=\"" << shadowSize << "\" y1=\"0\" x2=\"0\" y2=\"0\" gradientUnits=\"userSpaceOnUse\">"
        << "<stop offset=\"0\" stop-color=\"#000000\" stop-opacity=\"" << fmt(shadowAlpha) << "\"/>"
        << "<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0\"/></linearGradient>\n"
        << "    <linearGradient id=\"sh-right\" x1=\"0\" y1=\"0\" x2=\"" << shadowSize << "\" y2=\"0\" gradientUnits=\"userSpaceOnUse\">"
        << "<stop offset=\"0\" stop-color=\"#000000\" stop-opacity=\"" << fmt(shadowAlpha) << "\"/>"
        << "<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0\"/></linearGradient>\n";

    auto radial = [&](const char *id, int cx, int cy) {
        out << "    <radialGradient id=\"" << id << "\" cx=\"" << cx << "\" cy=\"" << cy << "\" r=\"" << shC << "\" gradientUnits=\"userSpaceOnUse\">"
            << "<stop offset=\"0\" stop-color=\"#000000\" stop-opacity=\"0\"/>"
            << "<stop offset=\"" << fmt(inRatio, 4) << "\" stop-color=\"#000000\" stop-opacity=\"0\"/>"
            << "<stop offset=\"" << fmt(inPlus, 4) << "\" stop-color=\"#000000\" stop-opacity=\"" << fmt(shadowAlpha) << "\"/>"
            << "<stop offset=\"" << fmt(midRatio, 4) << "\" stop-color=\"#000000\" stop-opacity=\"" << fmt(shadowAlpha * 0.35) << "\"/>"
            << "<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0\"/></radialGradient>\n";
    };
    radial("sh-tl", shC, shC);
    radial("sh-tr", 0, shC);
    radial("sh-bl", shC, 0);
    radial("sh-br", 0, 0);

    out << "  </defs>\n"
        << "  <rect id=\"hint-tile-center\" x=\"0\" y=\"0\" width=\"4\" height=\"4\" fill=\"#ff6600\"/>\n"
        << "  <rect id=\"hint-stretch-borders\" x=\"8\" y=\"0\" width=\"4\" height=\"4\" fill=\"#00ff00\"/>\n"
        << "  <g id=\"center\" transform=\"translate(" << x0 + rad << "," << y0 + rad << ")\"><rect width=\"" << c << "\" height=\"" << c << "\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/></g>\n"
        << "  <g id=\"top\" transform=\"translate(" << x0 + rad << "," << y0 << ")\"><rect width=\"" << c << "\" height=\"" << rad << "\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/>" << topSheenRect << "<rect width=\"" << c << "\" height=\"1\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(topBorderOp) << "\"/></g>\n"
        << "  <g id=\"bottom\" transform=\"translate(" << x0 + rad << "," << y0 + rad + c << ")\"><rect width=\"" << c << "\" height=\"" << rad << "\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/><rect y=\"" << rad - 1 << "\" width=\"" << c << "\" height=\"1\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(borderOp) << "\"/></g>\n"
        << "  <g id=\"left\" transform=\"translate(" << x0 << "," << y0 + rad << ")\"><rect width=\"" << rad << "\" height=\"" << c << "\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/><rect width=\"1\" height=\"" << c << "\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(borderOp) << "\"/></g>\n"
        << "  <g id=\"right\" transform=\"translate(" << x0 + rad + c << "," << y0 + rad << ")\"><rect width=\"" << rad << "\" height=\"" << c << "\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/><rect x=\"" << rad - 1 << "\" width=\"1\" height=\"" << c << "\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(borderOp) << "\"/></g>\n"
        << "  <g id=\"topleft\" transform=\"translate(" << x0 << "," << y0 << ")\"><path d=\"M 0," << rad << " A " << rad << "," << rad << " 0 0 1 " << rad << ",0 L " << rad << "," << rad << " Z\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/>" << tlSheen << "<path d=\"M 0," << rad << " A " << rad << "," << rad << " 0 0 1 " << rad << ",0 L " << rad << ",1 A " << ri << "," << ri << " 0 0 0 1," << rad << " Z\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(topBorderOp) << "\"/></g>\n"
        << "  <g id=\"topright\" transform=\"translate(" << x0 + rad + c << "," << y0 << ")\"><path d=\"M 0,0 A " << rad << "," << rad << " 0 0 1 " << rad << "," << rad << " L 0," << rad << " Z\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/>" << trSheen << "<path d=\"M 0,0 A " << rad << "," << rad << " 0 0 1 " << rad << "," << rad << " L " << ri << "," << rad << " A " << ri << "," << ri << " 0 0 0 0,1 Z\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(topBorderOp) << "\"/></g>\n"
        << "  <g id=\"bottomleft\" transform=\"translate(" << x0 << "," << y0 + rad + c << ")\"><path d=\"M " << rad << "," << rad << " A " << rad << "," << rad << " 0 0 1 0,0 L " << rad << ",0 Z\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/><path d=\"M " << rad << "," << rad << " A " << rad << "," << rad << " 0 0 1 0,0 L 1,0 A " << ri << "," << ri << " 0 0 0 " << rad << "," << ri << " Z\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(borderOp) << "\"/></g>\n"
        << "  <g id=\"bottomright\" transform=\"translate(" << x0 + rad + c << "," << y0 + rad + c << ")\"><path d=\"M " << rad << ",0 A " << rad << "," << rad << " 0 0 1 0," << rad << " L 0,0 Z\" fill=\"" << fillColor << "\" fill-opacity=\"" << fmt(fillOp) << "\"/><path d=\"M " << rad << ",0 A " << rad << "," << rad << " 0 0 1 0," << rad << " L 0," << ri << " A " << ri << "," << ri << " 0 0 0 " << ri << ",0 Z\" fill=\"" << borderColor << "\" fill-opacity=\"" << fmt(borderOp) << "\"/></g>\n"
        << "  <rect id=\"hint-top-margin\" x=\"" << x0 + rad + c / 2 - 2 << "\" y=\"" << y0 << "\" width=\"4\" height=\"" << marginV << "\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"hint-bottom-margin\" x=\"" << x0 + rad + c / 2 - 2 << "\" y=\"" << y0 + 2 * rad + c - marginV << "\" width=\"4\" height=\"" << marginV << "\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"hint-left-margin\" x=\"" << x0 << "\" y=\"" << y0 + rad + c / 2 - 2 << "\" width=\"" << marginH << "\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"hint-right-margin\" x=\"" << x0 + 2 * rad + c - marginH << "\" y=\"" << y0 + rad + c / 2 - 2 << "\" width=\"" << marginH << "\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"mask-center\" x=\"" << mOffX + rad << "\" y=\"" << mOffY + rad << "\" width=\"" << c << "\" height=\"" << c << "\" fill=\"#000000\"/>\n"
        << "  <rect id=\"mask-top\" x=\"" << mOffX + rad << "\" y=\"" << mOffY << "\" width=\"" << c << "\" height=\"" << rad << "\" fill=\"#000000\"/>\n"
        << "  <rect id=\"mask-bottom\" x=\"" << mOffX + rad << "\" y=\"" << mOffY + rad + c << "\" width=\"" << c << "\" height=\"" << rad << "\" fill=\"#000000\"/>\n"
        << "  <rect id=\"mask-left\" x=\"" << mOffX << "\" y=\"" << mOffY + rad << "\" width=\"" << rad << "\" height=\"" << c << "\" fill=\"#000000\"/>\n"
        << "  <rect id=\"mask-right\" x=\"" << mOffX + rad + c << "\" y=\"" << mOffY + rad << "\" width=\"" << rad << "\" height=\"" << c << "\" fill=\"#000000\"/>\n"
        << "  <path id=\"mask-topleft\" d=\"M " << mOffX << "," << mOffY + rad << " A " << rad << "," << rad << " 0 0 1 " << mOffX + rad << "," << mOffY << " L " << mOffX + rad << "," << mOffY + rad << " Z\" fill=\"#000000\"/>\n"
        << "  <path id=\"mask-topright\" d=\"M " << mOffX + rad + c << "," << mOffY << " A " << rad << "," << rad << " 0 0 1 " << mOffX + 2 * rad + c << "," << mOffY + rad << " L " << mOffX + rad + c << "," << mOffY + rad << " Z\" fill=\"#000000\"/>\n"
        << "  <path id=\"mask-bottomleft\" d=\"M " << mOffX + rad << "," << mOffY + 2 * rad + c << " A " << rad << "," << rad << " 0 0 1 " << mOffX << "," << mOffY + rad + c << " L " << mOffX + rad << "," << mOffY + rad + c << " Z\" fill=\"#000000\"/>\n"
        << "  <path id=\"mask-bottomright\" d=\"M " << mOffX + 2 * rad + c << "," << mOffY + rad + c << " A " << rad << "," << rad << " 0 0 1 " << mOffX + rad + c << "," << mOffY + 2 * rad + c << " L " << mOffX + rad + c << "," << mOffY + rad + c << " Z\" fill=\"#000000\"/>\n"
        << "  <g id=\"shadow-center\" transform=\"translate(" << sOffX + shC << "," << sOffY + shC << ")\"><rect width=\"" << c << "\" height=\"" << c << "\" fill=\"#000000\" fill-opacity=\"0.001\"/></g>\n"
        << "  <g id=\"shadow-top\" transform=\"translate(" << sOffX + shC << "," << sOffY << ")\"><rect width=\"" << c << "\" height=\"" << shadowSize << "\" fill=\"url(#sh-top)\"/><rect y=\"" << shadowSize << "\" width=\"" << c << "\" height=\"" << rad << "\" fill=\"#000000\" fill-opacity=\"0.001\"/></g>\n"
        << "  <g id=\"shadow-bottom\" transform=\"translate(" << sOffX + shC << "," << sOffY + shC + c << ")\"><rect width=\"" << c << "\" height=\"" << rad << "\" fill=\"#000000\" fill-opacity=\"0.001\"/><rect y=\"" << rad << "\" width=\"" << c << "\" height=\"" << shadowSize << "\" fill=\"url(#sh-bot)\"/></g>\n"
        << "  <g id=\"shadow-left\" transform=\"translate(" << sOffX << "," << sOffY + shC << ")\"><rect width=\"" << shadowSize << "\" height=\"" << c << "\" fill=\"url(#sh-left)\"/><rect x=\"" << shadowSize << "\" width=\"" << rad << "\" height=\"" << c << "\" fill=\"#000000\" fill-opacity=\"0.001\"/></g>\n"
        << "  <g id=\"shadow-right\" transform=\"translate(" << sOffX + shC + c << "," << sOffY + shC << ")\"><rect width=\"" << rad << "\" height=\"" << c << "\" fill=\"#000000\" fill-opacity=\"0.001\"/><rect x=\"" << rad << "\" width=\"" << shadowSize << "\" height=\"" << c << "\" fill=\"url(#sh-right)\"/></g>\n"
        << "  <g id=\"shadow-topleft\" transform=\"translate(" << sOffX << "," << sOffY << ")\"><rect width=\"" << shC << "\" height=\"" << shC << "\" fill=\"url(#sh-tl)\"/></g>\n"
        << "  <g id=\"shadow-topright\" transform=\"translate(" << sOffX + shC + c << "," << sOffY << ")\"><rect width=\"" << shC << "\" height=\"" << shC << "\" fill=\"url(#sh-tr)\"/></g>\n"
        << "  <g id=\"shadow-bottomleft\" transform=\"translate(" << sOffX << "," << sOffY + shC + c << ")\"><rect width=\"" << shC << "\" height=\"" << shC << "\" fill=\"url(#sh-bl)\"/></g>\n"
        << "  <g id=\"shadow-bottomright\" transform=\"translate(" << sOffX + shC + c << "," << sOffY + shC + c << ")\"><rect width=\"" << shC << "\" height=\"" << shC << "\" fill=\"url(#sh-br)\"/></g>\n"
        << "  <rect id=\"shadow-hint-top-margin\" x=\"" << sOffX + shC + c / 2 - 2 << "\" y=\"" << sOffY << "\" width=\"4\" height=\"" << shadowSize << "\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"shadow-hint-bottom-margin\" x=\"" << sOffX + shC + c / 2 - 2 << "\" y=\"" << sOffY + 2 * shC + c - shadowSize << "\" width=\"4\" height=\"" << shadowSize << "\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"shadow-hint-left-margin\" x=\"" << sOffX << "\" y=\"" << sOffY + shC + c / 2 - 2 << "\" width=\"" << shadowSize << "\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"shadow-hint-right-margin\" x=\"" << sOffX + 2 * shC + c - shadowSize << "\" y=\"" << sOffY + shC + c / 2 - 2 << "\" width=\"" << shadowSize << "\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"thick-center\" x=\"0\" y=\"110\" width=\"4\" height=\"4\" fill=\"#000000\" fill-opacity=\"0.001\"/>\n"
        << "  <rect id=\"thick-hint-top-margin\" x=\"10\" y=\"110\" width=\"4\" height=\"" << marginV << "\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"thick-hint-bottom-margin\" x=\"20\" y=\"110\" width=\"4\" height=\"" << marginV << "\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"thick-hint-left-margin\" x=\"30\" y=\"110\" width=\"" << marginH << "\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"thick-hint-right-margin\" x=\"40\" y=\"110\" width=\"" << marginH << "\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "</svg>\n";
    return svg.toUtf8();
}

QByteArray ConfigBackend::buildFlatTasksSvg(int r, const QString &accentHex) const {
    const int rad = qBound(2, r, 12);
    const int c = 20;
    const QString barColor = accentHex.isEmpty() ? QStringLiteral("#ffffff") : accentHex;
    QString svg;
    QTextStream out(&svg);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"560\" height=\"120\" viewBox=\"0 0 560 120\">\n"
        << "  <rect id=\"hint-stretch-borders\" x=\"4\" y=\"0\" width=\"4\" height=\"4\" fill=\"#00ff00\"/>\n"
        << "  <rect id=\"normal-hint-top-margin\" x=\"12\" y=\"0\" width=\"4\" height=\"3\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"normal-hint-bottom-margin\" x=\"20\" y=\"0\" width=\"4\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"normal-hint-left-margin\" x=\"28\" y=\"0\" width=\"4\" height=\"4\" fill=\"#ff00ff\"/>\n"
        << "  <rect id=\"normal-hint-right-margin\" x=\"36\" y=\"0\" width=\"4\" height=\"4\" fill=\"#ff00ff\"/>\n";

    auto block = [&](const char *prefix, int ox, double fillOp, double barOp, const QString &bCol) {
        const int oy = 20;
        const QString fo = QString::number(fillOp, 'f', 3);
        const QString bar = barOp > 0.0
            ? QStringLiteral("<rect x=\"0\" y=\"%1\" width=\"%2\" height=\"2.0\" fill=\"%3\" fill-opacity=\"%4\"/>")
                  .arg(QString::number(rad - 2.5, 'f', 1)).arg(c).arg(bCol, QString::number(barOp, 'f', 2))
            : QString();
        out << "  <g id=\"" << prefix << "-center\" transform=\"translate(" << ox + rad << "," << oy + rad << ")\"><rect width=\"" << c << "\" height=\"" << c << "\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-top\" transform=\"translate(" << ox + rad << "," << oy << ")\"><rect width=\"" << c << "\" height=\"" << rad << "\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-bottom\" transform=\"translate(" << ox + rad << "," << oy + rad + c << ")\"><rect width=\"" << c << "\" height=\"" << rad << "\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/>" << bar << "</g>\n"
            << "  <g id=\"" << prefix << "-left\" transform=\"translate(" << ox << "," << oy + rad << ")\"><rect width=\"" << rad << "\" height=\"" << c << "\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-right\" transform=\"translate(" << ox + rad + c << "," << oy + rad << ")\"><rect width=\"" << rad << "\" height=\"" << c << "\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-topleft\" transform=\"translate(" << ox << "," << oy << ")\"><path d=\"M 0," << rad << " A " << rad << "," << rad << " 0 0 1 " << rad << ",0 L " << rad << "," << rad << " Z\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-topright\" transform=\"translate(" << ox + rad + c << "," << oy << ")\"><path d=\"M 0,0 A " << rad << "," << rad << " 0 0 1 " << rad << "," << rad << " L 0," << rad << " Z\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-bottomleft\" transform=\"translate(" << ox << "," << oy + rad + c << ")\"><path d=\"M " << rad << "," << rad << " A " << rad << "," << rad << " 0 0 1 0,0 L " << rad << ",0 Z\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n"
            << "  <g id=\"" << prefix << "-bottomright\" transform=\"translate(" << ox + rad + c << "," << oy + rad + c << ")\"><path d=\"M " << rad << ",0 A " << rad << "," << rad << " 0 0 1 0," << rad << " L 0,0 Z\" fill=\"#ffffff\" fill-opacity=\"" << fo << "\"/></g>\n";
    };
    block("focus", 10, 0.11, 0.92, barColor);
    block("hover", 98, 0.07, 0.0, QStringLiteral("#ffffff"));
    block("normal", 186, 0.0, 0.40, QStringLiteral("#ffffff"));
    block("minimized", 274, 0.0, 0.20, QStringLiteral("#ffffff"));
    block("attention", 362, 0.18, 1.00, barColor);
    out << "</svg>\n";
    return svg.toUtf8();
}

bool ConfigBackend::applyPanelTheme(const SystemSettings &s, bool reloadLive) {
    // Use dual theme slots (LiquidGlass-Mist <-> LiquidGlass-Mist-B) so Plasma 6
    // hot-swaps SVGs live in ~80ms WITHOUT ever restarting plasmashell or tripping
    // systemd StartLimitBurst!
    const QString plasmarc = home() + QStringLiteral("/.config/plasmarc");
    const QString curSlot = readIniKey(plasmarc, QStringLiteral("Theme"), QStringLiteral("name"), QStringLiteral("LiquidGlass-Mist"));
    const QString targetSlot = (curSlot == QStringLiteral("LiquidGlass-Mist"))
                                   ? QStringLiteral("LiquidGlass-Mist-B")
                                   : QStringLiteral("LiquidGlass-Mist");

    const QString base = home() + QStringLiteral("/.local/share/plasma/desktoptheme/") + targetSlot;
    const double pOp = s.panelOpacityPct / 100.0;
    const double bOp = s.panelBorderOpacityPct / 100.0;
    const double shOp = s.panelSheenOpacityPct / 100.0;
    const double dOp = s.popupOpacityPct / 100.0;

    const QString surfHex = s.panelSurfaceHex.isEmpty() ? QStringLiteral("#12151a") : s.panelSurfaceHex;
    const QString borderHex = s.panelBorderHex.isEmpty() ? QStringLiteral("#ffffff") : s.panelBorderHex;
    const QString barAccent = s.adaptBorderToWallpaper ? QStringLiteral("#ffffff") : s.customBorderColor.name();

    const QByteArray panelT = buildFlatFrameSvg(s.panelRadius, surfHex, pOp, borderHex, bOp, shOp, 6, shOp > 0 ? 0.18 : 0.10, 4, 8);
    const QByteArray panelO = buildFlatFrameSvg(s.panelRadius, surfHex, 0.94, borderHex, bOp, shOp * 0.5, 6, 0.14, 4, 8);
    const QByteArray dialogT = buildFlatFrameSvg(s.popupRadius, surfHex, dOp, borderHex, qMax(bOp, 0.08), shOp * 0.6, 8, 0.18, 6, 6);
    const QByteArray dialogO = buildFlatFrameSvg(s.popupRadius, surfHex, 0.96, borderHex, qMax(bOp, 0.08), shOp * 0.3, 8, 0.20, 6, 6);
    const QByteArray tipT = buildFlatFrameSvg(qMax(2, s.popupRadius - 1), surfHex, qMin(0.95, dOp + 0.06), borderHex, qMax(bOp, 0.08), 0.0, 6, 0.16, 5, 7);
    const QByteArray tipO = buildFlatFrameSvg(qMax(2, s.popupRadius - 1), surfHex, 0.96, borderHex, qMax(bOp, 0.08), 0.0, 6, 0.18, 5, 7);
    const QByteArray tasks = buildFlatTasksSvg(s.panelRadius, barAccent);

    bool ok = true;
    ok &= writeGzipFile(base + QStringLiteral("/widgets/panel-background.svgz"), panelT);
    ok &= writeGzipFile(base + QStringLiteral("/translucent/widgets/panel-background.svgz"), panelT);
    ok &= writeGzipFile(base + QStringLiteral("/opaque/widgets/panel-background.svgz"), panelO);
    ok &= writeGzipFile(base + QStringLiteral("/dialogs/background.svgz"), dialogT);
    ok &= writeGzipFile(base + QStringLiteral("/translucent/dialogs/background.svgz"), dialogT);
    ok &= writeGzipFile(base + QStringLiteral("/opaque/dialogs/background.svgz"), dialogO);
    ok &= writeGzipFile(base + QStringLiteral("/widgets/tooltip.svgz"), tipT);
    ok &= writeGzipFile(base + QStringLiteral("/translucent/widgets/tooltip.svgz"), tipT);
    ok &= writeGzipFile(base + QStringLiteral("/opaque/widgets/tooltip.svgz"), tipO);
    ok &= writeGzipFile(base + QStringLiteral("/widgets/tasks.svgz"), tasks);

    const QString meta = configFilePath();
    QSettings ms(meta, QSettings::IniFormat);
    ms.beginGroup(QStringLiteral("Panel"));
    ms.setValue(QStringLiteral("SurfaceHex"), surfHex);
    ms.setValue(QStringLiteral("BorderHex"), borderHex);
    ms.setValue(QStringLiteral("OpacityPct"), s.panelOpacityPct);
    ms.setValue(QStringLiteral("Radius"), s.panelRadius);
    ms.setValue(QStringLiteral("BorderOpacityPct"), s.panelBorderOpacityPct);
    ms.setValue(QStringLiteral("SheenOpacityPct"), s.panelSheenOpacityPct);
    ms.setValue(QStringLiteral("PopupOpacityPct"), s.popupOpacityPct);
    ms.setValue(QStringLiteral("PopupRadius"), s.popupRadius);
    ms.endGroup();
    ms.sync();

    applyBlur(s.blurStrength, s.blurNoise);

    // Clear ONLY the target slot's SVG cache so Plasma renders the fresh SVGs immediately
    QDir cacheDir(home() + QStringLiteral("/.cache"));
    const QStringList caches = cacheDir.entryList({
        QStringLiteral("plasma_theme_") + targetSlot + QStringLiteral("*"),
        QStringLiteral("plasma-svgelements-") + targetSlot + QStringLiteral("*"),
    }, QDir::Files);
    for (const QString &f : caches) {
        cacheDir.remove(f);
    }

    if (reloadLive) {
        QProcess::execute(QStringLiteral("plasma-apply-desktoptheme"), {targetSlot});
    }
    return ok;
}

bool ConfigBackend::applyTransparency(const SystemSettings &s) {
    const QString konsoleScheme = home() + QStringLiteral("/.local/share/konsole/FlatMist.colorscheme");
    const QString kvantumCfg = home() + QStringLiteral("/.config/Kvantum/FlatMist/FlatMist.kvconfig");

    bool ok = true;
    ok &= patchKeyInFile(konsoleScheme, QStringLiteral("Opacity"), QString::number(s.konsoleOpacityPct / 100.0, 'f', 2));
    ok &= patchKeyInFile(konsoleScheme, QStringLiteral("Blur"), s.konsoleBlur ? QStringLiteral("true") : QStringLiteral("false"));
    QColor kBg(s.konsoleBgHex);
    if (kBg.isValid()) {
        const QString rgb = QStringLiteral("%1,%2,%3").arg(kBg.red()).arg(kBg.green()).arg(kBg.blue());
        patchIniSectionKey(konsoleScheme, QStringLiteral("Background"), QStringLiteral("Color"), rgb);
        patchIniSectionKey(konsoleScheme, QStringLiteral("BackgroundFaint"), QStringLiteral("Color"), rgb);
    }

    ok &= patchKeyInFile(kvantumCfg, QStringLiteral("reduce_window_opacity"), QString::number(s.dolphinTransparencyPct));
    ok &= patchKeyInFile(kvantumCfg, QStringLiteral("reduce_menu_opacity"), QString::number(s.dolphinMenuTransparencyPct));
    ok &= patchKeyInFile(kvantumCfg, QStringLiteral("transparent_dolphin_view"), s.dolphinTransparentView ? QStringLiteral("true") : QStringLiteral("false"));
    ok &= patchKeyInFile(kvantumCfg, QStringLiteral("blurring"), s.kvantumBlur ? QStringLiteral("true") : QStringLiteral("false"));
    if (QColor(s.dolphinBgHex).isValid()) {
        QColor dBg(s.dolphinBgHex);
        patchKeyInFile(kvantumCfg, QStringLiteral("window.color"), dBg.name());
        patchKeyInFile(kvantumCfg, QStringLiteral("base.color"), dBg.name());
        patchKeyInFile(kvantumCfg, QStringLiteral("alt.base.color"), dBg.lighter(120).name());
    }
    if (QColor(s.dolphinAccentHex).isValid()) {
        patchKeyInFile(kvantumCfg, QStringLiteral("highlight.color"), QColor(s.dolphinAccentHex).name());
    }
    return ok;
}

bool ConfigBackend::applyTilingAndAnimations(const SystemSettings &s) {
    const QString kwinrc = QStringLiteral("kwinrc");
    const QString krohn = QStringLiteral("Script-krohnkite-caelestia-v3");

    writeKConfig(kwinrc, krohn, QStringLiteral("screenGapBetween"), QString::number(s.gapBetween));
    writeKConfig(kwinrc, krohn, QStringLiteral("screenGapTop"), QString::number(s.gapOuter));
    writeKConfig(kwinrc, krohn, QStringLiteral("screenGapLeft"), QString::number(s.gapOuter));
    writeKConfig(kwinrc, krohn, QStringLiteral("screenGapRight"), QString::number(s.gapOuter));
    writeKConfig(kwinrc, krohn, QStringLiteral("screenGapBottom"), QString::number(s.gapBottom));
    writeKConfig(kwinrc, krohn, QStringLiteral("dragPreview"), s.dragPreview ? QStringLiteral("true") : QStringLiteral("false"));
    writeKConfig(kwinrc, krohn, QStringLiteral("noTileBorder"), s.noTileBorder ? QStringLiteral("true") : QStringLiteral("false"));
    writeKConfig(kwinrc, krohn, QStringLiteral("movePointerOnFocus"), s.movePointerOnFocus ? QStringLiteral("true") : QStringLiteral("false"));

    writeKConfig(kwinrc, QStringLiteral("Plugins"), QStringLiteral("follow-moved-windowEnabled"),
                 s.followMovedWindow ? QStringLiteral("true") : QStringLiteral("false"));
    writeKConfig(kwinrc, QStringLiteral("Plugins"), QStringLiteral("meta-xz-drag-resize-v3Enabled"),
                 s.metaXZDragResize ? QStringLiteral("true") : QStringLiteral("false"));

    writeKConfig(kwinrc, QStringLiteral("TabBox"), QStringLiteral("DesktopMode"), s.altTabAllWorkspaces ? QStringLiteral("0") : QStringLiteral("1"));
    writeKConfig(kwinrc, QStringLiteral("TabBox"), QStringLiteral("MultiScreenMode"), s.altTabAllMonitors ? QStringLiteral("0") : QStringLiteral("1"));

    writeKConfig(QStringLiteral("kdeglobals"), QStringLiteral("KDE"),
                 QStringLiteral("AnimationDurationFactor"), QString::number(s.animSpeedFactor, 'f', 2));
    writeKConfig(kwinrc, QStringLiteral("Effect-kwin4_effect_hyprtile"), QStringLiteral("Duration"), QString::number(s.hyprTileDuration));
    writeKConfig(kwinrc, QStringLiteral("Effect-kwin4_effect_caelestia_popin"), QStringLiteral("InDuration"), QString::number(s.popinInDuration));
    writeKConfig(kwinrc, QStringLiteral("Effect-kwin4_effect_caelestia_popin"), QStringLiteral("ContractDuration"), QString::number(s.popinContractDuration));
    writeKConfig(kwinrc, QStringLiteral("Effect-kwin4_effect_caelestia_popin"), QStringLiteral("OutDuration"), QString::number(s.popinOutDuration));

    kwinReconfigure();
    kwinReconfigureEffect(QStringLiteral("kwin4_effect_hyprtile"));
    kwinReconfigureEffect(QStringLiteral("kwin4_effect_caelestia_popin"));
    return true;
}

bool ConfigBackend::applyGameModeConfig(const SystemSettings &s) {
    const QString path = home() + QStringLiteral("/.config/gamemode.ini");
    bool ok = true;
    ok &= patchKeyInFile(path, QStringLiteral("desiredgov"), s.desiredGov);
    ok &= patchKeyInFile(path, QStringLiteral("renice"), QString::number(s.renice));
    ok &= patchKeyInFile(path, QStringLiteral("inhibit_screensaver"), s.inhibitScreensaver ? QStringLiteral("1") : QStringLiteral("0"));
    ok &= patchKeyInFile(path, QStringLiteral("softrealtime"), s.softRealtime ? QStringLiteral("auto") : QStringLiteral("off"));

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.systemd1"),
        QStringLiteral("/org/freedesktop/systemd1"),
        QStringLiteral("org.freedesktop.systemd1.Manager"),
        QStringLiteral("RestartUnit"));
    msg << QStringLiteral("gamemoded.service") << QStringLiteral("replace");
    QDBusConnection::sessionBus().asyncCall(msg);
    return ok;
}

bool ConfigBackend::setGameModeManual(bool enable) {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.systemd1"),
        QStringLiteral("/org/freedesktop/systemd1"),
        QStringLiteral("org.freedesktop.systemd1.Manager"),
        enable ? QStringLiteral("StartUnit") : QStringLiteral("StopUnit"));
    msg << QStringLiteral("gamemode-manual.service") << QStringLiteral("replace");
    QDBusConnection::sessionBus().call(msg);
    return true;
}

bool ConfigBackend::restartM900Daemon() {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.systemd1"),
        QStringLiteral("/org/freedesktop/systemd1"),
        QStringLiteral("org.freedesktop.systemd1.Manager"),
        QStringLiteral("RestartUnit"));
    msg << QStringLiteral("m900-battery.service") << QStringLiteral("replace");
    QDBusConnection::sessionBus().asyncCall(msg);
    return true;
}

bool ConfigBackend::restoreLiquidGlassBackup() {
    const QString script = home() + QStringLiteral("/.local/share/liquid-glass-backup/restore.sh");
    if (!QFile::exists(script)) return false;
    return QProcess::startDetached(QStringLiteral("/bin/bash"), {script});
}

void ConfigBackend::launchTestApp(const QString &app) {
    if (app == QStringLiteral("konsole")) {
        QProcess::startDetached(QStringLiteral("env"), {QStringLiteral("QT_STYLE_OVERRIDE=kvantum"), QStringLiteral("konsole")});
    } else if (app == QStringLiteral("dolphin")) {
        QProcess::startDetached(QStringLiteral("env"), {QStringLiteral("QT_STYLE_OVERRIDE=kvantum"), QStringLiteral("/usr/bin/dolphin")});
    } else if (app == QStringLiteral("shortcuts")) {
        QProcess::startDetached(QStringLiteral("kcmshell6"), {QStringLiteral("kcm_keys")});
    } else if (app == QStringLiteral("themes_dir")) {
        QDir().mkpath(themesDir());
        QProcess::startDetached(QStringLiteral("env"), {QStringLiteral("QT_STYLE_OVERRIDE=kvantum"), QStringLiteral("/usr/bin/dolphin"), themesDir()});
    } else if (app == QStringLiteral("guide")) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(guideFilePath()));
    }
}

static QString evalPlasmaScript(const QString &script, bool *okOut = nullptr) {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/PlasmaShell"),
        QStringLiteral("org.kde.PlasmaShell"),
        QStringLiteral("evaluateScript"));
    msg << script;
    QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2500);
    const bool ok = (reply.type() == QDBusMessage::ReplyMessage);
    if (okOut) *okOut = ok;
    if (ok && !reply.arguments().isEmpty()) {
        return reply.arguments().first().toString();
    }
    return {};
}

static QString friendlyAppName(const QString &id, const QString &title) {
    if (!title.trimmed().isEmpty()) return title.trimmed();
    const QString low = id.toLower();
    if (low.contains(QStringLiteral("abdownloadmanager"))) return QStringLiteral("AB Download Manager");
    if (low.contains(QStringLiteral("discord"))) return QStringLiteral("Discord");
    if (low == QStringLiteral("steam")) return QStringLiteral("Steam");
    if (low.contains(QStringLiteral("cachy-update"))) return QStringLiteral("Cachy-Update");
    if (low.contains(QStringLiteral("fcitx"))) return QStringLiteral("Fcitx Input Method");
    if (low == QStringLiteral("96469003")) return QStringLiteral("Background App (96469003)");
    QString cleaned = id;
    cleaned.remove(QRegularExpression(QStringLiteral("(_status_icon_\\d+|-tray-\\d+)$")));
    return cleaned.isEmpty() ? id : cleaned;
}

static QString friendlyAppIcon(const QString &id, const QString &iconName) {
    if (!iconName.trimmed().isEmpty()) return iconName.trimmed();
    const QString low = id.toLower();
    if (low.contains(QStringLiteral("discord"))) return QStringLiteral("discord");
    if (low == QStringLiteral("steam")) return QStringLiteral("steam");
    if (low.contains(QStringLiteral("abdownloadmanager"))) return QStringLiteral("download");
    if (low.contains(QStringLiteral("cachy-update"))) return QStringLiteral("system-software-update");
    if (low.contains(QStringLiteral("fcitx"))) return QStringLiteral("input-keyboard");
    return QStringLiteral("application-x-executable");
}

TrayState ConfigBackend::loadTrayState() const {
    TrayState state;

    const QString queryScript = QStringLiteral(R"(
        var out = {
            scaleIconsToFit: false,
            iconSpacing: 1,
            extraItems: [],
            shownItems: [],
            hiddenItems: [],
            hasGameMode: false,
            hasM900: false,
            hasShowDesktop: false
        };
        function toList(v) {
            if (Array.isArray(v)) return v.map(String).filter(Boolean);
            return String(v || "").split(",").map(function(s){ return s.trim(); }).filter(Boolean);
        }
        var ps = panels();
        var gotTray = false;
        for (var i = 0; i < ps.length; i++) {
            var ws = ps[i].widgets();
            for (var j = 0; j < ws.length; j++) {
                var t = ws[j].type;
                if (t === "org.caelestia.gamemode") out.hasGameMode = true;
                if (t === "org.caelestia.m900battery") out.hasM900 = true;
                if (t === "org.caelestia.showdesktop" || t === "org.kde.plasma.showdesktop") out.hasShowDesktop = true;
                if (t === "org.kde.plasma.systemtray" && !gotTray) {
                    gotTray = true;
                    ws[j].currentConfigGroup = ["General"];
                    var sc = ws[j].readConfig("scaleIconsToFit");
                    out.scaleIconsToFit = (sc === true || String(sc) === "true");
                    var sp = parseInt(ws[j].readConfig("iconSpacing"), 10);
                    out.iconSpacing = isNaN(sp) ? 1 : sp;
                    out.extraItems = toList(ws[j].readConfig("extraItems"));
                    out.shownItems = toList(ws[j].readConfig("shownItems"));
                    out.hiddenItems = toList(ws[j].readConfig("hiddenItems"));
                }
            }
        }
        print(JSON.stringify(out));
    )");

    QSet<QString> extraSet, shownSet, hiddenSet;
    QStringList allSavedApps;

    bool ok = false;
    const QString jsonStr = evalPlasmaScript(queryScript, &ok).trimmed();
    if (ok && !jsonStr.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        if (doc.isObject()) {
            const QJsonObject o = doc.object();
            state.compactIcons = !o.value(QStringLiteral("scaleIconsToFit")).toBool(false);
            state.iconSpacing = qBound(0, o.value(QStringLiteral("iconSpacing")).toInt(1), 4);
            state.showGameModeWidget = o.value(QStringLiteral("hasGameMode")).toBool(false);
            state.showM900Widget = o.value(QStringLiteral("hasM900")).toBool(false);
            state.showDesktopWidget = o.value(QStringLiteral("hasShowDesktop")).toBool(false);

            for (const QJsonValue &v : o.value(QStringLiteral("extraItems")).toArray())
                extraSet.insert(v.toString());
            for (const QJsonValue &v : o.value(QStringLiteral("shownItems")).toArray())
                shownSet.insert(v.toString());
            for (const QJsonValue &v : o.value(QStringLiteral("hiddenItems")).toArray())
                hiddenSet.insert(v.toString());
        }
    }

    // Known Plasma built-in system tray applets
    struct SysDef { const char *id; const char *label; const char *icon; };
    const SysDef sysDefs[] = {
        {"org.kde.plasma.volume", "Audio Volume", "audio-volume-high"},
        {"org.kde.plasma.networkmanagement", "Networks", "network-wired-symbolic"},
        {"org.kde.plasma.bluetooth", "Bluetooth", "network-bluetooth-symbolic"},
        {"org.kde.plasma.brightness", "Brightness & Color", "brightness-high"},
        {"org.kde.plasma.notifications", "Notifications", "notifications"},
        {"org.kde.plasma.clipboard", "Clipboard", "klipper"},
        {"org.kde.plasma.mediacontroller", "Media Player", "media-playback-start"},
        {"org.kde.plasma.battery", "Power & Battery", "battery-good"},
        {"org.kde.plasma.devicenotifier", "Disks & Devices", "drive-removable-media"},
        {"org.kde.plasma.keyboardlayout", "Keyboard Layout", "input-keyboard"},
        {"org.kde.plasma.keyboardindicator", "Caps / Num Lock Indicator", "input-caps-on"},
        {"org.kde.kscreen", "Display Configuration", "preferences-desktop-display"},
        {"org.kde.kdeconnect", "KDE Connect", "kdeconnect"},
        {"org.kde.plasma.cameraindicator", "Camera Indicator", "camera-web"},
        {"org.kde.plasma.weather", "Weather Report", "weather-clear"},
        {"org.kde.plasma.manage-inputmethod", "Virtual Keyboard", "input-keyboard-virtual"},
        {"org.kde.plasma.dwellclicker", "Accessibility / Dwell Clicker", "preferences-desktop-accessibility"},
    };

    QSet<QString> sysIdSet;
    for (const auto &d : sysDefs) {
        const QString id = QString::fromLatin1(d.id);
        sysIdSet.insert(id);
        TrayItemEntry e;
        e.id = id;
        e.label = QString::fromLatin1(d.label);
        e.iconName = QString::fromLatin1(d.icon);
        e.isApp = false;
        e.isRunning = true;
        if (!extraSet.contains(id)) {
            e.mode = QStringLiteral("disabled");
        } else if (hiddenSet.contains(id)) {
            e.mode = QStringLiteral("hidden");
        } else if (shownSet.contains(id)) {
            e.mode = QStringLiteral("shown");
        } else {
            e.mode = QStringLiteral("auto");
        }
        state.systemItems.append(e);
    }

    // Query live StatusNotifierItems on D-Bus
    QSet<QString> seenApps;
    QDBusInterface watcher(QStringLiteral("org.kde.StatusNotifierWatcher"),
                           QStringLiteral("/StatusNotifierWatcher"),
                           QStringLiteral("org.kde.StatusNotifierWatcher"),
                           QDBusConnection::sessionBus());
    if (watcher.isValid()) {
        const QStringList registered = watcher.property("RegisteredStatusNotifierItems").toStringList();
        for (const QString &spec : registered) {
            const int slash = spec.indexOf(QLatin1Char('/'));
            const QString dest = (slash > 0) ? spec.left(slash) : spec;
            const QString path = (slash > 0) ? spec.mid(slash) : QStringLiteral("/StatusNotifierItem");

            QDBusInterface sni(dest, path, QStringLiteral("org.kde.StatusNotifierItem"), QDBusConnection::sessionBus());
            if (!sni.isValid()) continue;
            const QString id = sni.property("Id").toString().trimmed();
            if (id.isEmpty() || sysIdSet.contains(id) || seenApps.contains(id)) continue;
            seenApps.insert(id);

            const QString title = sni.property("Title").toString();
            const QString icon = sni.property("IconName").toString();

            TrayItemEntry e;
            e.id = id;
            e.label = friendlyAppName(id, title);
            e.iconName = friendlyAppIcon(id, icon);
            e.isApp = true;
            e.isRunning = true;
            if (hiddenSet.contains(id)) e.mode = QStringLiteral("hidden");
            else if (shownSet.contains(id)) e.mode = QStringLiteral("shown");
            else e.mode = QStringLiteral("auto");
            state.appItems.append(e);
        }
    }

    // Also include saved non-system IDs from hiddenItems & shownItems (not currently running)
    for (const QString &id : hiddenSet) {
        if (!sysIdSet.contains(id) && !seenApps.contains(id)) {
            seenApps.insert(id);
            allSavedApps.append(id);
        }
    }
    for (const QString &id : shownSet) {
        if (!sysIdSet.contains(id) && !seenApps.contains(id)) {
            seenApps.insert(id);
            allSavedApps.append(id);
        }
    }
    allSavedApps.sort(Qt::CaseInsensitive);
    for (const QString &id : allSavedApps) {
        TrayItemEntry e;
        e.id = id;
        e.label = friendlyAppName(id, {});
        e.iconName = friendlyAppIcon(id, {});
        e.isApp = true;
        e.isRunning = false;
        e.mode = hiddenSet.contains(id) ? QStringLiteral("hidden") : QStringLiteral("shown");
        state.appItems.append(e);
    }

    return state;
}

bool ConfigBackend::setTrayAppearance(bool compactIcons, int iconSpacing) {
    const QString script = QStringLiteral(
        "var ps = panels();"
        "for (var i = 0; i < ps.length; i++) {"
        "  var ws = ps[i].widgets();"
        "  for (var j = 0; j < ws.length; j++) {"
        "    if (ws[j].type === 'org.kde.plasma.systemtray') {"
        "      ws[j].currentConfigGroup = ['General'];"
        "      ws[j].writeConfig('scaleIconsToFit', %1);"
        "      ws[j].writeConfig('iconSpacing', %2);"
        "      ws[j].reloadConfig();"
        "    }"
        "  }"
        "}")
        .arg(compactIcons ? QStringLiteral("false") : QStringLiteral("true"))
        .arg(qBound(0, iconSpacing, 4));
    bool ok = false;
    evalPlasmaScript(script, &ok);
    return ok;
}

bool ConfigBackend::setTrayItemMode(const QString &id, bool isApp, const QString &mode) {
    const QString escId = escapeJsLiteral(id);
    const QString escMode = escapeJsLiteral(mode);
    const QString script = QStringLiteral(R"(
        var target = '%1';
        var isApp = %2;
        var mode = '%3';
        function toList(v) {
            if (Array.isArray(v)) return v.map(String).filter(Boolean);
            return String(v || "").split(",").map(function(s){ return s.trim(); }).filter(Boolean);
        }
        function without(arr, x) { return arr.filter(function(v){ return v !== x; }); }
        function withItem(arr, x) { return arr.indexOf(x) === -1 ? arr.concat([x]) : arr; }

        var ps = panels();
        for (var i = 0; i < ps.length; i++) {
            var ws = ps[i].widgets();
            for (var j = 0; j < ws.length; j++) {
                if (ws[j].type === 'org.kde.plasma.systemtray') {
                    ws[j].currentConfigGroup = ['General'];
                    var extra = toList(ws[j].readConfig('extraItems'));
                    var shown = toList(ws[j].readConfig('shownItems'));
                    var hidden = toList(ws[j].readConfig('hiddenItems'));

                    shown = without(shown, target);
                    hidden = without(hidden, target);

                    if (!isApp) {
                        if (mode === 'disabled') {
                            extra = without(extra, target);
                        } else {
                            extra = withItem(extra, target);
                        }
                        ws[j].writeConfig('extraItems', extra);
                    }

                    if (mode === 'shown') {
                        shown = withItem(shown, target);
                    } else if (mode === 'hidden') {
                        hidden = withItem(hidden, target);
                    }

                    ws[j].writeConfig('shownItems', shown);
                    ws[j].writeConfig('hiddenItems', hidden);
                    ws[j].reloadConfig();
                }
            }
        }
    )").arg(escId, isApp ? QStringLiteral("true") : QStringLiteral("false"), escMode);

    bool ok = false;
    evalPlasmaScript(script, &ok);
    return ok;
}

bool ConfigBackend::hideAllTrayApps(const QStringList &appIds) {
    QStringList escaped;
    for (const QString &id : appIds) {
        if (id.contains(QStringLiteral("fcitx"), Qt::CaseInsensitive) ||
            id.contains(QStringLiteral("ibus"), Qt::CaseInsensitive)) {
            continue;
        }
        escaped.append(QStringLiteral("'") + escapeJsLiteral(id) + QStringLiteral("'"));
    }
    if (escaped.isEmpty()) return true;

    const QString script = QStringLiteral(R"(
        var targets = [%1];
        function toList(v) {
            if (Array.isArray(v)) return v.map(String).filter(Boolean);
            return String(v || "").split(",").map(function(s){ return s.trim(); }).filter(Boolean);
        }
        var ps = panels();
        for (var i = 0; i < ps.length; i++) {
            var ws = ps[i].widgets();
            for (var j = 0; j < ws.length; j++) {
                if (ws[j].type === 'org.kde.plasma.systemtray') {
                    ws[j].currentConfigGroup = ['General'];
                    var shown = toList(ws[j].readConfig('shownItems'));
                    var hidden = toList(ws[j].readConfig('hiddenItems'));
                    for (var k = 0; k < targets.length; k++) {
                        var t = targets[k];
                        shown = shown.filter(function(v){ return v !== t; });
                        if (hidden.indexOf(t) === -1) hidden.push(t);
                    }
                    ws[j].writeConfig('shownItems', shown);
                    ws[j].writeConfig('hiddenItems', hidden);
                    ws[j].reloadConfig();
                }
            }
        }
    )").arg(escaped.join(QStringLiteral(",")));

    bool ok = false;
    evalPlasmaScript(script, &ok);
    return ok;
}

bool ConfigBackend::setRightPanelWidgetVisible(const QString &pluginId, bool visible) {
    const QString escPlugin = escapeJsLiteral(pluginId);
    const QString script = QStringLiteral(R"(
        var pluginId = '%1';
        var wantShow = %2;
        var ps = panels();
        for (var i = 0; i < ps.length; i++) {
            var p = ps[i];
            var ws = p.widgets();
            var exists = false;
            for (var j = 0; j < ws.length; j++) {
                var match = (ws[j].type === pluginId) ||
                    (pluginId === 'org.caelestia.showdesktop' && ws[j].type === 'org.kde.plasma.showdesktop');
                if (match) {
                    if (!wantShow) {
                        ws[j].remove();
                    } else {
                        exists = true;
                    }
                }
            }
            if (wantShow && !exists) {
                var added = p.addWidget(pluginId);
                if (added) {
                    // Place right-side widgets in canonical order:
                    // ... marginsseparator, gamemode, m900battery, systemtray, digitalclock, showdesktop
                    p.currentConfigGroup = ['General'];
                    var orderStr = String(p.readConfig('AppletOrder') || '');
                    var order = orderStr.split(';').filter(Boolean);
                    var newId = String(added.id);
                    order = order.filter(function(x){ return x !== newId; });

                    var trayId = null;
                    var ws2 = p.widgets();
                    for (var k = 0; k < ws2.length; k++) {
                        if (ws2[k].type === 'org.kde.plasma.systemtray') trayId = String(ws2[k].id);
                    }
                    if (pluginId === 'org.caelestia.showdesktop') {
                        order.push(newId);
                    } else if (trayId !== null && order.indexOf(trayId) !== -1) {
                        order.splice(order.indexOf(trayId), 0, newId);
                    } else {
                        order.push(newId);
                    }
                    p.writeConfig('AppletOrder', order.join(';'));
                    p.reloadConfig();
                }
            }
        }
    )").arg(escPlugin, visible ? QStringLiteral("true") : QStringLiteral("false"));

    bool ok = false;
    evalPlasmaScript(script, &ok);
    return ok;
}
