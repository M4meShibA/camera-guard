cmake_minimum_required(VERSION 3.20)
project(camera_guard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# vcpkg(vcpkg.json)で入るライブラリ
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(OpenCV CONFIG REQUIRED)

add_executable(camera_guard
    src/main.cpp
    src/common/config.cpp
    src/common/logger.cpp
    src/capture/reconnecting_capture.cpp
    src/detector/yolo_dnn_detector.cpp
    src/detector/detection_worker.cpp
)

target_include_directories(camera_guard PRIVATE src)
target_link_libraries(camera_guard PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    ${OpenCV_LIBS}
)

if(MSVC)
    # /utf-8: ソース内の日本語を正しく扱う
    target_compile_options(camera_guard PRIVATE /W4 /utf-8)
else()
    target_compile_options(camera_guard PRIVATE -Wall -Wextra)
endif()
