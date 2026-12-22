/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

class QBoxLayout;
class QLabel;
class QSlider;
class QTextDocument;
class QToolButton;
struct SelfTest;

// Counts words the way a reader paces them: Chinese, Japanese and Thai
// characters count as half a word each, everything else by whitespace.
double countWords(const QString &text);

// Scrolls a read-only copy of a note in big text at a pace in words per
// minute. Position is progress through the note (0 to 1), so resizing the
// dock or changing the text size never changes the pace or the place.
// The note itself is never touched.
class PrompterView : public QWidget {
	Q_OBJECT

public:
	static constexpr int MIN_WPM = 60;
	static constexpr int MAX_WPM = 260;
	static constexpr int DEFAULT_WPM = 140;
	static constexpr int MIN_SIZE = 14;
	static constexpr int MAX_SIZE = 72;
	static constexpr int DEFAULT_SIZE = 26;

	explicit PrompterView(QWidget *parent = nullptr);

	// Shows the note (sanitized HTML) from the top and starts the countdown.
	void open(const QString &html, const QFont &baseFont, int wpm, int textSize);
	void close();

	void togglePlay();
	void play();
	void pause();
	void backToTop();
	void changeSpeed(int delta);
	void setSpeed(int wpm);
	void changeTextSize(int delta);

	bool rolling() const { return running; }
	bool countingDown() const { return countdown > 0; }
	int speed() const { return wpm; }
	int textSize() const { return size; }
	double progress() const { return pos; }

signals:
	void exitRequested();
	void speedChanged(int wpm);
	void textSizeChanged(int size);

protected:
	friend struct SelfTest;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void changeEvent(QEvent *event) override;

private:
	void tick();
	void roll();
	void stop();
	void measure();
	void layoutBar();
	void updateBar();
	void wake();
	void toast(const QString &text);
	void refreshIcons();
	double scale() const;

	QTextDocument *doc = nullptr;
	double baseSize = 10;
	double words = 1;
	int wpm = DEFAULT_WPM;
	int size = DEFAULT_SIZE;
	int appliedSize = 0;

	double pos = 0;
	bool running = false;
	int countdown = 0;
	double lineH = 40;
	double readY = 60;
	double dist = 0;
	bool dragging = false;
	double dragY = 0;
	int wheelAccum = 0;

	QTimer frameTimer;
	QTimer countTimer;
	QTimer idleTimer;
	QTimer toastTimer;
	QElapsedTimer clock;
	qint64 lastTick = 0;
	QString toastText;

	QWidget *bar = nullptr;
	QBoxLayout *barLayout = nullptr;
	QToolButton *exitButton = nullptr;
	QToolButton *topButton = nullptr;
	QToolButton *playButton = nullptr;
	QToolButton *smallerButton = nullptr;
	QToolButton *biggerButton = nullptr;
	QSlider *slider = nullptr;
	QLabel *speedLabel = nullptr;
	QLabel *leftLabel = nullptr;

	// Smoothness numbers for the self test.
	int frames = 0;
	qint64 worstGapMs = 0;
	qint64 worstPaintUs = 0;
};
