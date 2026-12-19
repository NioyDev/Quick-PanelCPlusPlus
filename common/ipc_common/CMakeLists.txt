add_library(ipc_common STATIC
	BatteryTypes.h
	BluetoothTypes.h
	ControlTypes.h
	DisplayBrightnessTypes.h
	ServiceTypes.h
	BatteryJson.h
	BatteryJson.cpp
	IpcProtocol.h
	IpcProtocol.cpp
	IpcServer.h
	IpcServer.cpp
	IpcClient.h
	IpcClient.cpp
)

target_link_libraries(ipc_common PUBLIC Qt6::Core Qt6::Network)
target_include_directories(ipc_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
