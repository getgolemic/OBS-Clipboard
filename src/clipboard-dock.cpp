/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "clipboard-dock.hpp"

#include <obs-module.h>
#include <util/platform.h>
#include <plugin-support.h>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTextBlock>
#include <QTextCursor>
#include <QAbstractTextDocumentLayout>
#include <QTextFrame>
#include <QTextTable>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextFragment>
#include <QToolButton>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QEvent>
#include <QVBoxLayout>
#include <QStackedLayout>
#include <QPointer>
#include <QResizeEvent>

#include "prompter.hpp"

#include <algorithm>
#include <string>

#define T(key) QString::fromUtf8(obs_module_text(key))

static const char *NOTES_FILE = "notes.json";
static QPointer<ClipboardDock> hotkeyDock;
// A notes file above this size is not loaded (a real one is a few MB at most).
static const int64_t MAX_NOTES_FILE = 128LL * 1024 * 1024;

// ---------------------------------------------------------------- NoteEdit

// Above this many characters (about 2 MB of text) a paste freezes the OBS
// window for a second or more, so ask first instead of looking like a hang.
static const qsizetype LARGE_PASTE = 2 * 1024 * 1024;
// Above this (32 MB of text) a paste could use gigabytes of memory: refuse it.
static const qsizetype MAX_PASTE = 32 * 1024 * 1024;

QVariant SafeDocument::loadResource(int, const QUrl &)
{
	// A non-null empty value: Qt then treats the resource as handled and
	// does not fall back to opening the path itself.
	return QVariant(QByteArray());
}

NoteEdit::NoteEdit(QWidget *parent) : QTextEdit(parent)
{
	auto *doc = new SafeDocument(this);
	doc->documentLayout()->registerHandler(QTextFormat::ImageObject, new NoImageHandler(doc));
	setDocument(doc);
}

static void clearBackgroundImage(QTextFormat &format)
{
	format.clearProperty(QTextFormat::BackgroundImageUrl);
}

static void sanitizeFrame(QTextFrame *frame)
{
	QTextFrameFormat ff = frame->frameFormat();
	if (ff.hasProperty(QTextFormat::BackgroundImageUrl)) {
		clearBackgroundImage(ff);
		frame->setFrameFormat(ff);
	}
	if (auto *table = qobject_cast<QTextTable *>(frame)) {
		for (int r = 0; r < table->rows(); r++)
			for (int c = 0; c < table->columns(); c++) {
				QTextTableCell cell = table->cellAt(r, c);
				QTextCharFormat cf = cell.format();
				if (cf.hasProperty(QTextFormat::BackgroundImageUrl)) {
					clearBackgroundImage(cf);
					cell.setFormat(cf);
				}
			}
	}
	for (QTextFrame *child : frame->childFrames())
		sanitizeFrame(child);
}

QString sanitizeNoteHtml(const QString &html)
{
	if (html.isEmpty())
		return html;

	// No layout is ever made for this document, so nothing gets drawn or
	// sized, and SafeDocument refuses every resource the HTML points to.
	SafeDocument doc;
	doc.setHtml(html);

	struct Span {
		int pos, len;
	};
	QList<Span> images;
	QTextCursor cursor(&doc);
	for (QTextBlock block = doc.begin(); block.isValid(); block = block.next()) {
		QTextBlockFormat bf = block.blockFormat();
		if (bf.hasProperty(QTextFormat::BackgroundImageUrl)) {
			clearBackgroundImage(bf);
			cursor.setPosition(block.position());
			cursor.setBlockFormat(bf);
		}
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			QTextCharFormat cf = frag.charFormat();
			if (cf.isImageFormat() || cf.objectType() != QTextFormat::NoObject) {
				images.append({frag.position(), frag.length()});
			} else if (cf.hasProperty(QTextFormat::BackgroundImageUrl)) {
				clearBackgroundImage(cf);
				cursor.setPosition(frag.position());
				cursor.setPosition(frag.position() + frag.length(), QTextCursor::KeepAnchor);
				cursor.setCharFormat(cf);
			}
		}
	}
	for (auto i = images.size() - 1; i >= 0; i--) {
		cursor.setPosition(images[i].pos);
		cursor.setPosition(images[i].pos + images[i].len, QTextCursor::KeepAnchor);
		cursor.removeSelectedText();
	}
	sanitizeFrame(doc.rootFrame());
	return doc.toHtml();
}

QVariant NoteEdit::loadResource(int, const QUrl &)
{
	return QVariant(QByteArray());
}

bool NoteEdit::canInsertFromMimeData(const QMimeData *source) const
{
	return source && (source->hasText() || source->hasHtml());
}

void NoteEdit::insertFromMimeData(const QMimeData *source)
{
	if (!source)
		return;

	QString text;
	if (source->hasText()) {
		text = source->text();
	} else if (source->hasHtml()) {
		// HTML with no plain text version: keep only its words, read in a
		// document that cannot load anything the HTML points to.
		SafeDocument doc;
		doc.setHtml(source->html());
		text = doc.toPlainText();
	} else {
		return;
	}

	if (text.size() > MAX_PASTE) {
		QMessageBox box(QMessageBox::Warning, T("ClipboardDock.LargePaste.Title"),
				T("ClipboardDock.TooLarge.Text").arg(MAX_PASTE / (1024 * 1024)), QMessageBox::Ok, this);
		box.setTextFormat(Qt::PlainText);
		box.exec();
		return;
	}
	if (askBeforeLargePaste && text.size() > LARGE_PASTE) {
		const QString mb = QString::number(double(text.size()) / (1024 * 1024), 'f', 1);
		QMessageBox box(QMessageBox::Question, T("ClipboardDock.LargePaste.Title"),
				T("ClipboardDock.LargePaste.Text").arg(mb), QMessageBox::Yes | QMessageBox::No, this);
		box.setTextFormat(Qt::PlainText);
		if (box.exec() != QMessageBox::Yes)
			return;
	}
	textCursor().insertText(text);
}

// ----------------------------------------------------------- helpers

// Note names are one short line of text.
static const qsizetype MAX_NAME = 100;
static QString cleanName(const QString &raw)
{
	QString name = raw;
	for (QChar &c : name)
		if (c.category() == QChar::Other_Control || c == QChar::LineSeparator || c == QChar::ParagraphSeparator)
			c = QLatin1Char(' ');
	return name.simplified().left(MAX_NAME);
}

static QToolButton *makeButton(QWidget *parent, const QString &text, const QString &tip, bool checkable = false)
{
	auto *b = new QToolButton(parent);
	b->setText(text);
	b->setToolTip(tip);
	b->setCheckable(checkable);
	b->setAutoRaise(true);
	return b;
}

// Toolbar icons, drawn in the theme's own text colour so they match every
// OBS theme (and are redrawn when the theme changes). No arrow overlays.
enum class IconKind { Rename, Color, Align, Clear, Trash, LockOpen, LockClosed, Play };

static QIcon drawIcon(IconKind kind, const QColor &ink, const QColor &accent, Qt::Alignment align, qreal dpr)
{
	const int S = 16;
	QPixmap pm(QSize(S, S) * dpr);
	pm.setDevicePixelRatio(dpr);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	QPen pen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);

	switch (kind) {
	case IconKind::Rename: {
		// A pencil writing on a line: "edit the name".
		p.save();
		p.translate(9.0, 6.5);
		p.rotate(135);
		QPainterPath body;
		body.moveTo(-6.5, -1.6);
		body.lineTo(2.5, -1.6);
		body.lineTo(6.5, 0.0);
		body.lineTo(2.5, 1.6);
		body.lineTo(-6.5, 1.6);
		body.closeSubpath();
		p.drawPath(body);
		p.drawLine(QPointF(2.5, -1.6), QPointF(2.5, 1.6));
		p.setBrush(ink);
		QPainterPath lead;
		lead.moveTo(5.0, -0.6);
		lead.lineTo(6.5, 0.0);
		lead.lineTo(5.0, 0.6);
		lead.closeSubpath();
		p.drawPath(lead);
		p.restore();
		p.drawLine(QPointF(1.5, 14.5), QPointF(8.0, 14.5));
		break;
	}
	case IconKind::Color: {
		// The letter A over a bar showing the current text colour.
		QFont f;
		f.setPixelSize(12);
		f.setBold(true);
		p.setFont(f);
		p.drawText(QRectF(0, -1, S, 12), Qt::AlignCenter, QStringLiteral("A"));
		p.setPen(Qt::NoPen);
		p.setBrush(accent);
		p.drawRoundedRect(QRectF(2.0, 12.0, 12.0, 3.5), 1.0, 1.0);
		break;
	}
	case IconKind::Align: {
		// Four lines laid out like the current alignment.
		const qreal widths[4] = {12, 8, 12, 8};
		for (int i = 0; i < 4; ++i) {
			qreal w = (align & Qt::AlignJustify) ? 12 : widths[i];
			qreal x = 2;
			if (align & Qt::AlignHCenter)
				x = 2 + (12 - w) / 2;
			else if (align & Qt::AlignRight)
				x = 14 - w;
			qreal y = 3.0 + i * 3.4;
			p.drawLine(QPointF(x, y), QPointF(x + w, y));
		}
		break;
	}
	case IconKind::Clear: {
		// An A inside a reset arrow: "back to the plain look".
		// Drawn on a 24 px grid and scaled down to the icon size.
		p.save();
		p.scale(S / 24.0, S / 24.0);
		QPen thick(ink, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
		p.setPen(thick);
		p.setBrush(Qt::NoBrush);
		QPainterPath letter;
		letter.moveTo(9.2, 15.5);
		letter.lineTo(12.0, 8.5);
		letter.lineTo(14.8, 15.5);
		letter.moveTo(10.2, 13.2);
		letter.lineTo(13.8, 13.2);
		p.drawPath(letter);
		QPainterPath ring;
		ring.moveTo(4.3, 7.1);
		ring.arcTo(QRectF(2.5, 2.5, 19.0, 19.0), 148.0, -328.0);
		p.drawPath(ring);
		QPainterPath head;
		head.moveTo(4.0, 2.5);
		head.lineTo(4.0, 7.5);
		head.lineTo(9.0, 7.5);
		p.drawPath(head);
		p.restore();
		break;
	}
	case IconKind::Trash: {
		// A bin with a lid and handle: "delete this note".
		p.drawLine(QPointF(2.5, 4.0), QPointF(13.5, 4.0));
		p.drawLine(QPointF(6.0, 4.0), QPointF(6.5, 2.0));
		p.drawLine(QPointF(6.5, 2.0), QPointF(9.5, 2.0));
		p.drawLine(QPointF(9.5, 2.0), QPointF(10.0, 4.0));
		QPainterPath bin;
		bin.moveTo(4.0, 4.0);
		bin.lineTo(4.8, 14.5);
		bin.lineTo(11.2, 14.5);
		bin.lineTo(12.0, 4.0);
		p.drawPath(bin);
		p.drawLine(QPointF(6.8, 6.8), QPointF(7.0, 12.0));
		p.drawLine(QPointF(9.2, 6.8), QPointF(9.0, 12.0));
		break;
	}
	case IconKind::LockOpen:
	case IconKind::LockClosed: {
		// A padlock: open when the note can be edited, shut when it is locked.
		const bool shut = kind == IconKind::LockClosed;
		QPainterPath shackle;
		if (shut) {
			shackle.moveTo(5.0, 7.5);
			shackle.lineTo(5.0, 5.0);
			shackle.arcTo(QRectF(5.0, 1.8, 6.0, 6.4), 180, -180);
			shackle.lineTo(11.0, 7.5);
		} else {
			// Shackle lifted and swung open to the right.
			shackle.moveTo(5.0, 7.5);
			shackle.lineTo(5.0, 3.8);
			shackle.arcTo(QRectF(5.0, 0.6, 6.0, 6.4), 180, -150);
		}
		p.drawPath(shackle);
		p.setBrush(ink);
		p.drawRoundedRect(QRectF(3.0, 7.5, 10.0, 7.0), 1.5, 1.5);
		break;
	}
	case IconKind::Play: {
		p.setPen(Qt::NoPen);
		p.setBrush(ink);
		p.drawPolygon(QPolygonF({QPointF(4.5, 2.8), QPointF(4.5, 13.2), QPointF(13.0, 8.0)}));
		break;
	}
	}
	p.end();
	return QIcon(pm);
}

// Cursor over the selection, or over the whole note when nothing is selected.
static QTextCursor targetCursor(QTextEdit *editor)
{
	QTextCursor cursor = editor->textCursor();
	if (!cursor.hasSelection())
		cursor.select(QTextCursor::Document);
	return cursor;
}

// ----------------------------------------------------------- ClipboardDock

ClipboardDock::ClipboardDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("ClipboardDock");
	setMinimumSize(200, 120);

	saveTimer.setSingleShot(true);
	saveTimer.setInterval(800);
	connect(&saveTimer, &QTimer::timeout, this, &ClipboardDock::save);

	buildUi();
	registerHotkeys();
	load();
}

ClipboardDock::~ClipboardDock()
{
	if (saveTimer.isActive())
		save();
	if (hotkeyDock == this)
		hotkeyDock = nullptr;
	obs_data_release(keptKeys);
}

void ClipboardDock::buildUi()
{
	// Plain Qt widgets with no fixed colours: the active OBS theme stylesheet
	// and palette style everything, so light, dark and custom themes all work.

	// Row 1: pick, add, rename, delete, copy, lock.
	noteSelect = new QComboBox(this);
	noteSelect->setToolTip(T("ClipboardDock.Note.Select"));
	noteSelect->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	noteSelect->setMinimumContentsLength(6);
	noteSelect->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);

	addButton = makeButton(this, QStringLiteral("+"), T("ClipboardDock.Note.Add"));
	renameButton = makeButton(this, QString(), T("ClipboardDock.Note.Rename"));
	deleteButton = makeButton(this, QString(), T("ClipboardDock.Note.Delete"));
	copyButton = makeButton(this, T("ClipboardDock.Copy"), T("ClipboardDock.Copy.Tip"));
	lockButton = makeButton(this, QString(), T("ClipboardDock.Lock.Tip"), true);

	playButton = makeButton(this, QString(), T("ClipboardDock.Prompter.Play"));

	// The buttons go next to the note list, or under it when the dock is too
	// narrow for both (see fitNoteRow).
	noteButtons = new QWidget(this);
	auto *buttonRow = new QHBoxLayout(noteButtons);
	buttonRow->setContentsMargins(0, 0, 0, 0);
	buttonRow->setSpacing(2);
	buttonRow->addWidget(playButton);
	buttonRow->addWidget(addButton);
	buttonRow->addWidget(renameButton);
	buttonRow->addWidget(deleteButton);
	buttonRow->addWidget(copyButton);
	buttonRow->addWidget(lockButton);
	buttonRow->addStretch(1);

	noteRow = new QBoxLayout(QBoxLayout::LeftToRight);
	noteRow->setContentsMargins(0, 0, 0, 0);
	noteRow->setSpacing(2);
	noteRow->addWidget(noteSelect, 1);
	noteRow->addWidget(noteButtons);

	// Row 2: formatting.
	formatBar = new QWidget(this);
	fontSelect = new QFontComboBox(formatBar);
	fontSelect->setToolTip(T("ClipboardDock.Font.Tip"));
	fontSelect->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	fontSelect->setMinimumContentsLength(6);
	fontSelect->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);

	sizeSelect = new QSpinBox(formatBar);
	sizeSelect->setRange(6, 200);
	sizeSelect->setSuffix(QStringLiteral(" pt"));
	sizeSelect->setToolTip(T("ClipboardDock.Size.Tip"));

	boldButton = makeButton(formatBar, QStringLiteral("B"), T("ClipboardDock.Bold"), true);
	QFont f = boldButton->font();
	f.setBold(true);
	boldButton->setFont(f);
	italicButton = makeButton(formatBar, QStringLiteral("I"), T("ClipboardDock.Italic"), true);
	f = italicButton->font();
	f.setItalic(true);
	italicButton->setFont(f);
	underlineButton = makeButton(formatBar, QStringLiteral("U"), T("ClipboardDock.Underline"), true);
	f = underlineButton->font();
	f.setUnderline(true);
	underlineButton->setFont(f);

	// Colour and alignment open their menu on a plain click, with no arrow
	// drawn on top of the icon.
	colorButton = makeButton(formatBar, QString(), T("ClipboardDock.Color.Tip"));
	colorMenu = new QMenu(colorButton);
	colorMenu->addAction(T("ClipboardDock.Color.Pick"), this, &ClipboardDock::pickColor);
	colorMenu->addAction(T("ClipboardDock.Color.Theme"), this,
			     [this]() { clearProperty(QTextFormat::ForegroundBrush); });
	connect(colorButton, &QToolButton::clicked, this, [this]() { showMenuBelow(colorButton, colorMenu); });

	alignButton = makeButton(formatBar, QString(), T("ClipboardDock.Align.Tip"));
	alignMenu = new QMenu(alignButton);
	auto addAlign = [this](const char *key, Qt::Alignment a) {
		alignMenu->addAction(T(key), this, [this, a]() {
			QTextCursor cursor = targetCursor(editor);
			QTextBlockFormat bf;
			bf.setAlignment(a);
			cursor.mergeBlockFormat(bf);
			syncToolbar();
		});
	};
	addAlign("ClipboardDock.Align.Left", Qt::AlignLeft);
	addAlign("ClipboardDock.Align.Center", Qt::AlignHCenter);
	addAlign("ClipboardDock.Align.Right", Qt::AlignRight);
	addAlign("ClipboardDock.Align.Justify", Qt::AlignJustify);
	connect(alignButton, &QToolButton::clicked, this, [this]() { showMenuBelow(alignButton, alignMenu); });

	clearButton = makeButton(formatBar, QString(), T("ClipboardDock.Clear.Tip"));

	auto *formatRow = new QHBoxLayout(formatBar);
	formatRow->setContentsMargins(0, 0, 0, 0);
	formatRow->setSpacing(2);
	formatRow->addWidget(fontSelect, 1);
	formatRow->addWidget(sizeSelect);
	formatRow->addWidget(boldButton);
	formatRow->addWidget(italicButton);
	formatRow->addWidget(underlineButton);
	formatRow->addWidget(colorButton);
	formatRow->addWidget(alignButton);
	formatRow->addWidget(clearButton);

	// The note itself.
	editor = new NoteEdit(this);
	editor->setAcceptRichText(true);
	editor->setPlaceholderText(T("ClipboardDock.Placeholder"));
	editor->setTabChangesFocus(false);

	notesPage = new QWidget(this);
	auto *layout = new QVBoxLayout(notesPage);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);
	layout->addLayout(noteRow);
	layout->addWidget(formatBar);
	layout->addWidget(editor, 1);

	// The prompter takes the whole dock while it runs.
	prompter = new PrompterView(this);
	pages = new QStackedLayout(this);
	pages->setContentsMargins(0, 0, 0, 0);
	pages->addWidget(notesPage);
	pages->addWidget(prompter);
	connect(prompter, &PrompterView::exitRequested, this, &ClipboardDock::closePrompter);
	connect(prompter, &PrompterView::speedChanged, this, [this](int wpm) {
		if (current >= 0 && current < notes.size() && notes[current].wpm != wpm) {
			notes[current].wpm = wpm;
			scheduleSave();
		}
	});
	connect(prompter, &PrompterView::textSizeChanged, this, [this](int size) {
		prompterSize = size;
		scheduleSave();
	});
	connect(playButton, &QToolButton::clicked, this, &ClipboardDock::openPrompter);

	// Wiring.
	connect(noteSelect, &QComboBox::currentIndexChanged, this, [this](int index) {
		if (loading)
			return;
		storeCurrent();
		showNote(index);
		scheduleSave();
	});
	connect(addButton, &QToolButton::clicked, this, &ClipboardDock::addNote);
	connect(renameButton, &QToolButton::clicked, this, &ClipboardDock::renameNote);
	connect(deleteButton, &QToolButton::clicked, this, &ClipboardDock::deleteNote);
	connect(copyButton, &QToolButton::clicked, this, &ClipboardDock::copyNote);
	connect(lockButton, &QToolButton::toggled, this, [this](bool on) {
		setLocked(on);
		scheduleSave();
	});

	connect(fontSelect, &QFontComboBox::currentFontChanged, this, [this](const QFont &font) {
		QTextCharFormat fmt;
		fmt.setFontFamilies({font.family()});
		mergeFormat(fmt);
	});
	connect(sizeSelect, &QSpinBox::valueChanged, this, [this](int size) {
		QTextCharFormat fmt;
		fmt.setFontPointSize(size);
		mergeFormat(fmt);
	});
	connect(boldButton, &QToolButton::clicked, this, [this](bool on) {
		QTextCharFormat fmt;
		fmt.setFontWeight(on ? QFont::Bold : QFont::Normal);
		mergeFormat(fmt);
	});
	connect(italicButton, &QToolButton::clicked, this, [this](bool on) {
		QTextCharFormat fmt;
		fmt.setFontItalic(on);
		mergeFormat(fmt);
	});
	connect(underlineButton, &QToolButton::clicked, this, [this](bool on) {
		QTextCharFormat fmt;
		fmt.setFontUnderline(on);
		mergeFormat(fmt);
	});
	connect(clearButton, &QToolButton::clicked, this, &ClipboardDock::clearFormatting);

	connect(editor, &QTextEdit::currentCharFormatChanged, this, [this](const QTextCharFormat &) { syncToolbar(); });
	connect(editor, &QTextEdit::cursorPositionChanged, this, &ClipboardDock::syncToolbar);
	connect(editor, &QTextEdit::textChanged, this, [this]() {
		if (!loading)
			scheduleSave();
	});
}

// ----------------------------------------------------------- notes

void ClipboardDock::addDefaultNote()
{
	notes.append({T("ClipboardDock.Note.DefaultName"), QString()});
}

void ClipboardDock::refreshNoteList()
{
	QSignalBlocker block(noteSelect);
	noteSelect->clear();
	for (const Note &n : notes)
		noteSelect->addItem(n.name);
	noteSelect->setCurrentIndex(current);
	deleteButton->setEnabled(!locked && notes.size() > 1);
}

void ClipboardDock::storeCurrent()
{
	if (current >= 0 && current < notes.size())
		notes[current].html = editor->document()->isEmpty() ? QString() : editor->toHtml();
}

void ClipboardDock::showNote(int index)
{
	if (index < 0 || index >= notes.size())
		return;
	current = index;
	loading = true;
	if (notes[index].html.isEmpty())
		editor->clear();
	else
		editor->setHtml(sanitizeNoteHtml(notes[index].html));
	loading = false;
	editor->moveCursor(QTextCursor::End);
	syncToolbar();
}

void ClipboardDock::addNote()
{
	bool ok = false;
	QString name = QInputDialog::getText(this, T("ClipboardDock.Note.Add"), T("ClipboardDock.Note.NamePrompt"),
					     QLineEdit::Normal, T("ClipboardDock.Note.DefaultName"), &ok);
	name = cleanName(name);
	if (!ok || name.isEmpty())
		return;
	storeCurrent();
	notes.append({name, QString()});
	current = int(notes.size()) - 1;
	refreshNoteList();
	showNote(current);
	editor->setFocus();
	scheduleSave();
}

void ClipboardDock::renameNote()
{
	if (current < 0)
		return;
	bool ok = false;
	QString name = QInputDialog::getText(this, T("ClipboardDock.Note.Rename"), T("ClipboardDock.Note.NamePrompt"),
					     QLineEdit::Normal, notes[current].name, &ok);
	name = cleanName(name);
	if (!ok || name.isEmpty())
		return;
	notes[current].name = name;
	noteSelect->setItemText(current, name);
	scheduleSave();
}

void ClipboardDock::deleteNote()
{
	if (current < 0 || notes.size() <= 1)
		return;
	// Plain text: a note name is never read as HTML (which could load files).
	QMessageBox box(QMessageBox::Question, T("ClipboardDock.Note.Delete"),
			T("ClipboardDock.Note.DeleteConfirm").arg(notes[current].name), QMessageBox::Yes | QMessageBox::No,
			this);
	box.setTextFormat(Qt::PlainText);
	if (box.exec() != QMessageBox::Yes)
		return;
	notes.removeAt(current);
	current = qMin(current, int(notes.size()) - 1);
	refreshNoteList();
	showNote(current);
	scheduleSave();
}

void ClipboardDock::copyNote()
{
	QTextCursor cursor = editor->textCursor();
	QString text = cursor.hasSelection() ? cursor.selection().toPlainText() : editor->toPlainText();
	QApplication::clipboard()->setText(text);
}

// ----------------------------------------------------------- formatting

void ClipboardDock::mergeFormat(const QTextCharFormat &format)
{
	// Applies to the selection, or to the whole note when nothing is
	// selected (what you want right before reading a sponsor spot live).
	QTextCursor cursor = targetCursor(editor);
	cursor.mergeCharFormat(format);
	editor->mergeCurrentCharFormat(format);
	editor->setFocus();
}

void ClipboardDock::clearProperty(int property)
{
	QTextCursor target = targetCursor(editor);
	int start = target.selectionStart();
	int end = target.selectionEnd();
	QTextDocument *doc = editor->document();

	struct Range {
		int start, end;
		QTextCharFormat format;
	};
	QList<Range> ranges;
	for (QTextBlock block = doc->findBlock(start); block.isValid() && block.position() < end;
	     block = block.next()) {
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			QTextFragment frag = it.fragment();
			int s = qMax(frag.position(), start);
			int e = qMin(frag.position() + frag.length(), end);
			if (s >= e)
				continue;
			QTextCharFormat fmt = frag.charFormat();
			fmt.clearProperty(property);
			ranges.append({s, e, fmt});
		}
	}

	QTextCursor cursor(doc);
	cursor.beginEditBlock();
	for (const Range &r : ranges) {
		cursor.setPosition(r.start);
		cursor.setPosition(r.end, QTextCursor::KeepAnchor);
		cursor.setCharFormat(r.format);
	}
	cursor.endEditBlock();

	QTextCharFormat typing = editor->currentCharFormat();
	typing.clearProperty(property);
	editor->setCurrentCharFormat(typing);
	editor->setFocus();
}

void ClipboardDock::pickColor()
{
	QColor start = editor->currentCharFormat().foreground().color();
	if (!editor->currentCharFormat().hasProperty(QTextFormat::ForegroundBrush))
		start = editor->palette().color(QPalette::Text);
	QColor color = QColorDialog::getColor(start, this, T("ClipboardDock.Color.Pick"));
	if (!color.isValid())
		return;
	QTextCharFormat fmt;
	fmt.setForeground(color);
	mergeFormat(fmt);
}

void ClipboardDock::clearFormatting()
{
	// Back to plain text in the theme's font and colours. Keeps the words.
	QTextCursor target = targetCursor(editor);
	target.setCharFormat(QTextCharFormat());
	QTextBlockFormat bf;
	bf.setAlignment(Qt::AlignLeft);
	target.setBlockFormat(bf);
	editor->setCurrentCharFormat(QTextCharFormat());
	syncToolbar();
}

void ClipboardDock::setLocked(bool on)
{
	locked = on;
	editor->setReadOnly(on);
	// Read only still lets you select and copy, but not type by accident.
	editor->setTextInteractionFlags(on ? Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard
					   : Qt::TextEditorInteraction);
	formatBar->setEnabled(!on);
	renameButton->setEnabled(!on);
	deleteButton->setEnabled(!on && notes.size() > 1);
	lockButton->setToolTip(on ? T("ClipboardDock.Unlock.Tip") : T("ClipboardDock.Lock.Tip"));
	QSignalBlocker block(lockButton);
	lockButton->setChecked(on);
	refreshIcons();
}

void ClipboardDock::syncToolbar()
{
	QTextCharFormat fmt = editor->currentCharFormat();
	QFont font = fmt.font();
	QFont base = editor->document()->defaultFont();

	QSignalBlocker b1(fontSelect), b2(sizeSelect), b3(boldButton), b4(italicButton), b5(underlineButton);
	const QStringList families = fmt.fontFamilies().toStringList();
	fontSelect->setCurrentFont(QFont(families.isEmpty() ? base.family() : families.first()));
	double pt = fmt.fontPointSize();
	if (pt <= 0)
		pt = base.pointSizeF() > 0 ? base.pointSizeF() : 10;
	sizeSelect->setValue(int(pt + 0.5));
	boldButton->setChecked(font.bold());
	italicButton->setChecked(font.italic());
	underlineButton->setChecked(font.underline());

	QColor color = fmt.hasProperty(QTextFormat::ForegroundBrush) ? fmt.foreground().color() : QColor();
	Qt::Alignment align = editor->textCursor().blockFormat().alignment() & Qt::AlignHorizontal_Mask;
	if (!(align & (Qt::AlignHCenter | Qt::AlignRight | Qt::AlignJustify)))
		align = Qt::AlignLeft;
	if (color != shownColor || align != shownAlign || colorButton->icon().isNull()) {
		shownColor = color;
		shownAlign = align;
		refreshIcons();
	}
}

void ClipboardDock::refreshIcons()
{
	if (refreshingIcons)
		return;
	refreshingIcons = true;
	const QColor ink = palette().color(QPalette::ButtonText);
	const QColor accent = shownColor.isValid() ? shownColor : editor->palette().color(QPalette::Text);
	const qreal dpr = devicePixelRatioF();
	renameButton->setIcon(drawIcon(IconKind::Rename, ink, accent, shownAlign, dpr));
	colorButton->setIcon(drawIcon(IconKind::Color, ink, accent, shownAlign, dpr));
	alignButton->setIcon(drawIcon(IconKind::Align, ink, accent, shownAlign, dpr));
	clearButton->setIcon(drawIcon(IconKind::Clear, ink, accent, shownAlign, dpr));
	deleteButton->setIcon(drawIcon(IconKind::Trash, ink, accent, shownAlign, dpr));
	playButton->setIcon(drawIcon(IconKind::Play, ink, accent, shownAlign, dpr));
	// Locked: a white closed padlock on a red button, the same in every theme,
	// so it is obvious at a glance that the note cannot be edited.
	if (locked) {
		lockButton->setIcon(drawIcon(IconKind::LockClosed, Qt::white, accent, shownAlign, dpr));
		lockButton->setStyleSheet(QStringLiteral(
			"QToolButton { background-color: #d32f2f; border: 1px solid #b71c1c; border-radius: 4px; }"
			"QToolButton:hover { background-color: #e53935; }"));
	} else {
		lockButton->setIcon(drawIcon(IconKind::LockOpen, ink, accent, shownAlign, dpr));
		lockButton->setStyleSheet(QString());
	}
	refreshingIcons = false;
}

void ClipboardDock::showMenuBelow(QToolButton *button, QMenu *menu)
{
	const QPoint below = button->mapToGlobal(QPoint(0, button->height()));
	menu->exec(below);
	button->setDown(false);
}

void ClipboardDock::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	// Theme switched, or the dock moved to a screen with another scale.
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange ||
	    event->type() == QEvent::DevicePixelRatioChange)
		refreshIcons();
}

void ClipboardDock::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	fitNoteRow();
}

void ClipboardDock::fitNoteRow()
{
	// One row when the note list and all the buttons fit, two rows otherwise.
	const int need = noteSelect->minimumSizeHint().width() + noteButtons->sizeHint().width() + 12;
	const auto dir = width() >= need ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
	if (noteRow->direction() != dir)
		noteRow->setDirection(dir);
}

void ClipboardDock::openPrompter()
{
	if (current < 0 || current >= notes.size())
		return;
	if (editor->toPlainText().trimmed().isEmpty()) {
		// Nothing to read yet: go type or paste something first.
		editor->setFocus(Qt::OtherFocusReason);
		return;
	}
	storeCurrent();
	// Reads a copy of what the editor shows; the note itself is not changed.
	prompter->open(editor->document()->toHtml(), editor->document()->defaultFont(), notes[current].wpm,
		       prompterSize);
	pages->setCurrentWidget(prompter);
	prompter->setFocus(Qt::OtherFocusReason);
}

void ClipboardDock::closePrompter()
{
	prompter->close();
	pages->setCurrentWidget(notesPage);
	playButton->setFocus(Qt::OtherFocusReason);
}

void ClipboardDock::onHotkey(int action)
{
	const bool open = pages->currentWidget() == prompter;
	switch (action) {
	case HotkeyPlayPause:
		if (open)
			prompter->togglePlay();
		else
			openPrompter();
		break;
	case HotkeyFaster:
		if (open)
			prompter->changeSpeed(5);
		break;
	case HotkeySlower:
		if (open)
			prompter->changeSpeed(-5);
		break;
	case HotkeyTop:
		if (open)
			prompter->backToTop();
		break;
	}
}

// Hotkeys fire on OBS's hotkey thread: hand them to the UI thread, and only
// act if the dock still exists by then.

static void hotkeyPressed(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed)
		return;
	const int action = int(reinterpret_cast<intptr_t>(data));
	QMetaObject::invokeMethod(
		qApp,
		[action]() {
			if (hotkeyDock)
				hotkeyDock->onHotkey(action);
		},
		Qt::QueuedConnection);
}

static const char *HOTKEY_NAMES[ClipboardDock::HotkeyCount] = {
	"ClipboardDock.Prompter.PlayPause", "ClipboardDock.Prompter.Faster", "ClipboardDock.Prompter.Slower",
	"ClipboardDock.Prompter.Top"};

void ClipboardDock::registerHotkeys()
{
	hotkeyDock = this;
	for (int i = 0; i < HotkeyCount; i++) {
		// Shown in Settings > Hotkeys as "ClipBoard: ...". No keys by default.
		const QString label = QStringLiteral("ClipBoard: ") + T(HOTKEY_NAMES[i]);
		hotkeys[i] = obs_hotkey_register_frontend(HOTKEY_NAMES[i], label.toUtf8().constData(), hotkeyPressed,
							  reinterpret_cast<void *>(intptr_t(i)));
	}
}

void ClipboardDock::unregisterHotkeys()
{
	for (obs_hotkey_id &id : hotkeys) {
		if (id != OBS_INVALID_HOTKEY_ID)
			obs_hotkey_unregister(id);
		id = OBS_INVALID_HOTKEY_ID;
	}
	hotkeyDock = nullptr;
}

// ----------------------------------------------------------- storage

void ClipboardDock::scheduleSave()
{
	saveTimer.start();
}

// A notes file that exists but cannot be read is copied aside before the next
// save replaces it, so whatever was in it can still be recovered by hand.
static void keepUnreadableFile(const char *path)
{
	if (!os_file_exists(path) || os_get_file_size(path) <= 0)
		return;
	std::string kept = std::string(path) + ".unreadable-" +
			   QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss").toStdString();
	if (os_copyfile(path, kept.c_str()) == 0)
		obs_log(LOG_WARNING, "could not read %s, kept a copy as %s", path, kept.c_str());
	else
		obs_log(LOG_WARNING, "could not read %s", path);
}

void ClipboardDock::load()
{
	loading = true;
	notes.clear();
	current = 0;
	bool wantLocked = false;

	obs_data_t *data = nullptr;
	char *path = obs_module_config_path(NOTES_FILE);
	if (path && os_get_file_size(path) > MAX_NOTES_FILE) {
		// Far bigger than any real set of notes: do not read it into memory,
		// keep it aside and start fresh.
		obs_log(LOG_WARNING, "notes file is larger than %lld MB, not loading it",
			(long long)(MAX_NOTES_FILE / (1024 * 1024)));
		keepUnreadableFile(path);
		bfree(path);
		path = nullptr;
	}
	if (path) {
		data = obs_data_create_from_json_file(path);
		if (!data) {
			keepUnreadableFile(path);
			std::string bak = std::string(path) + ".bak";
			data = obs_data_create_from_json_file(bak.c_str());
			if (data)
				obs_log(LOG_WARNING, "notes file could not be read, restored notes from %s", bak.c_str());
			else
				keepUnreadableFile(bak.c_str());
		}
		bfree(path);
	}

	if (data) {
		obs_data_array_t *arr = obs_data_get_array(data, "notes");
		size_t count = arr ? obs_data_array_count(arr) : 0;
		for (size_t i = 0; i < count; i++) {
			obs_data_t *item = obs_data_array_item(arr, i);
			if (!item)
				continue;
			QString name = cleanName(QString::fromUtf8(obs_data_get_string(item, "name")));
			if (name.isEmpty())
				name = T("ClipboardDock.Note.DefaultName");
			Note note{name, QString::fromUtf8(obs_data_get_string(item, "html"))};
			// Files from before the prompter have no speed: use the default.
			if (obs_data_has_user_value(item, "wpm"))
				note.wpm = std::clamp(int(obs_data_get_int(item, "wpm")), PrompterView::MIN_WPM,
						      PrompterView::MAX_WPM);
			notes.append(note);
			obs_data_release(item);
		}
		obs_data_array_release(arr);
		current = int(obs_data_get_int(data, "current"));
		wantLocked = obs_data_get_bool(data, "locked");
		if (obs_data_has_user_value(data, "prompter_size"))
			prompterSize = std::clamp(int(obs_data_get_int(data, "prompter_size")), PrompterView::MIN_SIZE,
						  PrompterView::MAX_SIZE);
		obs_data_t *keys = obs_data_get_obj(data, "hotkeys");
		for (int i = 0; keys && i < HotkeyCount; i++) {
			obs_data_array_t *binding = obs_data_get_array(keys, HOTKEY_NAMES[i]);
			if (binding && hotkeys[i] != OBS_INVALID_HOTKEY_ID)
				obs_hotkey_load(hotkeys[i], binding);
			obs_data_array_release(binding);
		}
		obs_data_release(keptKeys);
		keptKeys = keys;
		obs_data_release(data);
	}

	if (notes.isEmpty())
		addDefaultNote();
	if (current < 0 || current >= notes.size())
		current = 0;

	refreshNoteList();
	loading = false;
	showNote(current);
	setLocked(wantLocked);
}

void ClipboardDock::save()
{
	saveTimer.stop();
	storeCurrent();

	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}

	obs_data_t *data = obs_data_create();
	obs_data_array_t *arr = obs_data_array_create();
	for (const Note &n : notes) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "name", n.name.toUtf8().constData());
		obs_data_set_string(item, "html", n.html.toUtf8().constData());
		obs_data_set_int(item, "wpm", n.wpm);
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "notes", arr);
	obs_data_array_release(arr);
	obs_data_set_int(data, "current", current);
	obs_data_set_bool(data, "locked", locked);
	obs_data_set_int(data, "prompter_size", prompterSize);
	if (hotkeys[0] != OBS_INVALID_HOTKEY_ID) {
		obs_data_t *keys = obs_data_create();
		for (int i = 0; i < HotkeyCount; i++) {
			obs_data_array_t *binding = obs_hotkey_save(hotkeys[i]);
			obs_data_set_array(keys, HOTKEY_NAMES[i], binding);
			obs_data_array_release(binding);
		}
		obs_data_release(keptKeys);
		keptKeys = keys;
	}
	// After OBS has dropped the hotkeys (closing), keep the last bindings.
	if (keptKeys)
		obs_data_set_obj(data, "hotkeys", keptKeys);

	char *path = obs_module_config_path(NOTES_FILE);
	if (path) {
		if (!obs_data_save_json_safe(data, path, "tmp", "bak"))
			obs_log(LOG_WARNING, "could not save notes to %s", path);
		bfree(path);
	}
	obs_data_release(data);
}
