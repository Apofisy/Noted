cmake_minimum_required(VERSION 3.20)
project(Noted C CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "Noted currently requires Windows and the Win32 API.")
endif()

# The .cpp files are C++ only because the Direct2D, GDI+ and spell-checking
# headers have no C API.
set(NOTED_SOURCES
    src/main.c src/crash_report.c src/update.c src/update_ui.c src/update_ask.c src/excel_paste.c src/tables.c src/onenote.c src/onenote_ink.c src/links.c src/notes_file.c src/main_menu.c src/note_lock.c src/sealed_files.c src/reminder_picker.c src/emoji_picker.c src/code_dialog.c src/shapes.c src/i18n.c
    src/ai_ask.c src/ai_engine.c src/ai_setup.c src/ai_ui.c src/ocr.cpp
    src/ribbon_draw.cpp src/sketch.cpp src/picture_editor.cpp src/spell_review.cpp
    src/noted.rc)

set(NOTED_LIBS winhttp ws2_32 crypt32 wtsapi32
    user32 gdi32 comctl32 comdlg32 shell32 gdiplus ole32 advapi32 dwmapi uxtheme
    d2d1 dwrite windowscodecs bcrypt winmm shlwapi oleaut32)
if(MSVC)
    list(APPEND NOTED_LIBS runtimeobject) # text recognition (ocr.cpp), which needs C++17
    set_source_files_properties(src/ocr.cpp PROPERTIES COMPILE_OPTIONS "/std:c++17")
endif()

# Ask your notes runs llama.cpp, which needs Microsoft's Visual C++ files and does not bring them; not
# every PC has them. Noted carries the redistributable copies and puts them beside the engine.
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    set(NOTED_CRT "")
    foreach(file ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})
        get_filename_component(name "${file}" NAME)
        if(name MATCHES "^(msvcp140|vcruntime140|vcruntime140_1)\\.dll$")
            file(COPY "${file}" DESTINATION "${CMAKE_BINARY_DIR}/crt")
            list(APPEND NOTED_CRT "${CMAKE_BINARY_DIR}/crt/${name}")
        endif()
    endforeach()
    list(LENGTH NOTED_CRT found)
    if(NOT found EQUAL 3)
        message(FATAL_ERROR "Visual C++ redistributable files not found: add them in the Visual Studio Installer.")
    endif()
    set_source_files_properties(src/noted.rc PROPERTIES OBJECT_DEPENDS "${NOTED_CRT}")
endif()

# Noted.exe          the normal program (notes live in %APPDATA%\Noted)
# Noted-Portable.exe the same program, notes live in a "Noted-Data" folder next to it
# Noted-Setup.exe    installer/uninstaller, carries Noted.exe inside it
# Sounds, the picture and the icon are inside each .exe, so each is one file.
foreach(target Noted NotedPortable)
    add_executable(${target} WIN32 ${NOTED_SOURCES})
    target_compile_features(${target} PRIVATE c_std_11)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
    set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_link_libraries(${target} PRIVATE ${NOTED_LIBS})
    if(MSVC)
        target_include_directories(${target} PRIVATE "${CMAKE_BINARY_DIR}/crt")
        target_compile_definitions(${target} PRIVATE NOTED_CRT)
        target_compile_options(${target} PRIVATE /W4 /utf-8 $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
        # A .pdb with the program's debug information is made so that the technical report of an
        # error can be read. It stays with the builder; only the file name is stored in the program.
        target_link_options(${target} PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%)
    elseif(MINGW)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        target_link_options(${target} PRIVATE -municode)
        target_link_libraries(${target} PRIVATE m)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()
target_compile_definitions(NotedPortable PRIVATE NOTED_PORTABLE)
set_target_properties(NotedPortable PROPERTIES OUTPUT_NAME "Noted-Portable")

# NotedSign.exe: makes the release key and signs a release with it (not shipped).
add_executable(NotedSign tools/noted_sign.c src/update.c)
target_compile_definitions(NotedSign PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_compile_features(NotedSign PRIVATE c_std_11)
set_property(TARGET NotedSign PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(NotedSign PRIVATE src)
target_link_libraries(NotedSign PRIVATE winhttp bcrypt)
if(MSVC)
    target_compile_options(NotedSign PRIVATE /W4 /utf-8)
elseif(MINGW)
    target_link_options(NotedSign PRIVATE -municode)
endif()

# For trying a whole update on this PC: releases are read from another address and
# signed with a test key. Never publish a build made with these.
set(NOTED_TEST_UPDATE_URL "" CACHE STRING "Test builds only: where to look for releases")
set(NOTED_TEST_UPDATE_KEY "" CACHE FILEPATH "Test builds only: header with the test public key")
if(NOTED_TEST_UPDATE_URL)
    foreach(target Noted NotedPortable)
        target_compile_definitions(${target} PRIVATE NOTED_UPDATE_TEST
            "NOTED_UPDATE_BASE=L\"${NOTED_TEST_UPDATE_URL}\""
            "NOTED_UPDATE_KEY_FILE=\"${NOTED_TEST_UPDATE_KEY}\"")
    endforeach()
endif()

# The installer: Noted.exe is copied next to the build and packed into it.
add_executable(NotedSetup WIN32 src/setup.c src/i18n.c src/setup.rc)
target_compile_definitions(NotedSetup PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
set_property(TARGET NotedSetup PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_libraries(NotedSetup PRIVATE user32 gdi32 comdlg32 shell32 ole32 advapi32 uuid gdiplus)
set_target_properties(NotedSetup PROPERTIES OUTPUT_NAME "Noted-Setup")
target_include_directories(NotedSetup PRIVATE ${CMAKE_BINARY_DIR}/payload ${CMAKE_SOURCE_DIR}/src)
set_source_files_properties(src/setup.rc PROPERTIES OBJECT_DEPENDS
                            "${CMAKE_BINARY_DIR}/payload/Noted.exe;${CMAKE_SOURCE_DIR}/assets/lang/translations.tsv")
add_dependencies(NotedSetup Noted)
add_custom_command(TARGET Noted POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/payload
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:Noted> ${CMAKE_BINARY_DIR}/payload/Noted.exe)
if(MSVC)
    target_compile_options(NotedSetup PRIVATE /W4 /utf-8)
elseif(MINGW)
    target_link_options(NotedSetup PRIVATE -municode)
endif()

# Automated tests (no window needed): build the NotedTests target, then
#   ctest --test-dir build -C Release
enable_testing()
add_executable(NotedTests tests/tests.c tests/tests_tables.c tests/tests_onenote.c tests/tests_pixels.cpp tests/tests_update.c tests/tests_ask.c src/ai_ask.c src/update.c src/crash_report.c src/tables.c src/excel_paste.c src/onenote.c src/links.c src/notes_file.c src/note_lock.c src/sealed_files.c src/shapes.c src/picture_editor.cpp src/i18n.c)
target_compile_definitions(NotedTests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_compile_features(NotedTests PRIVATE c_std_11)
set_property(TARGET NotedTests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(NotedTests PRIVATE src)
target_link_libraries(NotedTests PRIVATE ${NOTED_LIBS})
if(MSVC)
    target_compile_options(NotedTests PRIVATE /utf-8)
endif()
add_test(NAME NotedTests COMMAND NotedTests)
