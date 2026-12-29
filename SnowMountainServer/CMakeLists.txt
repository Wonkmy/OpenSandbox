cmake_minimum_required(VERSION 3.22)
project(SnowMountainServer LANGUAGES C CXX)

# 独立构建，不引入单机解决方案、图形库或场景烘焙工具。
add_subdirectory(../SnowMountainNet "${CMAKE_CURRENT_BINARY_DIR}/net")
add_executable(SnowMountainServer src/main.cpp src/RoomServer.cpp src/RoomConfig.cpp)
target_include_directories(SnowMountainServer PRIVATE include)
target_link_libraries(SnowMountainServer PRIVATE SnowMountainNet)
configure_file(../vendor/enet/LICENSE enet-LICENSE.txt COPYONLY)
configure_file(rooms.ini rooms.ini COPYONLY)
if(CMAKE_CONFIGURATION_TYPES)
    add_custom_command(TARGET SnowMountainServer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/rooms.ini" "$<TARGET_FILE_DIR:SnowMountainServer>/rooms.ini"
        VERBATIM)
endif()

option(SNOW_ROOM_CONSOLE "Build the manual room client" ON)
if(SNOW_ROOM_CONSOLE)
    find_package(Threads REQUIRED)
    add_executable(SnowMountainRoomConsole tools/RoomConsole.cpp)
    target_link_libraries(SnowMountainRoomConsole PRIVATE SnowMountainNet Threads::Threads)
    if(MINGW)
        target_link_options(SnowMountainRoomConsole PRIVATE -municode)
    endif()
endif()
