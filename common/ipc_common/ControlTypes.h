#pragma once

#include <QString>

struct MediaInfo {
	QString title;
	QString artist;
	QString artPath;
	bool isPlaying = false;
	bool sessionActive = false;
};

struct ControlSnapshot {
	bool volumeAvailable = false;
	int volumePercent = 0;
	QString volumeReason;
	MediaInfo media;
};
