cmake_minimum_required(VERSION 3.22)
project(MixPrep VERSION 0.4.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
# Pinned to the commit behind tag 9.0.7 so builds are repeatable.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(MixPrepRules NAMESPACE MixPrepData SOURCES rules/default.json)

# The engine has no UI code, so the app and a later plugin can share it.
set(ENGINE_SOURCES
    engine/NamingRules.cpp
    engine/NameParser.cpp
    engine/AudioAnalyzer.cpp
    engine/SessionScanner.cpp
    engine/GapFinder.cpp
    engine/Exporter.cpp
    engine/SongFile.cpp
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
mixprep_add_tool(mixprep_tests tests/Tests.cpp)

enable_testing()
add_test(NAME engine COMMAND mixprep_tests)
