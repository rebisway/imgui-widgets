# imgui-widgets - static libraries of widgets for Dear ImGui:
#   imgui_widgets  input widgets for property forms
#   imgui_md       Markdown renderer (md4c), zoomable canvas, floating images, diagrams (imgui-md/)
#   imgui_prose    prose editor with spans, wrapping and scroll synchronisation (imgui-prose/)
# Use: add_subdirectory(<imgui-widgets> imgui-widgets) and link the targets. They need Dear ImGui: they link imgui_app when that
# target exists (imgui-app, which includes Dear ImGui), else set IMGUI_WIDGETS_IMGUI_DIR and compile Dear ImGui yourself.
cmake_minimum_required(VERSION 3.16)
project(imgui_widgets LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(IMGUI_WIDGETS_IMGUI_DIR "" CACHE PATH "Dear ImGui folder (only when the target imgui_app does not exist)")
# The examples and demos open a window: they use imgui-app, added from IMGUI_WIDGETS_APP_DIR
option(IMGUI_WIDGETS_EXAMPLE "Build the example and the demos of imgui-md and imgui-prose" OFF)
set(IMGUI_WIDGETS_APP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../imgui-app" CACHE PATH "Folder of imgui-app")
if(IMGUI_WIDGETS_EXAMPLE AND NOT TARGET imgui_app)
	add_subdirectory(${IMGUI_WIDGETS_APP_DIR} imgui-app)
endif()

add_library(imgui_widgets STATIC src/imgui_widgets.cpp)
target_include_directories(imgui_widgets PUBLIC include)

add_library(imgui_md STATIC
	imgui-md/src/imgui_md.cpp
	imgui-md/src/imgui_md_diagram.cpp
	imgui-md/third/md4c/md4c.c)
target_include_directories(imgui_md PUBLIC imgui-md/include PRIVATE imgui-md/third/md4c)

add_library(imgui_prose STATIC imgui-prose/src/imgui_prose.cpp)
target_include_directories(imgui_prose PUBLIC imgui-prose/include)

foreach(target imgui_widgets imgui_md imgui_prose)
	if(TARGET imgui_app)
		target_link_libraries(${target} PUBLIC imgui_app)
	elseif(EXISTS "${IMGUI_WIDGETS_IMGUI_DIR}/imgui.h")
		target_include_directories(${target} PUBLIC ${IMGUI_WIDGETS_IMGUI_DIR})
	else()
		message(FATAL_ERROR "imgui-widgets: add imgui-app first or set IMGUI_WIDGETS_IMGUI_DIR")
	endif()
	if(MSVC)
		target_compile_options(${target} PRIVATE /utf-8 /W3)
	endif()
endforeach()
if(MSVC)
	set_source_files_properties(imgui-md/third/md4c/md4c.c PROPERTIES COMPILE_OPTIONS "/w")
endif()

if(IMGUI_WIDGETS_EXAMPLE)
	add_executable(imgui_widgets_example example/main.cpp)
	target_link_libraries(imgui_widgets_example PRIVATE imgui_widgets imgui_app)
	# the demos set up GLFW and Dear ImGui themselves; imgui_app brings both. Fonts: DejaVu in fonts/
	add_executable(imgui_md_demo imgui-md/demo/main.cpp)
	target_compile_definitions(imgui_md_demo PRIVATE IMGUI_MD_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts")
	target_link_libraries(imgui_md_demo PRIVATE imgui_md imgui_app)
	add_executable(imgui_prose_demo imgui-prose/demo/main.cpp)
	target_compile_definitions(imgui_prose_demo PRIVATE IMGUI_PROSE_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts")
	target_link_libraries(imgui_prose_demo PRIVATE imgui_prose imgui_app)
endif()
