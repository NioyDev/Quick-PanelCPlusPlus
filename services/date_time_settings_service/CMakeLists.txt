qt_add_executable(date_time_settings_service
	main.cpp
	DateTimeSettingsService.h
	DateTimeSettingsService.cpp
	IDateTimeSettingsBackend.h
	DateTimeSettingsBackendFactory.h
)

target_include_directories(date_time_settings_service PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/common/ipc_common
)
target_link_libraries(date_time_settings_service PRIVATE ipc_common Qt6::Core)

if(WIN32)
	target_sources(date_time_settings_service PRIVATE
		platform/windows/DateTimeSettingsBackendWin.h
		platform/windows/DateTimeSettingsBackendWin.cpp
	)
elseif(UNIX AND NOT APPLE)
	target_sources(date_time_settings_service PRIVATE
		platform/linux/DateTimeSettingsBackendLinux.h
		platform/linux/DateTimeSettingsBackendLinux.cpp
	)
else()
	message(FATAL_ERROR "Unsupported platform for date_time_settings_service")
endif()

target_compile_options(date_time_settings_service PRIVATE
	$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
	$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
