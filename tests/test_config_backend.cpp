#include "../src/ConfigBackend.h"

#include <QTemporaryFile>
#include <QTest>
#include <QTextStream>

class TestConfigBackend : public QObject {
    Q_OBJECT

private slots:
    void testEscapeJsLiteral() {
        QCOMPARE(ConfigBackend::escapeJsLiteral(QStringLiteral("plain-id_123")),
                 QStringLiteral("plain-id_123"));
        QCOMPARE(ConfigBackend::escapeJsLiteral(QStringLiteral("a'b\"c\\d")),
                 QStringLiteral("a\\'b\\\"c\\\\d"));
        QCOMPARE(ConfigBackend::escapeJsLiteral(QStringLiteral("line1\nline2\r\n")),
                 QStringLiteral("line1line2"));
    }

    void testParseIniFile() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        QTextStream out(&tmp);
        out << "# comment line\n"
            << "; semicolon comment\n"
            << "[Round-Corners]\n"
            << "Size = 10\n"
            << "OutlineThickness=2.25\n"
            << "[Effect-blur]\n"
            << "BlurStrength=7\n";
        out.flush();

        const auto parsed = ConfigBackend::parseIniFile(tmp.fileName());
        QCOMPARE(parsed.value(QStringLiteral("Round-Corners")).value(QStringLiteral("Size")),
                 QStringLiteral("10"));
        QCOMPARE(parsed.value(QStringLiteral("Round-Corners")).value(QStringLiteral("OutlineThickness")),
                 QStringLiteral("2.25"));
        QCOMPARE(parsed.value(QStringLiteral("Effect-blur")).value(QStringLiteral("BlurStrength")),
                 QStringLiteral("7"));
        QVERIFY(!parsed.contains(QStringLiteral("MissingGroup")));
    }

    void testParseThemeJsonValidAndClamped() {
        const QByteArray json = R"({
            "id": "starfall-midnight",
            "name": "StarFall Midnight",
            "description": "Deep cosmic indigo with starlight accents",
            "author": "StarFall",
            "palette": {
                "surface": "#0f121b",
                "accent": "#8fa8ff",
                "adapt_accent_from_wallpaper": false
            },
            "panel": {
                "opacity": 999,
                "radius": 1,
                "blur_strength": 8
            },
            "borders": {
                "window_radius": 12,
                "thickness": 2.0,
                "color_mode": "accent"
            },
            "gaps": {
                "between": 12,
                "outer": 10,
                "bottom": 24
            }
        })";

        ThemePack pack;
        QVERIFY(ConfigBackend::parseThemeJson(json, QStringLiteral("/tmp/themes/starfall-midnight"),
                                              QStringLiteral("starfall-midnight"), &pack));
        QCOMPARE(pack.id, QStringLiteral("starfall-midnight"));
        QCOMPARE(pack.name, QStringLiteral("StarFall Midnight"));
        QCOMPARE(pack.surface, QColor(QStringLiteral("#0f121b")));
        QCOMPARE(pack.accent, QColor(QStringLiteral("#8fa8ff")));
        // Clamped bounds check
        QCOMPARE(pack.panelOpacity, 95);
        QCOMPARE(pack.panelRadius, 2);
        QCOMPARE(pack.blurStrength, 8);
        QCOMPARE(pack.windowRadius, 12);
        QVERIFY(pack.hasGaps);
        QCOMPARE(pack.gapBottom, 24);
    }

    void testParseThemeJsonInvalidRejected() {
        ThemePack pack;
        QVERIFY(!ConfigBackend::parseThemeJson("{invalid json", QStringLiteral("/tmp"), QStringLiteral("bad"), &pack));
        QVERIFY(!ConfigBackend::parseThemeJson("[1,2,3]", QStringLiteral("/tmp"), QStringLiteral("bad"), &pack));
    }

    void testBuildFlatFrameSvgStrokeFreeInvariant() {
        // Invariant from AGENTS.md: SVG corner geometry must stay stroke-free
        const QByteArray svg = ConfigBackend::buildFlatFrameSvg(
            8, QStringLiteral("#0f121b"), 0.48,
            QStringLiteral("#c6d8ff"), 0.12, 0.04,
            6, 0.14, 4, 8);
        QVERIFY(!svg.isEmpty());
        QVERIFY(svg.contains("<svg"));
        QVERIFY(svg.contains("id=\"topleft\""));
        QVERIFY(svg.contains("id=\"bottomright\""));
        QVERIFY(!svg.contains("stroke="));
        QVERIFY(!svg.contains("stroke-width="));
    }
};

QTEST_GUILESS_MAIN(TestConfigBackend)
#include "test_config_backend.moc"
