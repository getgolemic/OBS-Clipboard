/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "prompter.hpp"
#include "clipboard-dock.hpp"

#include <obs-module.h>

#include <QAbstractTextDocumentLayout>
#include <QBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QSlider>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QToolButton>
#include <QWheelEvent>

#include <algorithm>
#include <vector>
#include <cmath>

#define T(key) QString::fromUtf8(obs_module_text(key))

static const int PAD_LEFT = 26;
static const int PAD_RIGHT = 20;
static const int PROGRESS_H = 3;
static const int COUNT_FROM = 3;
static const int HIDE_AFTER_MS = 1800;

double countWords(const QString &text)
{
	double count = 0;
	bool inWord = false;
	for (char32_t c : text.toUcs4()) {
		const QChar::Script s = QChar::script(c);
		if (s == QChar::Script_Han || s == QChar::Script_Hiragana || s == QChar::Script_Katakana ||
		    s == QChar::Script_Thai) {
			count += 0.5;
			inWord = false;
		} else if (QChar::isSpace(c)) {
			inWord = false;
		} else if (!inWord && QChar::isLetterOrNumber(c)) {
			count += 1;
			inWord = true;
		}
	}
	return std::max(1.0, count);
}

struct Span {
	int pos, len;
	double size;
};

// Every run of text with its own format. Collected first, because changing
// formats while walking the fragments would change the fragments.
static std::vector<Span> spans(QTextDocument *doc, bool original)
{
	std::vector<Span> out;
	for (QTextBlock blk = doc->begin(); blk.isValid(); blk = blk.next()) {
		for (auto it = blk.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (!frag.isValid())
				continue;
			const QTextCharFormat f = frag.charFormat();
			double v = original ? (f.hasProperty(QTextFormat::FontPointSize) ? f.fontPointSize() : 0.0)
					    : f.property(QTextFormat::UserProperty).toDouble();
			out.push_back({frag.position(), frag.length(), v});
		}
	}
	return out;
}

enum class PIcon { Back, Top, Play, Pause };

static QIcon promptIcon(PIcon kind, const QColor &ink, qreal dpr)
{
	const int S = 16;
	QPixmap pm(QSize(S, S) * dpr);
	pm.setDevicePixelRatio(dpr);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	switch (kind) {
	case PIcon::Back:
		p.drawPolyline(QPolygonF({QPointF(9.5, 3), QPointF(4.5, 8), QPointF(9.5, 13)}));
		break;
	case PIcon::Top:
		p.drawLine(QPointF(3, 2.5), QPointF(13, 2.5));
		p.drawLine(QPointF(8, 14), QPointF(8, 6));
		p.drawPolyline(QPolygonF({QPointF(4.5, 9.3), QPointF(8, 5.8), QPointF(11.5, 9.3)}));
		break;
	case PIcon::Play: {
		p.setPen(Qt::NoPen);
		p.setBrush(ink);
		p.drawPolygon(QPolygonF({QPointF(4.5, 2.8), QPointF(4.5, 13.2), QPointF(13, 8)}));
		break;
	}
	case PIcon::Pause:
		p.setPen(Qt::NoPen);
		p.setBrush(ink);
		p.drawRect(QRectF(4, 3, 2.5, 10));
		p.drawRect(QRectF(9.5, 3, 2.5, 10));
		break;
	}
	p.end();
	return QIcon(pm);
}

static QToolButton *barButton(QWidget *parent, const QString &tip)
{
	auto *b = new QToolButton(parent);
	b->setToolTip(tip);
	b->setAccessibleName(tip);
	b->setAutoRaise(true);
	b->setFocusPolicy(Qt::NoFocus);
	return b;
}

PrompterView::PrompterView(QWidget *parent) : QWidget(parent)
{
	setObjectName("ClipboardPrompter");
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setAttribute(Qt::WA_OpaquePaintEvent);

	frameTimer.setTimerType(Qt::PreciseTimer);
	frameTimer.setInterval(16);
	connect(&frameTimer, &QTimer::timeout, this, &PrompterView::tick);
	countTimer.setInterval(1000);
	connect(&countTimer, &QTimer::timeout, this, [this]() {
		if (--countdown < 1)
			roll();
		else
			update();
	});
	idleTimer.setSingleShot(true);
	idleTimer.setInterval(HIDE_AFTER_MS);
	connect(&idleTimer, &QTimer::timeout, this, [this]() {
		if (running) {
			bar->hide();
			update();
		}
	});
	toastTimer.setSingleShot(true);
	toastTimer.setInterval(900);
	connect(&toastTimer, &QTimer::timeout, this, [this]() {
		toastText.clear();
		update();
	});

	// The bar lies over the text, so showing or hiding it never moves the text.
	bar = new QWidget(this);
	bar->setObjectName("ClipboardPrompterBar");
	bar->setAutoFillBackground(true);
	bar->setMouseTracking(true);

	exitButton = barButton(bar, T("ClipboardDock.Prompter.Back"));
	topButton = barButton(bar, T("ClipboardDock.Prompter.Top"));
	playButton = barButton(bar, T("ClipboardDock.Prompter.PlayPause"));
	smallerButton = barButton(bar, T("ClipboardDock.Prompter.Smaller"));
	smallerButton->setText(QStringLiteral("A\u2212"));
	biggerButton = barButton(bar, T("ClipboardDock.Prompter.Bigger"));
	biggerButton->setText(QStringLiteral("A+"));
	QFont small = smallerButton->font();
	small.setPointSizeF(std::max(6.0, small.pointSizeF() - 1));
	smallerButton->setFont(small);
	QFont big = biggerButton->font();
	big.setPointSizeF(big.pointSizeF() + 1.5);
	biggerButton->setFont(big);

	slider = new QSlider(Qt::Horizontal, bar);
	slider->setRange(MIN_WPM, MAX_WPM);
	slider->setSingleStep(5);
	slider->setPageStep(20);
	slider->setFocusPolicy(Qt::NoFocus);
	slider->setToolTip(T("ClipboardDock.Prompter.Speed"));
	slider->setAccessibleName(T("ClipboardDock.Prompter.Speed"));
	slider->setMinimumWidth(40);
	speedLabel = new QLabel(bar);
	leftLabel = new QLabel(bar);

	auto *rowA = new QWidget(bar);
	auto *a = new QHBoxLayout(rowA);
	a->setContentsMargins(0, 0, 0, 0);
	a->setSpacing(2);
	a->addWidget(exitButton);
	a->addWidget(topButton);
	a->addWidget(playButton);
	a->addSpacing(6);
	a->addWidget(smallerButton);
	a->addWidget(biggerButton);
	a->addStretch(1);
	a->addWidget(leftLabel);

	auto *rowB = new QWidget(bar);
	auto *b = new QHBoxLayout(rowB);
	b->setContentsMargins(0, 0, 0, 0);
	b->setSpacing(6);
	b->addWidget(slider, 1);
	b->addWidget(speedLabel);

	barLayout = new QBoxLayout(QBoxLayout::LeftToRight, bar);
	barLayout->setContentsMargins(8, 6, 8, 6);
	barLayout->setSpacing(4);
	barLayout->addWidget(rowA, 1);
	barLayout->addWidget(rowB, 1);

	connect(exitButton, &QToolButton::clicked, this, [this]() { emit exitRequested(); });
	connect(topButton, &QToolButton::clicked, this, &PrompterView::backToTop);
	connect(playButton, &QToolButton::clicked, this, &PrompterView::togglePlay);
	connect(smallerButton, &QToolButton::clicked, this, [this]() { changeTextSize(-2); });
	connect(biggerButton, &QToolButton::clicked, this, [this]() { changeTextSize(2); });
	connect(slider, &QSlider::valueChanged, this, [this](int v) { setSpeed(v); });

	refreshIcons();
}

double PrompterView::scale() const
{
	return baseSize > 0 ? size / baseSize : 1.0;
}

void PrompterView::open(const QString &html, const QFont &baseFont, int speedWpm, int textSize)
{
	stop();
	wpm = std::clamp(speedWpm, MIN_WPM, MAX_WPM);
	size = std::clamp(textSize, MIN_SIZE, MAX_SIZE);
	baseSize = baseFont.pointSizeF() > 0 ? baseFont.pointSizeF() : 10;

	// A private copy that can never load files (same protection as the note).
	delete doc;
	auto *copy = new SafeDocument(this);
	copy->documentLayout()->registerHandler(QTextFormat::ImageObject, new NoImageHandler(copy));
	copy->setUndoRedoEnabled(false);
	copy->setDocumentMargin(0);
	copy->setDefaultFont(baseFont);
	copy->setHtml(html);
	doc = copy;
	words = countWords(doc->toPlainText());
	// Remember the note's own sizes once, so text size changes always scale
	// from the original and never drift.
	{
		QTextCursor c(doc);
		c.beginEditBlock();
		for (const Span &sp : spans(doc, true)) {
			QTextCharFormat mark;
			mark.setProperty(QTextFormat::UserProperty, sp.size);
			c.setPosition(sp.pos);
			c.setPosition(sp.pos + sp.len, QTextCursor::KeepAnchor);
			c.mergeCharFormat(mark);
		}
		c.endEditBlock();
	}
	appliedSize = 0;

	pos = 0;
	measure();
	updateBar();
	bar->show();
	setFocus(Qt::OtherFocusReason);
	play();
}

void PrompterView::close()
{
	stop();
	toastText.clear();
	delete doc;
	doc = nullptr;
}

void PrompterView::measure()
{
	if (!doc)
		return;
	// Apply the prompter text size: the note's default font and every size
	// the note set are scaled by the same amount, so headings stay bigger.
	const double k = scale();
	QFont f = doc->defaultFont();
	f.setPointSizeF(size);
	if (doc->defaultFont() != f) {
		doc->setDefaultFont(f);
	}
	if (appliedSize != size) {
		QTextCursor c(doc);
		c.beginEditBlock();
		for (const Span &sp : spans(doc, false)) {
			if (sp.size <= 0)
				continue;
			QTextCharFormat sz;
			sz.setFontPointSize(sp.size * k);
			c.setPosition(sp.pos);
			c.setPosition(sp.pos + sp.len, QTextCursor::KeepAnchor);
			c.mergeCharFormat(sz);
		}
		c.endEditBlock();
		appliedSize = size;
	}

	doc->setTextWidth(std::max(40, width() - PAD_LEFT - PAD_RIGHT));
	lineH = QFontMetricsF(f, this).lineSpacing();
	readY = std::max(lineH / 2 + 6, height() * 0.3);
	dist = std::max(0.0, doc->size().height() - lineH);
	update();
}

void PrompterView::layoutBar()
{
	const bool narrow = width() < 420;
	barLayout->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
	updateBar();
	barLayout->activate();
	const int h = bar->sizeHint().height();
	bar->setGeometry(0, height() - PROGRESS_H - h, width(), h);
}

void PrompterView::updateBar()
{
	{
		QSignalBlocker block(slider);
		slider->setValue(wpm);
	}
	const QString full = T("ClipboardDock.Prompter.Wpm").arg(wpm);
	speedLabel->setText(width() < 250 ? QString::number(wpm) : full);
	speedLabel->setToolTip(full);
	const int secs = int(std::ceil((1 - pos) * words / wpm * 60));
	const QString time = QStringLiteral("%1:%2").arg(secs / 60).arg(secs % 60, 2, 10, QLatin1Char('0'));
	const QString left = T("ClipboardDock.Prompter.Left").arg(time);
	if (leftLabel->text() != left)
		leftLabel->setText(left);
	playButton->setIcon(promptIcon(running || countdown ? PIcon::Pause : PIcon::Play,
				       palette().color(QPalette::ButtonText), devicePixelRatioF()));
}

void PrompterView::refreshIcons()
{
	const QColor ink = palette().color(QPalette::ButtonText);
	const qreal dpr = devicePixelRatioF();
	exitButton->setIcon(promptIcon(PIcon::Back, ink, dpr));
	topButton->setIcon(promptIcon(PIcon::Top, ink, dpr));
	QPalette bp = bar->palette();
	const QColor base = palette().color(QPalette::Window);
	bp.setColor(QPalette::Window, base.lightness() < 128 ? base.darker(115) : base.darker(106));
	bar->setPalette(bp);
	updateBar();
}

void PrompterView::play()
{
	if (running || countdown)
		return;
	if (pos >= 1)
		pos = 0;
	if (pos > 0) {
		roll();
		return;
	}
	// From the top: a short countdown to get ready. Click to skip it.
	countdown = COUNT_FROM;
	countTimer.start();
	updateBar();
	wake();
	update();
}

void PrompterView::roll()
{
	countTimer.stop();
	countdown = 0;
	running = true;
	clock.start();
	lastTick = 0;
	frameTimer.start();
	updateBar();
	wake();
	update();
}

void PrompterView::stop()
{
	countTimer.stop();
	frameTimer.stop();
	countdown = 0;
	running = false;
	dragging = false;
	idleTimer.stop();
	if (bar)
		bar->show();
	updateBar();
	update();
}

void PrompterView::pause()
{
	stop();
}

void PrompterView::togglePlay()
{
	if (running || countdown)
		pause();
	else
		play();
}

void PrompterView::backToTop()
{
	const bool was = running || countdown;
	stop();
	pos = 0;
	if (was)
		play();
	update();
}

void PrompterView::setSpeed(int v)
{
	v = std::clamp((v + 2) / 5 * 5, MIN_WPM, MAX_WPM);
	if (v == wpm)
		return;
	wpm = v;
	const bool hidden = !bar->isVisible();
	updateBar();
	if (hidden)
		toast(T("ClipboardDock.Prompter.Wpm").arg(wpm));
	emit speedChanged(wpm);
}

void PrompterView::changeSpeed(int delta)
{
	setSpeed(wpm + delta);
}

void PrompterView::changeTextSize(int delta)
{
	const int v = std::clamp(size + delta, MIN_SIZE, MAX_SIZE);
	if (v == size)
		return;
	size = v;
	measure();
	emit textSizeChanged(size);
}

void PrompterView::tick()
{
	if (!running)
		return;
	const qint64 now = clock.elapsed();
	const qint64 gap = now - lastTick;
	if (lastTick > 0 && frames > 0)
		worstGapMs = std::max(worstGapMs, gap);
	// Cap one step at 100 ms, so a stall never jumps the text.
	const double dt = std::min(0.1, gap / 1000.0);
	lastTick = now;
	pos = std::min(1.0, pos + dt * wpm / 60.0 / words);
	frames++;
	if (pos >= 1) {
		stop();
		toast(T("ClipboardDock.Prompter.End"));
		return;
	}
	updateBar();
	update();
}

void PrompterView::wake()
{
	idleTimer.stop();
	if (!bar->isVisible()) {
		bar->show();
		update();
	}
	if (running)
		idleTimer.start();
}

void PrompterView::toast(const QString &text)
{
	toastText = text;
	toastTimer.start();
	update();
}

void PrompterView::paintEvent(QPaintEvent *)
{
	QElapsedTimer t;
	t.start();
	QPainter p(this);
	const QColor bg = palette().color(QPalette::Base);
	const QColor ink = palette().color(QPalette::Text);
	const QColor accent = palette().color(QPalette::Highlight);
	p.fillRect(rect(), bg);

	const double top = readY - lineH / 2 - pos * dist;
	if (doc) {
		p.save();
		p.translate(PAD_LEFT, top);
		QAbstractTextDocumentLayout::PaintContext ctx;
		ctx.palette = palette();
		ctx.palette.setColor(QPalette::Text, ink);
		ctx.clip = QRectF(0, -top, width(), height());
		doc->documentLayout()->draw(&p, ctx);
		p.restore();
	}

	// Lines you are not reading fade, about two lines stay bright.
	const double h = std::max(1, height());
	const double a = readY - lineH * 0.8, b = readY + lineH * 1.5;
	QColor fade = bg;
	fade.setAlphaF(0.68f);
	QColor clear = bg;
	clear.setAlphaF(0.0f);
	QLinearGradient g(0, 0, 0, h);
	g.setColorAt(0, fade);
	g.setColorAt(std::clamp((a - 10) / h, 0.0, 1.0), fade);
	g.setColorAt(std::clamp(a / h, 0.0, 1.0), clear);
	g.setColorAt(std::clamp(b / h, 0.0, 1.0), clear);
	g.setColorAt(std::clamp((b + 14) / h, 0.0, 1.0), fade);
	g.setColorAt(1, fade);
	p.fillRect(rect(), g);

	// Reading line marker.
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(accent);
	p.drawPolygon(QPolygonF({QPointF(6, readY - 8), QPointF(17, readY), QPointF(6, readY + 8)}));

	// Progress along the bottom edge.
	p.fillRect(QRectF(0, height() - PROGRESS_H, width() * pos, PROGRESS_H), accent);

	if (!toastText.isEmpty()) {
		QFont f = font();
		f.setPointSizeF(f.pointSizeF() * 1.15);
		f.setBold(true);
		p.setFont(f);
		const QFontMetrics fm(f);
		const QRect r(width() - 8 - fm.horizontalAdvance(toastText) - 20, 8, fm.horizontalAdvance(toastText) + 20,
			      fm.height() + 8);
		p.setBrush(accent);
		p.drawRoundedRect(r, 4, 4);
		p.setPen(palette().color(QPalette::HighlightedText));
		p.drawText(r, Qt::AlignCenter, toastText);
	}

	if (countdown > 0) {
		QColor cover = bg;
		cover.setAlphaF(0.86f);
		p.fillRect(rect(), cover);
		QFont f = font();
		f.setBold(true);
		f.setPixelSize(std::clamp(int(height() * 0.5), 12, 120));
		p.setFont(f);
		p.setPen(ink);
		p.drawText(rect(), Qt::AlignCenter, QString::number(countdown));
	}
	worstPaintUs = std::max(worstPaintUs, t.nsecsElapsed() / 1000);
}

void PrompterView::resizeEvent(QResizeEvent *)
{
	measure();
	layoutBar();
}

void PrompterView::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange ||
	    event->type() == QEvent::DevicePixelRatioChange) {
		refreshIcons();
		update();
	}
	if (event->type() == QEvent::FontChange)
		layoutBar();
}

void PrompterView::mousePressEvent(QMouseEvent *event)
{
	wake();
	setFocus(Qt::MouseFocusReason);
	if (event->button() != Qt::LeftButton)
		return;
	if (countdown) {
		roll();
		return;
	}
	dragging = true;
	dragY = event->position().y();
}

void PrompterView::mouseMoveEvent(QMouseEvent *event)
{
	wake();
	if (!dragging || dist <= 0)
		return;
	const double y = event->position().y();
	pos = std::clamp(pos - (y - dragY) / dist, 0.0, 1.0);
	dragY = y;
	updateBar();
	update();
}

void PrompterView::mouseReleaseEvent(QMouseEvent *)
{
	dragging = false;
}

void PrompterView::wheelEvent(QWheelEvent *event)
{
	event->accept();
	const int d = event->angleDelta().y();
	if (!running) {
		// Paused: the wheel scrolls the text.
		if (countdown || dist <= 0)
			return;
		pos = std::clamp(pos - d / 120.0 * lineH * 1.5 / dist, 0.0, 1.0);
		updateBar();
		update();
		return;
	}
	// Rolling: the wheel changes the speed, up is faster.
	wheelAccum += d;
	const int notches = wheelAccum / 120;
	if (notches) {
		wheelAccum -= notches * 120;
		changeSpeed(std::clamp(notches, -2, 2) * 5);
	}
}

void PrompterView::keyPressEvent(QKeyEvent *event)
{
	if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
		QWidget::keyPressEvent(event);
		return;
	}
	switch (event->key()) {
	case Qt::Key_Space:
		if (!event->isAutoRepeat())
			togglePlay();
		break;
	case Qt::Key_Up:
		changeSpeed(5);
		break;
	case Qt::Key_Down:
		changeSpeed(-5);
		break;
	case Qt::Key_Home:
		backToTop();
		break;
	case Qt::Key_Escape:
		emit exitRequested();
		break;
	default:
		QWidget::keyPressEvent(event);
		return;
	}
	event->accept();
}
