qt_add_executable(control_service
	main.cpp
	ControlService.h
	ControlService.cpp
	IControlBackend.h
	ControlBackendFactory.h
	${PROJECT_SOURCE_DIR}/common/ipc_common/ControlTypes.h
)

target_include_directories(control_service PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/common/ipc_common
)
target_link_libraries(control_service PRIVATE ipc_common Qt6::Core)

if(WIN32)
	target_sources(control_service PRIVATE
		platform/windows/ControlBackendWin.h
		platform/windows/ControlBackendWin.cpp
	)
	target_link_libraries(control_service PRIVATE WindowsApp ole32)
	target_compile_definitions(control_service PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
elseif(UNIX AND NOT APPLE)
	target_sources(control_service PRIVATE
		platform/linux/ControlBackendLinux.h
		platform/linux/ControlBackendLinux.cpp
	)
else()
	message(FATAL_ERROR "Unsupported platform for control_service")
endif()

target_compile_options(control_service PRIVATE
	$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
	$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
