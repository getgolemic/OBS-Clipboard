/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QList>
#include <QString>
#include <QTextEdit>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QFontComboBox;
class QSpinBox;
class QToolButton;
class QMimeData;
class QTextCharFormat;
struct SelfTest;

// Text box that pastes plain text, so pasted words take the note's font and
// the OBS theme colours instead of whatever a web page or document carried.
class NoteEdit : public QTextEdit {
	Q_OBJECT

public:
	using QTextEdit::QTextEdit;

	bool askBeforeLargePaste = true;

protected:
	friend struct SelfTest;
	void insertFromMimeData(const QMimeData *source) override;
};

struct Note {
	QString name;
	QString html;
};

class ClipboardDock : public QWidget {
	Q_OBJECT

public:
	explicit ClipboardDock(QWidget *parent = nullptr);
	~ClipboardDock() override;

	void save();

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

	QComboBox *noteSelect = nullptr;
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

	NoteEdit *editor = nullptr;

	QList<Note> notes;
	int current = -1;
	bool locked = false;
	bool loading = false;
	QTimer saveTimer;
};
