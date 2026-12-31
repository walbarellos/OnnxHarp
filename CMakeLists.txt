cmake_minimum_required(VERSION 3.20)
project(air_harp_cpp VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
find_package(raylib REQUIRED)
find_package(OpenCV REQUIRED COMPONENTS core imgproc videoio dnn)

add_executable(air_harp
    src/main.cpp
    src/core/KarplusStrongSynth.cpp
    src/core/StringPhysics.cpp
    src/core/GestureEngine.cpp
    src/core/SongGuide.cpp
    src/data/HandTracker.cpp
    src/ui/Renderer.cpp
    src/persistence/PresetStore.cpp
    src/persistence/LandmarkCsv.cpp
)

target_include_directories(air_harp PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(air_harp PRIVATE
    raylib
    ${OpenCV_LIBS}
    Threads::Threads
    dl
    m
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(air_harp PRIVATE -Wall -Wextra -O2)
endif()

# Headless automated GestureEngine FSM + CSV Replay test suite
enable_testing()
add_executable(test_gestures
    tests/test_gestures.cpp
    src/core/KarplusStrongSynth.cpp
    src/core/StringPhysics.cpp
    src/core/GestureEngine.cpp
    src/persistence/LandmarkCsv.cpp
)
target_include_directories(test_gestures PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(test_gestures PRIVATE Threads::Threads dl m)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_gestures PRIVATE -Wall -Wextra -O2)
endif()
add_test(NAME GestureFsmCsvTests COMMAND test_gestures WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
