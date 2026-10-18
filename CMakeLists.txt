cmake_minimum_required(VERSION 3.16)
project(emoji_picker LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick Network)
qt_policy(SET QTP0001 NEW)

qt_add_executable(emoji-picker
  main.cpp
)

qt_add_qml_module(emoji-picker
  URI EmojiPicker
  VERSION 1.0
  QML_FILES
    Main.qml
)

target_link_libraries(emoji-picker PRIVATE
  Qt6::Core
  Qt6::Gui
  Qt6::Qml
  Qt6::Quick
  Qt6::Network
)

install(TARGETS emoji-picker RUNTIME DESTINATION bin)
