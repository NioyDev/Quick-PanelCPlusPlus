#include "DisplayBrightnessBackendFactory.h"

std::unique_ptr<IDisplayBrightnessBackend> createDisplayBrightnessBackend()
{
	return createPlatformDisplayBrightnessBackend();
}
