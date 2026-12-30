#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QEnterEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QSlider>
#include <QVBoxLayout>
#include <QWidget>

class FlatToggle : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal knobPos READ knobPos WRITE setKnobPos)
public:
    explicit FlatToggle(QWidget *parent = nullptr) : QAbstractButton(parent) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(44, 24);
        m_anim = new QPropertyAnimation(this, "knobPos", this);
        m_anim->setDuration(140);
        m_anim->setEasingCurve(QEasingCurve::OutCubic);
        connect(this, &QAbstractButton::toggled, this, [this](bool on) {
            m_anim->stop();
            m_anim->setStartValue(m_knobPos);
            m_anim->setEndValue(on ? 1.0 : 0.0);
            m_anim->start();
        });
    }

    void setAccentColor(const QColor &c) {
        m_accent = c;
        update();
    }

    void setCheckedInstant(bool on) {
        bool blocked = blockSignals(true);
        setChecked(on);
        m_knobPos = on ? 1.0 : 0.0;
        blockSignals(blocked);
        update();
    }

    qreal knobPos() const { return m_knobPos; }
    void setKnobPos(qreal p) { m_knobPos = p; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRectF track(0.5, 0.5, width() - 1.0, height() - 1.0);
        qreal rad = track.height() / 2.0;

        QColor offBg(255, 255, 255, 22);
        QColor onBg = m_accent.isValid() ? m_accent : QColor(140, 155, 175);
        onBg.setAlpha(210);

        QColor bg(
            int(offBg.red() + (onBg.red() - offBg.red()) * m_knobPos),
            int(offBg.green() + (onBg.green() - offBg.green()) * m_knobPos),
            int(offBg.blue() + (onBg.blue() - offBg.blue()) * m_knobPos),
            int(offBg.alpha() + (onBg.alpha() - offBg.alpha()) * m_knobPos)
        );
        p.setPen(QPen(QColor(255, 255, 255, isChecked() ? 55 : 28), 1.0));
        p.setBrush(bg);
        p.drawRoundedRect(track, rad, rad);

        qreal pad = 3.0;
        qreal d = height() - 2.0 * pad;
        qreal x = pad + (width() - 2.0 * pad - d) * m_knobPos;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(245, 248, 252, isEnabled() ? 245 : 120));
        p.drawEllipse(QRectF(x, pad, d, d));
    }

private:
    qreal m_knobPos = 0.0;
    QPropertyAnimation *m_anim = nullptr;
    QColor m_accent = QColor(125, 138, 155);
};

class SectionCard : public QFrame {
    Q_OBJECT
public:
    explicit SectionCard(const QString &title, const QString &subtitle = {}, QWidget *parent = nullptr)
        : QFrame(parent) {
        setObjectName(QStringLiteral("SectionCard"));
        m_layout = new QVBoxLayout(this);
        m_layout->setContentsMargins(16, 14, 16, 14);
        m_layout->setSpacing(10);

        if (!title.isEmpty()) {
            auto *hdr = new QLabel(title, this);
            hdr->setObjectName(QStringLiteral("CardTitle"));
            m_layout->addWidget(hdr);
        }
        if (!subtitle.isEmpty()) {
            auto *sub = new QLabel(subtitle, this);
            sub->setObjectName(QStringLiteral("CardSub"));
            sub->setWordWrap(true);
            m_layout->addWidget(sub);
        }
    }

    QVBoxLayout *body() const { return m_layout; }

private:
    QVBoxLayout *m_layout = nullptr;
};

class SliderRow : public QWidget {
    Q_OBJECT
public:
    SliderRow(const QString &label, int minVal, int maxVal, int value,
              const QString &suffix = {}, double scale = 1.0, int decimals = 0,
              QWidget *parent = nullptr)
        : QWidget(parent), m_suffix(suffix), m_scale(scale), m_decimals(decimals) {
        auto *lay = new QHBoxLayout(this);
        lay->setContentsMargins(0, 2, 0, 2);
        lay->setSpacing(12);

        m_label = new QLabel(label, this);
        m_label->setObjectName(QStringLiteral("RowLabel"));
        m_label->setMinimumWidth(195);

        m_slider = new QSlider(Qt::Horizontal, this);
        m_slider->setRange(minVal, maxVal);
        m_slider->setValue(value);
        m_slider->setCursor(Qt::PointingHandCursor);

        m_valLabel = new QLabel(this);
        m_valLabel->setObjectName(QStringLiteral("ValueBadge"));
        m_valLabel->setAlignment(Qt::AlignCenter);
        m_valLabel->setFixedWidth(64);
        updateText(value);

        lay->addWidget(m_label);
        lay->addWidget(m_slider, 1);
        lay->addWidget(m_valLabel);

        connect(m_slider, &QSlider::valueChanged, this, [this](int v) {
            updateText(v);
            emit valueChanged(v);
        });
    }

    int value() const { return m_slider->value(); }
    double scaledValue() const { return m_slider->value() * m_scale; }
    void setValueSilent(int v) {
        bool b = m_slider->blockSignals(true);
        m_slider->setValue(v);
        updateText(v);
        m_slider->blockSignals(b);
    }

signals:
    void valueChanged(int raw);

private:
    void updateText(int v) {
        if (m_decimals > 0) {
            m_valLabel->setText(QString::number(v * m_scale, 'f', m_decimals) + m_suffix);
        } else {
            m_valLabel->setText(QString::number(int(qRound(v * m_scale))) + m_suffix);
        }
    }

    QLabel *m_label = nullptr;
    QSlider *m_slider = nullptr;
    QLabel *m_valLabel = nullptr;
    QString m_suffix;
    double m_scale = 1.0;
    int m_decimals = 0;
};

class ToggleRow : public QWidget {
    Q_OBJECT
public:
    ToggleRow(const QString &label, const QString &desc, bool checked, QWidget *parent = nullptr)
        : QWidget(parent) {
        auto *lay = new QHBoxLayout(this);
        lay->setContentsMargins(0, 3, 0, 3);
        lay->setSpacing(12);

        auto *textBox = new QVBoxLayout();
        textBox->setContentsMargins(0, 0, 0, 0);
        textBox->setSpacing(1);

        auto *lbl = new QLabel(label, this);
        lbl->setObjectName(QStringLiteral("RowLabel"));
        textBox->addWidget(lbl);

        if (!desc.isEmpty()) {
            auto *d = new QLabel(desc, this);
            d->setObjectName(QStringLiteral("RowDesc"));
            d->setWordWrap(true);
            textBox->addWidget(d);
        }

        m_toggle = new FlatToggle(this);
        m_toggle->setCheckedInstant(checked);

        lay->addLayout(textBox, 1);
        lay->addWidget(m_toggle, 0, Qt::AlignVCenter);

        connect(m_toggle, &FlatToggle::toggled, this, &ToggleRow::toggled);
    }

    bool isChecked() const { return m_toggle->isChecked(); }
    void setCheckedSilent(bool on) { m_toggle->setCheckedInstant(on); }
    FlatToggle *toggle() const { return m_toggle; }

signals:
    void toggled(bool checked);

private:
    FlatToggle *m_toggle = nullptr;
};

// Clickable visual theme preview card (clicking the image applies the theme)
class ThemePreviewCanvas : public QWidget {
    Q_OBJECT
public:
    ThemePreviewCanvas(const QPixmap &pix, const QColor &accent, bool active, QWidget *parent = nullptr)
        : QWidget(parent), m_pix(pix), m_accent(accent), m_active(active) {
        setMinimumHeight(148);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
    }

    void setHovered(bool h) { m_hovered = h; update(); }
    void setActive(bool a) { m_active = a; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF r(0.5, 0.5, width() - 1.0, height() - 1.0);
        QPainterPath clip;
        clip.addRoundedRect(r, 7.0, 7.0);
        p.save();
        p.setClipPath(clip);

        if (!m_pix.isNull()) {
            const QPixmap scaled = m_pix.scaled(size() * devicePixelRatioF(),
                                                Qt::KeepAspectRatioByExpanding,
                                                Qt::SmoothTransformation);
            QRectF src((scaled.width() - width() * devicePixelRatioF()) * 0.5,
                       (scaled.height() - height() * devicePixelRatioF()) * 0.5,
                       width() * devicePixelRatioF(),
                       height() * devicePixelRatioF());
            p.drawPixmap(rect(), scaled, src.toRect());
        } else {
            p.fillRect(rect(), QColor(24, 28, 36));
        }

        if (m_hovered && !m_active) {
            p.fillRect(rect(), QColor(255, 255, 255, 18));
        }
        p.restore();

        // Active / hover border ring
        if (m_active) {
            p.setPen(QPen(QColor(43, 228, 167, 235), 2.0));
        } else if (m_hovered) {
            QColor hCol = m_accent.isValid() ? m_accent : QColor(255, 255, 255);
            hCol.setAlpha(200);
            p.setPen(QPen(hCol, 1.5));
        } else {
            p.setPen(QPen(QColor(255, 255, 255, 26), 1.0));
        }
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 7.0, 7.0);

        // ACTIVE badge pill in top-right corner
        if (m_active) {
            const QRectF badge(width() - 68, 8, 60, 20);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(16, 22, 20, 210));
            p.drawRoundedRect(badge, 10, 10);
            p.setPen(QColor(43, 228, 167));
            QFont f = font();
            f.setPixelSize(10);
            f.setBold(true);
            p.setFont(f);
            p.drawText(badge, Qt::AlignCenter, QStringLiteral("ACTIVE"));
        } else if (m_hovered) {
            const QRectF badge(width() - 64, 8, 56, 20);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(14, 17, 22, 205));
            p.drawRoundedRect(badge, 10, 10);
            p.setPen(QColor(240, 244, 250));
            QFont f = font();
            f.setPixelSize(10);
            f.setBold(true);
            p.setFont(f);
            p.drawText(badge, Qt::AlignCenter, QStringLiteral("APPLY"));
        }
    }

private:
    QPixmap m_pix;
    QColor m_accent;
    bool m_active = false;
    bool m_hovered = false;
};

class ColorDotsWidget : public QWidget {
    Q_OBJECT
public:
    ColorDotsWidget(const QList<QColor> &colors, QWidget *parent = nullptr)
        : QWidget(parent), m_colors(colors) {
        setFixedSize(colors.size() * 14 + 4, 14);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        for (int i = 0; i < m_colors.size(); ++i) {
            p.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
            p.setBrush(m_colors[i]);
            p.drawEllipse(QRectF(2 + i * 14, 2, 10, 10));
        }
    }

private:
    QList<QColor> m_colors;
};

class ThemeCard : public QFrame {
    Q_OBJECT
public:
    ThemeCard(const QString &id, const QString &name, const QString &desc,
              const QString &previewPath, const QList<QColor> &swatches,
              const QColor &accent, bool active, QWidget *parent = nullptr)
        : QFrame(parent), m_id(id), m_active(active) {
        setObjectName(QStringLiteral("ThemeCard"));
        setCursor(Qt::PointingHandCursor);

        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(10, 10, 10, 10);
        lay->setSpacing(8);

        QPixmap pix(previewPath);
        m_canvas = new ThemePreviewCanvas(pix, accent, active, this);
        lay->addWidget(m_canvas);

        auto *metaRow = new QHBoxLayout();
        metaRow->setContentsMargins(2, 0, 2, 0);
        metaRow->setSpacing(6);

        auto *nameLbl = new QLabel(name, this);
        nameLbl->setObjectName(QStringLiteral("CardTitle"));
        metaRow->addWidget(nameLbl, 1);

        auto *dots = new ColorDotsWidget(swatches, this);
        metaRow->addWidget(dots, 0, Qt::AlignVCenter);
        lay->addLayout(metaRow);

        if (!desc.isEmpty()) {
            auto *dLbl = new QLabel(desc, this);
            dLbl->setObjectName(QStringLiteral("RowDesc"));
            dLbl->setWordWrap(true);
            dLbl->setMaximumHeight(32);
            lay->addWidget(dLbl);
        }
    }

    QString themeId() const { return m_id; }

signals:
    void clicked(const QString &themeId);

protected:
    void enterEvent(QEnterEvent *e) override {
        QFrame::enterEvent(e);
        if (m_canvas) m_canvas->setHovered(true);
    }
    void leaveEvent(QEvent *e) override {
        QFrame::leaveEvent(e);
        if (m_canvas) m_canvas->setHovered(false);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && rect().contains(e->pos())) {
            emit clicked(m_id);
        }
        QFrame::mouseReleaseEvent(e);
    }

private:
    QString m_id;
    bool m_active = false;
    ThemePreviewCanvas *m_canvas = nullptr;
};

inline QIcon makeStarFallNavIcon(int index, const QColor &normalColor, const QColor &activeColor) {
    auto render = [index](const QColor &col) -> QPixmap {
        const qreal dpr = 2.0;
        const int sz = 18;
        QPixmap pm(int(sz * dpr), int(sz * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);

        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(sz / 20.0, sz / 20.0);

        QPen pen(col, 1.55, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);

        switch (index) {
        case 0: { // Themes — 4-point StarFall sparkle
            QPainterPath star;
            star.moveTo(9.5, 2.5);
            star.quadTo(9.5, 9.5, 16.5, 9.5);
            star.quadTo(9.5, 9.5, 9.5, 16.5);
            star.quadTo(9.5, 9.5, 2.5, 9.5);
            star.quadTo(9.5, 9.5, 9.5, 2.5);
            p.drawPath(star);
            // Tiny companion star dot
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawEllipse(QPointF(16.0, 4.2), 1.15, 1.15);
            break;
        }
        case 1: { // Borders & Corners — rounded frame with subtle corner accent
            p.drawRoundedRect(QRectF(3.2, 3.2, 13.6, 13.6), 4.0, 4.0);
            p.drawLine(QPointF(7.0, 10.0), QPointF(13.0, 10.0));
            p.drawLine(QPointF(10.0, 7.0), QPointF(10.0, 13.0));
            break;
        }
        case 2: { // Panel & Blur — twin StarFall sliders
            p.drawLine(QPointF(2.8, 6.8), QPointF(6.2, 6.8));
            p.drawLine(QPointF(10.6, 6.8), QPointF(17.2, 6.8));
            p.drawEllipse(QPointF(8.4, 6.8), 2.2, 2.2);

            p.drawLine(QPointF(2.8, 13.2), QPointF(10.4, 13.2));
            p.drawLine(QPointF(14.8, 13.2), QPointF(17.2, 13.2));
            p.drawEllipse(QPointF(12.6, 13.2), 2.2, 2.2);
            break;
        }
        case 3: { // Bottom-Right Icons — minimal dock pill with right-aligned tray dots
            p.drawRoundedRect(QRectF(2.2, 6.2, 15.6, 7.6), 3.4, 3.4);
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawEllipse(QPointF(10.6, 10.0), 1.05, 1.05);
            p.drawEllipse(QPointF(13.2, 10.0), 1.05, 1.05);
            p.drawEllipse(QPointF(15.4, 10.0), 1.05, 1.05);
            break;
        }
        case 4: { // Terminal & Dolphin — minimal window with >_ prompt
            p.drawRoundedRect(QRectF(2.5, 3.6, 15.0, 12.8), 2.6, 2.6);
            p.drawLine(QPointF(6.2, 8.2), QPointF(8.8, 10.4));
            p.drawLine(QPointF(8.8, 10.4), QPointF(6.2, 12.6));
            p.drawLine(QPointF(10.8, 12.6), QPointF(13.8, 12.6));
            break;
        }
        case 5: { // Tiling & Animations — 3-pane tiled grid
            p.drawRoundedRect(QRectF(2.6, 3.0, 6.4, 14.0), 2.0, 2.0);
            p.drawRoundedRect(QRectF(11.0, 3.0, 6.4, 6.0), 2.0, 2.0);
            p.drawRoundedRect(QRectF(11.0, 11.0, 6.4, 6.0), 2.0, 2.0);
            break;
        }
        case 6: { // GameMode & Mouse — sleek minimal wireless mouse outline
            p.drawRoundedRect(QRectF(5.2, 2.4, 9.6, 15.2), 4.8, 4.8);
            p.drawLine(QPointF(10.0, 5.6), QPointF(10.0, 8.6));
            break;
        }
        case 7: { // Shortcuts — minimal keycap outline with star/command mark
            p.drawRoundedRect(QRectF(3.0, 3.4, 14.0, 13.2), 3.2, 3.2);
            p.drawRoundedRect(QRectF(7.6, 7.6, 4.8, 4.8), 1.4, 1.4);
            break;
        }
        default:
            break;
        }
        p.end();
        return pm;
    };

    QIcon icon;
    icon.addPixmap(render(normalColor), QIcon::Normal, QIcon::Off);
    icon.addPixmap(render(activeColor), QIcon::Normal, QIcon::On);
    icon.addPixmap(render(activeColor), QIcon::Active, QIcon::On);
    return icon;
}
