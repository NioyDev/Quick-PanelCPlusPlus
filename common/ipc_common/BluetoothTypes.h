#pragma once

#include <QList>
#include <QString>

struct BluetoothDeviceInfo {
	QString mac;
	QString name;
	bool connected = false;
};

struct BluetoothSnapshot {
	bool available = false;
	bool powered = false;
	QList<BluetoothDeviceInfo> devices;
	QString reason;
};
