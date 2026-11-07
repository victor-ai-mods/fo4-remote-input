cmake_minimum_required(VERSION 3.21)

project(
	RemoteInput
	VERSION 1.1.0
	LANGUAGES CXX
)

if("${PROJECT_SOURCE_DIR}" STREQUAL "${PROJECT_BINARY_DIR}")
	message(FATAL_ERROR "in-source builds are not allowed")
endif()

# Static CRT: no dependency on the installed VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# A development tool for the test instances (Dev, NG and AE benches), not a mod. Two DLLs from one source, as in
# HUD Messages Fix: 1.10.163 (OG) + 1.10.984 (NG) on alandtse/CommonLibF4 and 1.11.x (AE) on libxse/commonlibf4.
# Both libraries are the Nearest Quest Tracker submodules (no second clone), as in fo4-pose-snapshot.
set(NQT_EXTERN "${PROJECT_SOURCE_DIR}/../fo4-nearest-quest-tracker/f4se_plugin/extern" CACHE PATH
	"extern/ of Nearest Quest Tracker: CommonLibF4 (victor-ai-mods fork) and commonlibf4-ae (libxse)")
option(RI_AE "build for Fallout 4 AE 1.11.x (libxse/commonlibf4)" OFF)
if(RI_AE)
	add_subdirectory("${NQT_EXTERN}/commonlibf4-ae/lib/commonlib-shared" commonlib-shared EXCLUDE_FROM_ALL)
	# libxse builds commonlibf4 with xmake only; same sources and settings as its xmake.lua.
	file(GLOB_RECURSE COMMONLIBF4_AE_SOURCES CONFIGURE_DEPENDS "${NQT_EXTERN}/commonlibf4-ae/src/*.cpp")
	add_library(commonlibf4-ae STATIC EXCLUDE_FROM_ALL ${COMMONLIBF4_AE_SOURCES})
	target_include_directories(commonlibf4-ae PUBLIC "${NQT_EXTERN}/commonlibf4-ae/include")
	target_link_libraries(commonlibf4-ae PUBLIC commonlib-shared)
	target_precompile_headers(commonlibf4-ae PRIVATE "${NQT_EXTERN}/commonlibf4-ae/include/F4SE/Impl/PCH.h")
	if(MSVC)
		target_compile_options(commonlib-shared PUBLIC /EHsc /permissive- /bigobj /utf-8 /Zc:preprocessor /Zc:enumTypes /Zc:templateScope)
	endif()
	set(COMMONLIB_TARGET commonlibf4-ae)
else()
	set(ENABLE_FALLOUT_F4 ON CACHE BOOL "" FORCE)
	set(ENABLE_FALLOUT_NG ON CACHE BOOL "" FORCE)
	set(ENABLE_FALLOUT_VR OFF CACHE BOOL "" FORCE)
	add_subdirectory("${NQT_EXTERN}/CommonLibF4/CommonLibF4" CommonLibF4 EXCLUDE_FROM_ALL)
	set(COMMONLIB_TARGET CommonLibF4::CommonLibF4)
endif()

configure_file(
	cmake/Version.h.in
	"${CMAKE_CURRENT_BINARY_DIR}/include/Version.h"
	@ONLY
)

add_library(
	"${PROJECT_NAME}"
	SHARED
	src/main.cpp
	src/Pipe.cpp
)

target_compile_features("${PROJECT_NAME}" PRIVATE cxx_std_23)
target_include_directories(
	"${PROJECT_NAME}"
	PRIVATE
	"${CMAKE_CURRENT_BINARY_DIR}/include"
	src
)
target_precompile_headers("${PROJECT_NAME}" PRIVATE src/PCH.h)
# Pipe.cpp includes <Windows.h>: no PCH there, so it stays away from CommonLibF4.
set_source_files_properties(src/Pipe.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
target_link_libraries("${PROJECT_NAME}" PRIVATE ${COMMONLIB_TARGET})
if(RI_AE)
	target_compile_definitions("${PROJECT_NAME}" PRIVATE RI_AE=1)
endif()

if(MSVC)
	target_compile_options("${PROJECT_NAME}" PRIVATE /W4 /utf-8 /Zc:preprocessor)
	target_link_options(
		"${PROJECT_NAME}"
		PRIVATE
		"$<$<CONFIG:Release>:/DEBUG:FULL;/OPT:REF;/OPT:ICF>"
	)
endif()
