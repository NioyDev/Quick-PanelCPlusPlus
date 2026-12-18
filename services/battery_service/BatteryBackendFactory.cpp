#include "BatteryBackendFactory.h"

std::unique_ptr<IBatteryBackend> createBatteryBackend()
{
	return createPlatformBatteryBackend();
}
