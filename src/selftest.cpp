/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later

Test-only code. Built only with -DENABLE_SELFTEST=ON and run only when the
CLIPBOARD_SELFTEST environment variable names a folder for its screenshots.
It drives the dock inside a real OBS the way a person would (float, dock,
close, reopen, resize, paste huge text, switch notes), logs timings, then
closes OBS so the normal shutdown path runs too. Release builds leave it out.
*/

#include "selftest.hpp"
#include "clipboard-dock.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QMimeData>
#include <QPalette>
#include <QPointer>
#include <QSpinBox>
#include <QTimer>

static QPointer<ClipboardDock> target;
static QString outDir;
static int failures = 0;

#define LOG(...) obs_log(LOG_INFO, "[selftest] " __VA_ARGS__)

static void check(bool ok, const char *what)
{
	if (!ok)
		failures++;
	obs_log(ok ? LOG_INFO : LOG_WARNING, "[selftest] %s: %s", ok ? "PASS" : "FAIL", what);
}

static void pump(int ms = 50)
{
	QElapsedTimer t;
	t.start();
	while (t.elapsed() < ms)
		QApplication::processEvents(QEventLoop::AllEvents, 10);
}

static void shot(QWidget *w, const QString &name)
{
	pump(100);
	w->grab().save(QDir(outDir).filePath(name + ".png"));
}

static QDockWidget *dockOf(QWidget *w)
{
	for (QWidget *p = w; p; p = p->parentWidget())
		if (auto *d = qobject_cast<QDockWidget *>(p))
			return d;
	return nullptr;
}

static QString makeText(qint64 bytes)
{
	const QString line = QStringLiteral("Sponsor read line with words, accents \u00e9\u00e0, emoji \U0001F600, to fill it up.\n");
	QString s;
	s.reserve(bytes + line.size());
	while (s.size() < bytes)
		s += line;
	return s;
}

void SelfTest::run(ClipboardDock *d)
{
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	QDockWidget *dw = dockOf(d);
	check(dw != nullptr, "dock widget is wrapped in an OBS dock");
	if (!dw)
		return;

	dw->show();
	dw->raise();
	shot(main, "main-window");
	shot(d, "dock-docked");

	// Float and re-dock, resizing while floating.
	for (int i = 0; i < 10; i++) {
		dw->setFloating(true);
		pump(30);
		dw->resize(i % 2 ? 900 : 220, i % 2 ? 700 : 140);
		pump(30);
		if (i == 0)
			shot(dw, "dock-floating-small");
		if (i == 1)
			shot(dw, "dock-floating-large");
		dw->setFloating(false);
		pump(30);
	}
	check(!dw->isFloating() && dw->widget() == d, "10 float/dock cycles, dock back in place");

	// Close and reopen, the way the X button and the Docks menu do.
	for (int i = 0; i < 10; i++) {
		if (i % 2)
			dw->close();
		else
			dw->toggleViewAction()->trigger();
		pump(20);
		check(!dw->isVisible(), "dock hidden after close");
		dw->toggleViewAction()->trigger();
		pump(20);
	}
	check(dw->isVisible() && target, "10 close/reopen cycles, dock visible and alive");

	// Huge pastes. Start from the first note so switching away and back is real.
	d->noteSelect->setCurrentIndex(0);
	pump();
	d->editor->askBeforeLargePaste = false;
	const qint64 sizes[] = {100 * 1024, 1024 * 1024, 10 * 1024 * 1024};
	for (qint64 size : sizes) {
		d->editor->clear();
		pump();
		QMimeData mime;
		QString text = makeText(size);
		mime.setText(text);
		mime.setHtml(QStringLiteral("<b style='color:red'>rich</b>"));
		QElapsedTimer t;
		t.start();
		d->editor->insertFromMimeData(&mime);
		qint64 pasteMs = t.elapsed();
		pump();
		bool same = d->editor->toPlainText() == text.chopped(1) || d->editor->toPlainText() == text;
		t.restart();
		d->save();
		qint64 saveMs = t.elapsed();
		t.restart();
		d->noteSelect->setCurrentIndex(1);
		pump();
		d->noteSelect->setCurrentIndex(0);
		pump();
		qint64 switchMs = t.elapsed();
		obs_log(LOG_INFO, "[selftest] paste %lld KB: paste %lld ms, save %lld ms, switch away and back %lld ms",
			(long long)(size / 1024), (long long)pasteMs, (long long)saveMs, (long long)switchMs);
		check(same, "pasted text kept exactly, as plain text");
		check(d->editor->toPlainText().size() >= text.size() - 1, "pasted text still there after switching notes");
	}

	// Format the whole huge note at once (font size), as a user would before a read.
	{
		QElapsedTimer t;
		t.start();
		d->sizeSelect->setValue(28);
		pump();
		LOG("resize font of 10 MB note: %lld ms", (long long)t.elapsed());
	}
	shot(d, "dock-big-note");

	// HTML-only paste (no plain text in the clipboard) must not crash.
	{
		d->editor->clear();
		QMimeData mime;
		mime.setHtml(QStringLiteral("<p><b>bold</b> <span style='color:#00ff00'>green</span></p>"));
		d->editor->insertFromMimeData(&mime);
		pump();
		check(d->editor->toPlainText().contains("bold"), "html-only paste inserted text");
	}

	// Live restyle, the way OBS swaps the app stylesheet and palette when the
	// theme changes in Settings: the dock must follow and not crash.
	{
		const QString css = qApp->styleSheet();
		const QPalette pal = qApp->palette();
		for (int i = 0; i < 5; i++) {
			qApp->setStyleSheet(QString());
			QPalette other = pal;
			other.setColor(QPalette::Base, QColor(255, 250, 230));
			other.setColor(QPalette::Text, QColor(20, 20, 20));
			qApp->setPalette(other);
			pump(30);
			if (i == 0)
				shot(d, "dock-live-restyled");
			qApp->setPalette(pal);
			qApp->setStyleSheet(css);
			pump(30);
		}
		check(target && qApp->styleSheet() == css, "5 live theme swaps, dock alive and style restored");
	}

	// Leave a small readable note for the next start.
	d->editor->setHtml(QStringLiteral(
		"<p><b>Tonight's sponsor</b></p><p>Use code <span style='color:#e0a000'>KEYSTAR</span> for 10% off.</p>"));
	d->save();
	shot(d, "dock-final");

	LOG("finished with %d failure(s)", failures);
	QTimer::singleShot(300, main, &QWidget::close);
}

static void on_event(enum obs_frontend_event event, void *)
{
	if (event != OBS_FRONTEND_EVENT_FINISHED_LOADING)
		return;
	QTimer::singleShot(1500, []() {
		if (target)
			SelfTest::run(target);
	});
}

void selftest_start(ClipboardDock *dock)
{
	outDir = qEnvironmentVariable("CLIPBOARD_SELFTEST");
	if (outDir.isEmpty())
		return;
	QDir().mkpath(outDir);
	target = dock;
	LOG("armed, screenshots go to %s", outDir.toUtf8().constData());
	obs_frontend_add_event_callback(on_event, nullptr);
}

void selftest_stop()
{
	if (!outDir.isEmpty())
		obs_frontend_remove_event_callback(on_event, nullptr);
}
