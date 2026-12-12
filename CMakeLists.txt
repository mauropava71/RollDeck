cmake_minimum_required(VERSION 3.22)
project(RollDeck VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Di Ableton Link servono solo gli header: SOURCE_SUBDIR inesistente evita di compilare i suoi esempi.
FetchContent_Declare(link
    GIT_REPOSITORY https://github.com/Ableton/link.git
    GIT_TAG Link-4.1.1
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(link)
include(${link_SOURCE_DIR}/AbletonLinkConfig.cmake)

juce_add_gui_app(RollDeck
    PRODUCT_NAME "RollDeck"
    COMPANY_NAME "mauropava"
    BUNDLE_ID com.mauropava.rolldeck
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "RollDeck usa l'ingresso audio per applicare gli effetti."
    PLIST_TO_MERGE "<plist><dict><key>NSLocalNetworkUsageDescription</key><string>Serve ad Ableton Link per sincronizzarsi con rekordbox.</string></dict></plist>")

target_sources(RollDeck PRIVATE Source/Main.cpp Source/MainComponent.cpp)

target_compile_definitions(RollDeck PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RollDeck,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RollDeck,JUCE_VERSION>"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_ASIO=$<BOOL:${WIN32}>)

target_link_libraries(RollDeck PRIVATE
    juce::juce_audio_utils
    Ableton::Link
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

enable_testing()
add_executable(EngineTest Tests/EngineTest.cpp)
target_include_directories(EngineTest PRIVATE Source)
add_test(NAME EngineTest COMMAND EngineTest)
