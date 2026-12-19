qt_add_executable(bluetooth_service
	main.cpp
	BluetoothService.h
	BluetoothService.cpp
	IBluetoothBackend.h
	BluetoothBackendFactory.h
	${PROJECT_SOURCE_DIR}/common/ipc_common/BluetoothTypes.h
	${PROJECT_SOURCE_DIR}/src/Interfaz/ISystemBluetoothControl.h
)

target_include_directories(bluetooth_service PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/common/ipc_common
	${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(bluetooth_service PRIVATE ipc_common Qt6::Core)

if(WIN32)
	target_sources(bluetooth_service PRIVATE
		platform/windows/WinSystemBluetoothControl.h
		platform/windows/WinSystemBluetoothControl.cpp
	)
	target_link_libraries(bluetooth_service PRIVATE WindowsApp Bthprops ole32 oleaut32)
	target_compile_definitions(bluetooth_service PRIVATE
		_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
		WIN32_LEAN_AND_MEAN NOMINMAX
	)
elseif(UNIX AND NOT APPLE)
	target_sources(bluetooth_service PRIVATE
		platform/linux/LinuxSystemBluetoothControl.h
		platform/linux/LinuxSystemBluetoothControl.cpp
	)
else()
	message(FATAL_ERROR "Unsupported platform for bluetooth_service")
endif()

target_compile_options(bluetooth_service PRIVATE
	$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
	$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
