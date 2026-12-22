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
#include "prompter.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QImage>
#include <QTextDocument>
#include <QTextEdit>
#include <QUrl>
#include <QMainWindow>
#include <QMimeData>
#include <QPalette>
#include <QPointer>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QSlider>
#include <QLabel>
#include <QStackedLayout>
#include <QPainter>
#include <QFile>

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

// True only if the document holds real image data for this URL (an empty
// placeholder means loading was blocked).
static bool resourceLoaded(QTextDocument *doc, const QUrl &url)
{
	const QVariant v = doc->resource(QTextDocument::ImageResource, url);
	if (!v.isValid())
		return false;
	if (v.typeId() == QMetaType::QByteArray)
		return !v.toByteArray().isEmpty();
	return true;
}

// Counts pure red pixels on screen: the probe image is a red square.
static int redPixels(QWidget *w)
{
	const QImage g = w->grab().toImage();
	int n = 0;
	for (int y = 0; y < g.height(); y++)
		for (int x = 0; x < g.width(); x++) {
			QColor c = g.pixelColor(x, y);
			if (c.red() > 220 && c.green() < 30 && c.blue() < 30)
				n++;
		}
	return n;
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

	if (qEnvironmentVariableIsSet("CLIPBOARD_SELFTEST_HIDE")) {
		// Keep the test OBS off the person's screen; grabs still render.
		main->setWindowOpacity(0.0);
	}
	dw->show();
	dw->raise();
	if (qEnvironmentVariableIsSet("CLIPBOARD_SELFTEST_PROMPTER")) {
		prompter(d, dw, main);
		LOG("finished with %d failure(s)", failures);
		QTimer::singleShot(300, main, &QWidget::close);
		return;
	}
	obs_log(LOG_INFO, "[selftest] language %s: copy=\"%s\" placeholder=\"%s\" title=\"%s\" rtl=%d", obs_get_locale(),
		d->copyButton->text().toUtf8().constData(), d->editor->placeholderText().toUtf8().constData(),
		dw->windowTitle().toUtf8().constData(), d->isRightToLeft() ? 1 : 0);
	shot(main, "main-window");
	shot(d, "dock-docked");
	{
		// Toolbar: drawn icons, no menu arrows overlaid, alignment icon follows the text.
		for (QToolButton *b : {d->renameButton, d->colorButton, d->alignButton, d->clearButton}) {
			check(!b->icon().isNull(), "toolbar button has an icon");
			check(b->popupMode() == QToolButton::DelayedPopup && b->menu() == nullptr,
			      "toolbar button has no menu arrow");
		}
		d->showNote(0);
		QTextCursor c(d->editor->document());
		QTextBlockFormat bf;
		bf.setAlignment(Qt::AlignHCenter);
		c.mergeBlockFormat(bf);
		d->editor->setTextCursor(c);
		d->syncToolbar();
		check(d->shownAlign == Qt::AlignHCenter, "align icon follows centred text");
		QTextCharFormat cf;
		cf.setForeground(QColor(200, 30, 30));
		QTextCursor all(d->editor->document());
		all.select(QTextCursor::Document);
		all.mergeCharFormat(cf);
		d->editor->setTextCursor(c);
		d->syncToolbar();
		check(d->shownColor == QColor(200, 30, 30), "colour icon follows text colour");
		QPixmap row = d->grab(QRect(QPoint(0, 0), QSize(d->width(), d->alignButton->mapTo(d, QPoint(0, d->alignButton->height())).y() + 4)));
		row.save(QDir(outDir).filePath("toolbar.png"));
		d->clearFormatting();
		check(d->shownAlign == Qt::AlignLeft && !d->shownColor.isValid(), "clear formatting resets icons");
		check(!d->deleteButton->icon().isNull(), "delete button has a bin icon");
		d->setLocked(true);
		check(d->lockButton->styleSheet().contains("#d32f2f"), "locked button is red");
		d->grab(QRect(QPoint(0, 0), QSize(d->width(), d->alignButton->mapTo(d, QPoint(0, d->alignButton->height())).y() + 4)))
			.save(QDir(outDir).filePath("toolbar-locked.png"));
		d->setLocked(false);
		check(d->lockButton->styleSheet().isEmpty(), "unlocked button follows the theme");
	}
	if (qEnvironmentVariableIsSet("CLIPBOARD_SELFTEST_QUICK")) {
		LOG("finished with %d failure(s)", failures);
		QTimer::singleShot(300, main, &QWidget::close);
		return;
	}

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

	// Security: rich text in a note or a paste must never make OBS open files
	// (a \\server\share path there would also leak the Windows login hash).
	{
		const QString probe = QDir(outDir).filePath("probe.png");
		QImage img(40, 40, QImage::Format_ARGB32);
		img.fill(Qt::red);
		img.save(probe);
		const QUrl fileUrl = QUrl::fromLocalFile(probe);
		const QString html = QStringLiteral("<p>x<img src=\"%1\"><img src=\"%2\"></p>")
					     .arg(fileUrl.toString(), probe);
		// Control: a stock Qt text box does load and show it, so the probe works.
		{
			QTextEdit plain;
			plain.resize(200, 100);
			plain.setHtml(html);
			plain.show();
			pump(150);
			int red = redPixels(plain.viewport());
			obs_log(LOG_INFO, "[selftest] control: stock Qt text box shows %d red pixels", red);
			check(red > 0, "control: stock Qt would load the local image (probe is valid)");
		}

		d->editor->setHtml(html);
		pump(100);
		d->editor->grab();
		bool loaded = resourceLoaded(d->editor->document(), fileUrl) ||
			      resourceLoaded(d->editor->document(), QUrl(probe));
		obs_log(LOG_INFO, "[selftest] red pixels shown for note image: %d", redPixels(d->editor->viewport()));
		check(!loaded && redPixels(d->editor->viewport()) == 0, "a note's <img> pointing at a local file is not loaded");

		const QString bg = QStringLiteral("<body background=\"%1\"><p style=\"background-image:url('%1')\">y</p>"
						  "<table background=\"%1\"><tr><td>z</td></tr></table></body>").arg(probe);
		const QString clean = sanitizeNoteHtml(html + bg);
		if (clean.contains("<img") || clean.contains("probe.png")) {
			for (const QString &line : clean.split('\n'))
				if (line.contains("probe.png") || line.contains("<img"))
					obs_log(LOG_INFO, "[selftest] left in: %s", line.toUtf8().constData());
		}
		check(!clean.contains("<img") && !clean.contains("probe.png"), "saved notes are stripped of images and backgrounds");
		d->editor->setHtml(clean);
		pump(100);
		check(redPixels(d->editor->viewport()) == 0, "stripped note shows nothing from the local file");

		d->editor->clear();
		QMimeData mime;
		mime.setHtml(html);
		d->editor->insertFromMimeData(&mime);
		pump(100);
		d->editor->grab();
		loaded = resourceLoaded(d->editor->document(), fileUrl) ||
			 resourceLoaded(d->editor->document(), QUrl(probe));
		check(!loaded, "pasted html with <img> pointing at a local file is not loaded");
		check(!d->editor->toHtml().contains("<img"), "pasted html keeps no images");

		d->editor->clear();
		QMimeData files;
		files.setUrls({fileUrl});
		if (d->editor->canInsertFromMimeData(&files))
			d->editor->insertFromMimeData(&files);
		pump();
		check(!d->editor->toHtml().contains("<img") && d->editor->toPlainText().size() < 1000,
		      "dropping a file adds at most its name, never its contents");
		d->editor->clear();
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

// Long script: a heading, a coloured bold line, then many plain paragraphs.
static QString longScript(int paragraphs)
{
	QString h = QStringLiteral("<p><span style='font-size:20pt; font-weight:700; color:#e8a200'>Stream intro</span></p>"
				   "<p><b>Quick thing before we start.</b> This part is sponsored by Mossback.</p>");
	for (int i = 0; i < paragraphs; i++)
		h += QStringLiteral("<p>Paragraph %1. Hey, welcome in! Grab a drink and get comfy, because tonight is a long "
				    "one and we are doing ranked until ten.</p>")
			     .arg(i + 1);
	return h;
}

static QImage stack(const QList<QImage> &imgs)
{
	int w = 0, h = 0;
	for (const QImage &i : imgs) {
		w = std::max(w, i.width());
		h += i.height() + 6;
	}
	QImage out(w, h, QImage::Format_ARGB32);
	out.fill(QColor(128, 128, 128));
	QPainter p(&out);
	int y = 0;
	for (const QImage &i : imgs) {
		p.drawImage(0, y, i);
		y += i.height() + 6;
	}
	return out;
}

void SelfTest::prompter(ClipboardDock *d, QDockWidget *dw, QMainWindow *main)
{
	Q_UNUSED(main);
	PrompterView *pv = d->prompter;
	const QString mode = qEnvironmentVariable("CLIPBOARD_SELFTEST_PROMPTER");

	// Hotkeys: registered, and a binding saved last run comes back.
	bool allIds = true;
	for (obs_hotkey_id id : d->hotkeys)
		allIds = allIds && id != OBS_INVALID_HOTKEY_ID;
	check(allIds, "4 prompter hotkeys registered");
	auto bindingJson = [&](int i) {
		obs_data_array_t *a = obs_hotkey_save(d->hotkeys[i]);
		obs_data_t *wrap = obs_data_create();
		obs_data_set_array(wrap, "b", a);
		QString j = QString::fromUtf8(obs_data_get_json(wrap));
		obs_data_release(wrap);
		obs_data_array_release(a);
		return j;
	};
	if (mode == "hotkey-check") {
		check(bindingJson(ClipboardDock::HotkeyFaster).contains("OBS_KEY_F13"),
		      "hotkey binding restored after restart");
		check(d->notes.size() > 0 && d->notes[0].wpm == 175, "speed per note restored after restart");
		check(d->prompterSize == 34, "prompter text size restored after restart");
		return;
	}
	check(bindingJson(ClipboardDock::HotkeyPlayPause).indexOf("OBS_KEY_") < 0, "hotkeys have no default keys");

	// Older notes file (no speed saved): every note gets the default.
	bool allDefault = true;
	for (const Note &n : d->notes)
		allDefault = allDefault && n.wpm == PrompterView::DEFAULT_WPM;
	check(allDefault, "older notes file loads with 140 words/min");

	// Empty note: Play goes to the editor instead.
	d->storeCurrent();
	d->notes.append({QStringLiteral("Prompter test"), QString()});
	d->current = int(d->notes.size()) - 1;
	d->refreshNoteList();
	d->showNote(d->current);
	pump(100);
	const int emptyIndex = d->current;
	d->openPrompter();
	pump(100);
	check(d->pages->currentWidget() == d->notesPage, "Play on an empty note stays on the notes");

	// A long script, locked.
	d->editor->setHtml(longScript(3000));
	d->storeCurrent();
	d->setLocked(true);
	const QString before = d->editor->document()->toHtml();
	const QString noteBefore = d->notes[d->current].html;

	dw->setFloating(true);
	dw->resize(320, 620);
	pump(300);
	QElapsedTimer openT;
	openT.start();
	d->openPrompter();
	const qint64 openMs = openT.elapsed();
	LOG("prompter opened a %lld-word script in %lld ms", (long long)pv->words, (long long)openMs);
	check(d->pages->currentWidget() == pv, "Play opens the prompter on a locked note");
	check(pv->countingDown() && pv->countdown == 3, "countdown starts at 3");
	pump(150);
	QList<QImage> narrow;
	narrow << d->grab().toImage();
	shot(d, "p-countdown");
	pump(3200);
	check(pv->rolling(), "rolling after the countdown");

	// Pace: progress per second = wpm / 60 / words.
	pv->frames = 0;
	pv->worstGapMs = 0;
	pv->worstPaintUs = 0;
	const double p0 = pv->progress();
	QElapsedTimer t;
	t.start();
	pump(4000);
	const double secs = t.elapsed() / 1000.0;
	const double got = pv->progress() - p0;
	const double want = secs * pv->speed() / 60.0 / pv->words;
	LOG("pace: moved %.6f, expected %.6f over %.2f s; %d frames (%.1f fps), worst gap %lld ms, worst paint %lld us",
	    got, want, secs, pv->frames, pv->frames / secs, (long long)pv->worstGapMs, (long long)pv->worstPaintUs);
	check(std::abs(got - want) < want * 0.05, "scroll pace matches words per minute (within 5%)");
	check(pv->frames / secs > 45, "scrolls at over 45 frames per second");
	check(pv->worstGapMs < 100, "no frame gap of 100 ms or more");
	check(!pv->bar->isVisible(), "controls hide while rolling");
	narrow << d->grab().toImage();
	shot(d, "p-rolling-narrow");

	// Speed change while the bar is hidden: flashes, saved for this note.
	pv->changeSpeed(15);
	pump(50);
	check(!pv->toastText.isEmpty() && pv->speed() == 155, "speed change flashes while controls are hidden");
	check(d->notes[d->current].wpm == 155, "speed saved on the note");
	narrow << d->grab().toImage();

	// Mouse movement brings the bar back.
	QMouseEvent move(QEvent::MouseMove, QPointF(50, 50), QPointF(50, 50), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(pv, &move);
	pump(100);
	check(pv->bar->isVisible(), "moving the mouse shows the controls");
	narrow << d->grab().toImage();
	shot(d, "p-controls");
	pump(2100);
	check(!pv->bar->isVisible(), "controls hide again after 1.8 s");

	// Resizing and text size keep the place.
	double before2 = pv->progress();
	dw->resize(900, 240);
	pump(300);
	check(std::abs(pv->progress() - before2) < 0.01, "resizing keeps the place in the script");
	QList<QImage> wide;
	wide << d->grab().toImage();
	shot(d, "p-rolling-wide");
	before2 = pv->progress();
	pv->changeTextSize(8);
	pump(200);
	check(std::abs(pv->progress() - before2) < 0.01 && pv->textSize() == 34, "bigger text keeps the place");
	wide << d->grab().toImage();
	pv->setSpeed(175);

	// Wheel while paused scrolls; while rolling changes speed.
	pv->pause();
	const double pp = pv->progress();
	QWheelEvent wheel(QPointF(50, 50), pv->mapToGlobal(QPointF(50, 50)), QPoint(), QPoint(0, -120), Qt::NoButton,
			  Qt::NoModifier, Qt::NoScrollPhase, false);
	QApplication::sendEvent(pv, &wheel);
	check(pv->progress() > pp && pv->speed() == 175, "wheel scrolls while paused");
	pv->play();
	check(pv->rolling(), "resume has no countdown");
	QWheelEvent up(QPointF(50, 50), pv->mapToGlobal(QPointF(50, 50)), QPoint(), QPoint(0, 120), Qt::NoButton,
		       Qt::NoModifier, Qt::NoScrollPhase, false);
	QApplication::sendEvent(pv, &up);
	check(pv->speed() == 180, "wheel up while rolling is faster");
	pv->changeSpeed(-5);

	// Keys.
	QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
	QApplication::sendEvent(pv, &space);
	check(!pv->rolling(), "Space pauses");
	QKeyEvent upKey(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
	QApplication::sendEvent(pv, &upKey);
	check(pv->speed() == 180, "Up is faster");
	QKeyEvent downKey(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
	QApplication::sendEvent(pv, &downKey);
	check(pv->speed() == 175, "Down is slower");

	// Back to top while rolling counts down again; hotkeys act on the prompter.
	d->onHotkey(ClipboardDock::HotkeyPlayPause);
	check(pv->rolling(), "play/pause hotkey resumes");
	d->onHotkey(ClipboardDock::HotkeyTop);
	check(pv->progress() == 0 && pv->countingDown(), "back to top while rolling counts down again");
	d->onHotkey(ClipboardDock::HotkeyFaster);
	check(pv->speed() == 180, "faster hotkey");
	d->onHotkey(ClipboardDock::HotkeySlower);
	check(pv->speed() == 175, "slower hotkey");

	// The end: stops, says so, and Play starts over from the top.
	pv->roll();
	pv->pos = 0.9999999;
	pump(200);
	check(!pv->rolling() && pv->progress() >= 1 && !pv->toastText.isEmpty(), "stops at the end of the note");
	pv->play();
	check(pv->progress() == 0 && pv->countingDown(), "Play at the end restarts from the top");

	// Esc goes back to the notes; the note is untouched.
	QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
	QApplication::sendEvent(pv, &esc);
	pump(100);
	check(d->pages->currentWidget() == d->notesPage, "Esc goes back to the notes");
	check(d->editor->document()->toHtml() == before && d->notes[d->current].html == noteBefore,
	      "the note's text and formatting are unchanged");

	// Play/pause hotkey from the notes opens the prompter.
	d->onHotkey(ClipboardDock::HotkeyPlayPause);
	pump(100);
	check(d->pages->currentWidget() == pv, "play/pause hotkey opens the prompter from the notes");
	d->closePrompter();

	// Light theme look, docked, then the picture for the person.
	stack(narrow).save(QDir(outDir).filePath("prompter-narrow.png"));
	stack(wide).save(QDir(outDir).filePath("prompter-wide.png"));

	// Leave state for the restart check: a binding, speed on note 0, text size.
	d->setLocked(false);
	d->showNote(0);
	d->notes[0].wpm = 175;
	d->prompterSize = 34;
	obs_data_array_t *arr = obs_data_array_create();
	obs_data_t *k = obs_data_create();
	obs_data_set_string(k, "key", "OBS_KEY_F13");
	obs_data_array_push_back(arr, k);
	obs_data_release(k);
	obs_hotkey_load(d->hotkeys[ClipboardDock::HotkeyFaster], arr);
	obs_data_array_release(arr);
	if (emptyIndex >= 0 && emptyIndex < d->notes.size()) {
		d->notes.removeAt(emptyIndex);
		d->refreshNoteList();
		d->showNote(0);
	}
	dw->setFloating(false);
	d->save();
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
