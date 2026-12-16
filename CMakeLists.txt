cmake_minimum_required(VERSION 3.16)
project(raven_app C)

if(APPLE)
	enable_language(OBJC)
elseif(WIN32)
	enable_language(RC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
	# the C runtime inside the .exe (/MT): it runs without the Visual C++ redistributable.
	# Set before Raven so that both use the same one.
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(third_party/Raven)

# ---------------------------------------------------------------------------
#  Sources: src/ is the same everywhere; platform/<os>/ is what the system adds
# ---------------------------------------------------------------------------

set(APP_SOURCES
	src/main.c
	src/nav.c
	src/demos.c
	src/ide.c
	src/popover.c
	src/datatable.c
	src/segmented.c
	src/reorder.c
	src/omnibar.c
	src/modal.c
	src/tooltip.c
	src/vlist.c
	src/canvas_demo.c
	src/http.c
	src/roundlist.c
	src/scroll_contain.c
	src/multiwindow.c
	src/selftest.c
	platform/native.h
)

if(APPLE)
	set(APP_PLATFORM macos)
	list(APPEND APP_SOURCES
		platform/macos/native_menu_macos.m
		platform/macos/native_macos.m)
elseif(WIN32)
	set(APP_PLATFORM windows)
	list(APPEND APP_SOURCES
		platform/windows/win32_util.c
		platform/windows/win32_util.h
		platform/windows/native_win32.c
		platform/windows/native_menu_win32.c
		platform/windows/native_files_win32.c
		platform/windows/native_notify_win32.c
		platform/windows/native_http_win32.c
		platform/windows/app.rc
		platform/common/json_pretty.c
		platform/common/json_pretty.h)
else()
	set(APP_PLATFORM stub)
	list(APPEND APP_SOURCES platform/stub/native_stub.c)
endif()
set(APP_PLATFORM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform/${APP_PLATFORM}")

add_executable(raven_app ${APP_SOURCES})
target_link_libraries(raven_app PRIVATE raven::raven)
target_include_directories(raven_app PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/src"
	"${CMAKE_CURRENT_SOURCE_DIR}/platform"
	"${CMAKE_CURRENT_SOURCE_DIR}/platform/common"
	"${APP_PLATFORM_DIR}")

# where main.xml and the strings of the system live, so live reload follows the
# source files and not copies
target_compile_definitions(raven_app PRIVATE
	APP_UI_DIR="${CMAKE_CURRENT_SOURCE_DIR}/src"
	APP_PLATFORM_DIR="${APP_PLATFORM_DIR}")

# ---------------------------------------------------------------------------
#  macOS: an application bundle
# ---------------------------------------------------------------------------

if(APPLE)
	target_link_libraries(raven_app PRIVATE "-framework AppKit" "-framework UserNotifications" "-framework UniformTypeIdentifiers")
	set_source_files_properties(platform/macos/native_menu_macos.m platform/macos/native_macos.m PROPERTIES COMPILE_FLAGS "-fobjc-arc")

	# An application bundle (raven_app.app): the Notification Center and the
	# Dock only serve bundles with an identifier. Signed ad hoc so that macOS
	# keeps the permission given to its notifications.
	set_target_properties(raven_app PROPERTIES
		MACOSX_BUNDLE TRUE
		MACOSX_BUNDLE_BUNDLE_NAME "Raven Components"
		MACOSX_BUNDLE_GUI_IDENTIFIER "dev.raven.components"
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/Info.plist.in")
	add_custom_command(TARGET raven_app POST_BUILD
		COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:raven_app>"
		COMMENT "Signing raven_app.app ad hoc")
endif()

# ---------------------------------------------------------------------------
#  Windows 10 and 11
# ---------------------------------------------------------------------------

if(WIN32)
	# the API of Windows 10; anything newer is looked up at run time (GetProcAddress)
	target_compile_definitions(raven_app PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A000000)
	target_link_libraries(raven_app PRIVATE user32 gdi32 shell32 ole32 uuid advapi32 winhttp runtimeobject)

	# Debug keeps a console for the messages on stderr; the other builds are a
	# window only (the GUI subsystem), as a Windows app is.
	if(MSVC)
		target_compile_definitions(raven_app PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
		# app.rc embeds app.manifest: the linker must not add its own
		target_link_options(raven_app PRIVATE /MANIFEST:NO
			$<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup>)
	else()
		# no libgcc / libwinpthread DLLs beside the .exe
		target_link_options(raven_app PRIVATE -static
			$<$<NOT:$<CONFIG:Debug>>:-mwindows>)
	endif()
endif()

# ---------------------------------------------------------------------------
#  The strings of each system: the same keys everywhere, and every @key used
#  by the XML and the C code defined. Checked when CMake runs: at the first
#  configure, and again whenever a strings.csv changes (CMAKE_CONFIGURE_DEPENDS).
# ---------------------------------------------------------------------------

function(app_check_strings)
	set(platforms macos windows stub)
	set(all_keys "")
	foreach(platform IN LISTS platforms)
		set(table "${CMAKE_CURRENT_SOURCE_DIR}/platform/${platform}/strings.csv")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${table}")
		file(READ "${table}" content)
		# a key starts a line; the lines of a multi-line value never start with "word,"
		string(REGEX MATCHALL "(^|\n)[A-Za-z][A-Za-z0-9_.]*," found "${content}")
		set(keys "")
		foreach(match IN LISTS found)
			string(REGEX REPLACE "^\n?([^,]*),$" "\\1" key "${match}")
			list(APPEND keys "${key}")
		endforeach()
		set(keys_${platform} "${keys}")
		list(APPEND all_keys ${keys})
	endforeach()
	list(REMOVE_DUPLICATES all_keys)

	set(problems "")
	foreach(platform IN LISTS platforms)
		foreach(key IN LISTS all_keys)
			list(FIND keys_${platform} "${key}" index)
			if(index EQUAL -1)
				string(APPEND problems "\n  platform/${platform}/strings.csv has no key '${key}'")
			endif()
		endforeach()
	endforeach()

	# the keys used: Text="@key" in the XML, "@key" and Rtr("key") / Rtr_format("key" in C
	# (not configure dependencies themselves: a run of CMake at each edit of C would slow every build)
	file(GLOB_RECURSE used_files "${CMAKE_CURRENT_SOURCE_DIR}/src/*.xml" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
	foreach(file IN LISTS used_files)
		file(READ "${file}" content)
		string(REGEX MATCHALL "\"@[a-z][A-Za-z0-9_.]*\"|Rtr(_format)?\\(\"[a-z][A-Za-z0-9_.]*\"" uses "${content}")
		foreach(use IN LISTS uses)
			string(REGEX REPLACE "^(\"@|Rtr(_format)?\\(\")([^\"]*)\"$" "\\3" key "${use}")
			list(FIND all_keys "${key}" index)
			if(index EQUAL -1)
				file(RELATIVE_PATH where "${CMAKE_CURRENT_SOURCE_DIR}" "${file}")
				string(APPEND problems "\n  ${where} uses '${key}', which no strings.csv defines")
			endif()
		endforeach()
	endforeach()

	if(problems)
		message(FATAL_ERROR "The strings of the systems do not match:${problems}")
	endif()
endfunction()
app_check_strings()

message(STATUS "raven_app: platform/${APP_PLATFORM}")
