# Pushes and pops layers while the application runs, see RedrawTest.cpp.
# Opens a window like the render test, so it needs a display and a GPU driver too.

add_executable(walnut-redraw-test RedrawTest.cpp)
target_link_libraries(walnut-redraw-test PRIVATE walnut)
# See tests/render/CMakeLists.txt
set_target_properties(walnut-redraw-test PROPERTIES BUILD_WITH_INSTALL_RPATH OFF)

if(RENDERER STREQUAL "WebGPU")
    target_copy_webgpu_binaries(walnut-redraw-test)
endif()
if(WIN32)
    add_custom_command(TARGET walnut-redraw-test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy -t "$<TARGET_FILE_DIR:walnut-redraw-test>" "$<TARGET_RUNTIME_DLLS:walnut-redraw-test>"
        COMMAND_EXPAND_LISTS
    )
endif()

# Run() never returns in the browser, so the test is only built there
if(NOT IS_EMSCRIPTEN)
    add_test(NAME redraw COMMAND walnut-redraw-test)
    set_tests_properties(redraw PROPERTIES
        # The Vulkan renderer prints validation layer messages with this prefix
        FAIL_REGULAR_EXPRESSION "\\[vulkan validation\\]"
        TIMEOUT 120
    )
endif()
