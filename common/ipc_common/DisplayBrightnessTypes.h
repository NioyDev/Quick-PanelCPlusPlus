#pragma once

#include <QString>

struct DisplayBrightnessSnapshot {
	bool available = false;
	int percent = 0;
	QString reason;
};
