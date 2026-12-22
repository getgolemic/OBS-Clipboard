/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QList>
#include <QString>
#include <QMenu>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextObjectInterface>
#include <QUrl>
#include <QVariant>
#include <QTimer>
#include <QWidget>

#include <obs.h>

class QBoxLayout;
class QComboBox;
class QStackedLayout;
class PrompterView;
class QFontComboBox;
class QSpinBox;
class QToolButton;
class QMimeData;
class QTextCharFormat;
struct SelfTest;

// Rich text document that never loads anything: no images, style sheets or
// other resources from files, network shares or data: URLs. Qt's default
// would read any local or \\server\share path named in a note's HTML, and a
// share path would also send the Windows login hash to that server.
class SafeDocument : public QTextDocument {
	Q_OBJECT

public:
	using QTextDocument::QTextDocument;

protected:
	QVariant loadResource(int type, const QUrl &name) override;
};

// Draws nothing for images and never loads them. Qt's own image handler
// opens any file or share path an <img> names, even when the document refuses
// to load it, so the note's layout uses this one instead.
class NoImageHandler : public QObject, public QTextObjectInterface {
	Q_OBJECT
	Q_INTERFACES(QTextObjectInterface)

public:
	using QObject::QObject;
	QSizeF intrinsicSize(QTextDocument *, int, const QTextFormat &) override { return QSizeF(0, 0); }
	void drawObject(QPainter *, const QRectF &, QTextDocument *, int, const QTextFormat &) override {}
};

// Returns the HTML with every image and background image removed, read in a
// document that cannot load anything. Used for every note before it is shown.
QString sanitizeNoteHtml(const QString &html);

// Text box that pastes plain text, so pasted words take the note's font and
// the OBS theme colours instead of whatever a web page or document carried.
// Only text can be pasted or dropped: no files, images or embedded objects.
class NoteEdit : public QTextEdit {
	Q_OBJECT

public:
	explicit NoteEdit(QWidget *parent = nullptr);

	bool askBeforeLargePaste = true;

protected:
	friend struct SelfTest;
	bool canInsertFromMimeData(const QMimeData *source) const override;
	void insertFromMimeData(const QMimeData *source) override;
	QVariant loadResource(int type, const QUrl &name) override;
};

struct Note {
	QString name;
	QString html;
	int wpm = 140; // prompter speed, words per minute
};

class ClipboardDock : public QWidget {
	Q_OBJECT

public:
	explicit ClipboardDock(QWidget *parent = nullptr);
	~ClipboardDock() override;

	void save();
	// Called when OBS is closing, before the hotkey system goes away.
	void unregisterHotkeys();

	enum HotkeyAction { HotkeyPlayPause, HotkeyFaster, HotkeySlower, HotkeyTop, HotkeyCount };
	void onHotkey(int action);

private:
	friend struct SelfTest;
	void buildUi();
	void load();
	void addDefaultNote();
	void refreshNoteList();
	void showNote(int index);
	void storeCurrent();
	void scheduleSave();

	void addNote();
	void renameNote();
	void deleteNote();
	void copyNote();

	void mergeFormat(const QTextCharFormat &format);
	void clearProperty(int property);
	void pickColor();
	void clearFormatting();
	void setLocked(bool locked);
	void syncToolbar();
	void refreshIcons();
	void showMenuBelow(QToolButton *button, QMenu *menu);
	void openPrompter();
	void closePrompter();
	void registerHotkeys();
	void fitNoteRow();

protected:
	void changeEvent(QEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:

	QComboBox *noteSelect = nullptr;
	QToolButton *playButton = nullptr;
	QWidget *noteButtons = nullptr;
	QBoxLayout *noteRow = nullptr;
	QWidget *notesPage = nullptr;
	QStackedLayout *pages = nullptr;
	PrompterView *prompter = nullptr;
	int prompterSize = 26;
	obs_data_t *keptKeys = nullptr; // last hotkey bindings, kept for saves after OBS drops them
	obs_hotkey_id hotkeys[HotkeyCount] = {OBS_INVALID_HOTKEY_ID, OBS_INVALID_HOTKEY_ID, OBS_INVALID_HOTKEY_ID,
					       OBS_INVALID_HOTKEY_ID};
	QToolButton *addButton = nullptr;
	QToolButton *renameButton = nullptr;
	QToolButton *deleteButton = nullptr;
	QToolButton *copyButton = nullptr;
	QToolButton *lockButton = nullptr;

	QFontComboBox *fontSelect = nullptr;
	QSpinBox *sizeSelect = nullptr;
	QToolButton *boldButton = nullptr;
	QToolButton *italicButton = nullptr;
	QToolButton *underlineButton = nullptr;
	QToolButton *colorButton = nullptr;
	QToolButton *alignButton = nullptr;
	QToolButton *clearButton = nullptr;
	QWidget *formatBar = nullptr;
	QMenu *colorMenu = nullptr;
	QMenu *alignMenu = nullptr;
	QColor shownColor;
	Qt::Alignment shownAlign = Qt::AlignLeft;
	bool refreshingIcons = false;

	NoteEdit *editor = nullptr;

	QList<Note> notes;
	int current = -1;
	bool locked = false;
	bool loading = false;
	QTimer saveTimer;
};
