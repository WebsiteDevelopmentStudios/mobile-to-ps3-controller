cmake_minimum_required(VERSION 3.20)
project(mobile_to_ps3_controller C)

include(ps3-self)

# Network imports are explicit sys_net NIDs. libio supplies the LDD pad API.
ps3_prx_stub_library(sys_net_stub
    EXPORTS sys_net.yml
    ARCHIVE_NAME sys_net
    ABI ilp32)

add_executable(mobile_controller_plugin net_bridge.c)
target_compile_features(mobile_controller_plugin PRIVATE c_std_11)
target_compile_options(mobile_controller_plugin PRIVATE -Wall -Wextra -fno-jump-tables)
target_link_libraries(mobile_controller_plugin PRIVATE io lv2 sys_net_stub)
ps3_add_prx(mobile_controller_plugin
    NAME mobile_controller
    VERSION 1.0
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mobile_controller.prx"
    SIGN)

add_executable(mobile_controller_launcher launcher/main.c)
target_compile_features(mobile_controller_launcher PRIVATE c_std_11)
target_compile_options(mobile_controller_launcher PRIVATE -Wall -Wextra)
target_link_libraries(mobile_controller_launcher PRIVATE sysutil netctl_stub sysmodule_stub)
ps3_add_self(mobile_controller_launcher)

set(PKG_FILES "${CMAKE_CURRENT_BINARY_DIR}/pkg_files")
add_custom_command(TARGET mobile_controller_plugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PKG_FILES}/USRDIR"
    COMMAND ${CMAKE_COMMAND} -E copy
        "${CMAKE_CURRENT_BINARY_DIR}/mobile_controller.sprx"
        "${PKG_FILES}/USRDIR/mobile_controller.sprx"
    VERBATIM)

ps3_add_pkg(mobile_controller_launcher
    APPID "MPS300001"
    CONTENTID "UP0001-MPS300001_00-MOBILEPS3CTRL000"
    TITLE "Mobile to PS3 Controller"
    PKGFILES "${PKG_FILES}")
add_dependencies(mobile_controller_launcher_pkg mobile_controller_plugin)
