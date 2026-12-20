#pragma once

#include <QList>
#include <QString>
#include <QMetaType>

struct ShortcutItem {
	QString displayKey;
	QString rawKey;
	QString command;
	QString description;
};

struct SystemKeySnapshot {
	bool repeatEnabled = true;
	int repeatDelayMs = 500;
	int repeatRate = 20;
	QString currentLayout;
	QString reservedToggleShortcut;
	bool repeatToggleSupported = false;
	bool toggleAvailable = false;
	QString toggleUnavailableReason;
	QList<ShortcutItem> shortcuts;
};

Q_DECLARE_METATYPE(ShortcutItem)
Q_DECLARE_METATYPE(SystemKeySnapshot)
