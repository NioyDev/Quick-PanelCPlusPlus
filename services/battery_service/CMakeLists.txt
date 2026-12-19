qt_add_executable(battery_service
	main.cpp
	BatteryService.h
	BatteryService.cpp
	IBatteryBackend.h
	BatteryBackendFactory.h
	BatteryBackendFactory.cpp
	${PROJECT_SOURCE_DIR}/src/Interfaz/ISystemBattery.h
)

target_include_directories(battery_service PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(battery_service PRIVATE ipc_common Qt6::Core Qt6::Concurrent)

if(WIN32)
	target_sources(battery_service PRIVATE
		platform/windows/BatteryBackendWin.h
		platform/windows/BatteryBackendWin.cpp
		platform/windows/WinSystemBattery.h
		platform/windows/WinSystemBattery.cpp
	)
	target_link_libraries(battery_service PRIVATE Setupapi)
	target_compile_definitions(battery_service PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
elseif(UNIX AND NOT APPLE)
	find_package(Qt6 6.8.3 QUIET COMPONENTS DBus)
	target_sources(battery_service PRIVATE
		platform/linux/BatteryBackendLinux.h
		platform/linux/BatteryBackendLinux.cpp
	)
	if(TARGET Qt6::DBus)
		target_link_libraries(battery_service PRIVATE Qt6::DBus)
		target_compile_definitions(battery_service PRIVATE QUICKPANEL_HAS_QTDBUS)
	endif()
else()
	message(FATAL_ERROR "Unsupported platform for battery_service")
endif()

target_compile_options(battery_service PRIVATE
	$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
	$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
