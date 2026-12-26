cmake_minimum_required(VERSION 3.22)
project(MixPrep VERSION 0.32.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Build the C++ runtime in, so the Windows programs need nothing else installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
# Pinned to the commit behind tag 9.0.7 so builds are repeatable.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)
FetchContent_MakeAvailable(JUCE)

# The licences of what others made, from the very versions that are built in.
set(LICENCES ${CMAKE_CURRENT_BINARY_DIR}/Licences.txt)
set(LICENCES_TEXT "These parts of MixPrep were made by others, who have nothing to do with it.\n")
function(mixprep_add_licence name file)
    file(READ "${file}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    string(REPEAT "=" 72 rule)
    set(LICENCES_TEXT "${LICENCES_TEXT}\n${rule}\n${name}\n${rule}\n\n${text}" PARENT_SCOPE)
endfunction()
set(MODULES ${JUCE_SOURCE_DIR}/modules)
get_directory_property(JUCE_NUMBER DIRECTORY ${JUCE_SOURCE_DIR} DEFINITION JUCE_VERSION)
string(APPEND LICENCES_TEXT "\nJUCE ${JUCE_NUMBER}, copyright (c) Raw Material Software Limited. https://juce.com/legal\n\n"
    "This software is based in part on the work of the Independent JPEG Group.\n\n"
    "The drawings of DAW logos are based on fontaudio by @fefanto (https://github.com/fefanto/fontaudio), under CC BY 4.0 "
    "(https://creativecommons.org/licenses/by/4.0/), with colours added, and on Simple Icons (https://simpleicons.org), under CC0. "
    "The names and logos belong to their owners.\n")
mixprep_add_licence("Nunito (the font)" ${CMAKE_CURRENT_SOURCE_DIR}/app/fonts/Nunito-OFL.txt)
mixprep_add_licence("FLAC" "${MODULES}/juce_audio_formats/codecs/flac/Flac Licence.txt")
mixprep_add_licence("libogg" ${MODULES}/juce_audio_formats/codecs/ogg/COPYING)
mixprep_add_licence("libvorbis" ${MODULES}/juce_audio_formats/codecs/vorbis/COPYING)
mixprep_add_licence("Opus" ${MODULES}/juce_audio_formats/codecs/opus/opus/COPYING)
mixprep_add_licence("opusfile" ${MODULES}/juce_audio_formats/codecs/opus/opusfile/COPYING)
mixprep_add_licence("libopusenc" ${MODULES}/juce_audio_formats/codecs/opus/libopusenc/COPYING)
mixprep_add_licence("HarfBuzz" ${MODULES}/juce_graphics/fonts/harfbuzz/COPYING)
mixprep_add_licence("SheenBidi" ${MODULES}/juce_graphics/unicode/sheenbidi/LICENSE)
mixprep_add_licence("LunaSVG" ${MODULES}/juce_graphics/drawables/lunasvg/LICENSE)
mixprep_add_licence("PlutoVG" ${MODULES}/juce_graphics/drawables/lunasvg/plutovg/LICENSE)
mixprep_add_licence("libpng" ${MODULES}/juce_graphics/image_formats/pnglib/LICENSE)
mixprep_add_licence("libwebp" ${MODULES}/juce_graphics/image_formats/libwebp/COPYING)
mixprep_add_licence("zlib" ${MODULES}/juce_core/zip/zlib/LICENSE)
file(CONFIGURE OUTPUT ${LICENCES} CONTENT "@LICENCES_TEXT@" @ONLY)

# Texts and rules, for the engine.
juce_add_binary_data(MixPrepRules NAMESPACE MixPrepData SOURCES rules/default.json CHANGES.md ${LICENCES})
juce_add_binary_data(MixPrepFonts NAMESPACE MixPrepFonts HEADER_NAME MixPrepFonts.h
    SOURCES app/fonts/Nunito-Bold.ttf app/fonts/Nunito-Black.ttf)
juce_add_binary_data(MixPrepImages NAMESPACE MixPrepImages HEADER_NAME MixPrepImages.h SOURCES app/icon/logo.png app/icon/tile.png)

# The engine has no UI code, so the app and a later plugin can share it.
set(ENGINE_SOURCES
    engine/About.cpp
    engine/NamingRules.cpp
    engine/AudioFile.cpp
    engine/PlaybackSource.cpp
    engine/SongMixer.cpp
    engine/NameParser.cpp
    engine/AudioAnalyzer.cpp
    engine/SessionScanner.cpp
    engine/SessionEditor.cpp
    engine/SongMemory.cpp
    engine/DemoSong.cpp
    engine/GapFinder.cpp
    engine/Buses.cpp
    engine/Align.cpp
    engine/Cuts.cpp
    engine/Loading.cpp
    engine/Levels.cpp
    engine/Panning.cpp
    engine/Compare.cpp
    engine/FinalCheck.cpp
    engine/Mix.cpp
    engine/Exporter.cpp
    engine/SongFile.cpp
    engine/ReaperFile.cpp
    engine/StoredZip.cpp
    engine/Daws.cpp
    engine/Report.cpp)

function(mixprep_add_tool target)
    juce_add_console_app(${target} PRODUCT_NAME ${target} NEEDS_CURL FALSE)
    target_sources(${target} PRIVATE ${ENGINE_SOURCES} ${ARGN})
    target_include_directories(${target} PRIVATE engine)
    target_compile_definitions(${target} PRIVATE
        JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_STANDALONE_APPLICATION=1
        MIXPREP_VERSION="${PROJECT_VERSION}")
    target_link_libraries(${target}
        PRIVATE MixPrepRules juce::juce_core juce::juce_audio_basics juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endfunction()

mixprep_add_tool(mixprep cli/Main.cpp)
mixprep_add_tool(mixprep_tests tests/Tests.cpp app/SoundOutput.cpp)
target_include_directories(mixprep_tests PRIVATE app)
target_compile_definitions(mixprep_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(mixprep_tests PRIVATE juce::juce_audio_devices)

juce_add_gui_app(MixPrepApp
    PRODUCT_NAME "MixPrep"
    COMPANY_NAME "MixPrep"
    BUNDLE_ID com.mixprep.app
    NEEDS_CURL FALSE)
target_sources(MixPrepApp PRIVATE ${ENGINE_SOURCES} app/Main.cpp app/MainComponent.cpp app/MixerView.cpp app/NameBubble.cpp app/LevelsView.cpp app/PanView.cpp app/AlignTimeline.cpp app/AlignView.cpp app/WaveTiles.cpp app/CutView.cpp app/LoadingCard.cpp app/MixFollower.cpp app/References.cpp app/ReferenceView.cpp app/FinalCheckView.cpp app/RowParts.cpp app/ColourPicker.cpp app/Controls.cpp app/DawIcons.cpp app/ExportView.cpp app/StemList.cpp app/Look.cpp app/SoftShapes.cpp app/HelpView.cpp app/HomeView.cpp app/PageView.cpp app/Pictures.cpp app/Player.cpp app/SettingsView.cpp app/SoundOutput.cpp app/Splash.cpp app/TitleBar.cpp app/WaveView.cpp)
target_include_directories(MixPrepApp PRIVATE engine app)
target_compile_definitions(MixPrepApp PRIVATE
    JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 MIXPREP_VERSION="${PROJECT_VERSION}")
target_link_libraries(MixPrepApp
    PRIVATE MixPrepRules MixPrepFonts MixPrepImages juce::juce_audio_devices juce::juce_audio_formats juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(WIN32)
    # Not JUCE's ICON_BIG: that would leave out sizes, and make the small ones from a large picture.
    target_sources(MixPrepApp PRIVATE app/icon/MixPrep.rc)
    set_source_files_properties(app/icon/MixPrep.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/app/icon/MixPrep.ico)
    target_link_libraries(MixPrepApp PRIVATE dwmapi)
endif()

enable_testing()
add_test(NAME engine COMMAND mixprep_tests)
