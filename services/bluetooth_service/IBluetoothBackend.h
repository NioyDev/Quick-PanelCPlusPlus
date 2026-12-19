#pragma once

#include "BluetoothTypes.h"
#include "Interfaz/ISystemBluetoothControl.h"

class IBluetoothBackend : public ISystemBluetoothControl {
public:
	~IBluetoothBackend() override = default;
	virtual BluetoothSnapshot readSnapshot() = 0;
};
