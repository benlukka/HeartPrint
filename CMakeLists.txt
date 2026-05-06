cmake_minimum_required(VERSION 4.1)
project(HeartPrint)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Bluetooth Network Sql NO_DEFAULT_PATH)

qt_standard_project_setup()

qt_add_executable(HeartPrint main.cpp
        BluetoothHandler.cpp
        BluetoothHandler.h
        MeasurementStore.cpp
        MeasurementStore.h
        PdfReport.cpp
        PdfReport.h
        StatusWindow.cpp
        StatusWindow.h
        Info.plist)

set_target_properties(HeartPrint PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
)
target_link_libraries(HeartPrint PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Bluetooth
        Qt6::Sql
)

if(APPLE)
    add_custom_command(TARGET HeartPrint POST_BUILD
            COMMAND codesign --force --deep --sign - $<TARGET_BUNDLE_DIR:HeartPrint>
            COMMENT "Ad-hoc signing HeartPrint.app so TCC binds Info.plist"
    )
endif()

