walnut_add_imgui_backend(walnut-imgui-vulkan vulkan ${WALNUT_VULKAN_TARGET})

###################################################################################################################################

add_library (walnut-graphics-vulkan STATIC
                    VulkanGraphics.cpp
                    VulkanImage.cpp
                    VulkanImageRenderPipeline.cpp
                    VulkanRenderingBackend.cpp
                )

target_include_directories(walnut-graphics-vulkan PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/Walnut/src>)
target_link_libraries(walnut-graphics-vulkan PUBLIC imgui::imgui walnut-imgui-vulkan)

if (WINDOWING_SYSTEM STREQUAL "SDL")
    target_sources(walnut-graphics-vulkan PRIVATE SdlVulkanRenderingBackend.cpp)
    target_link_libraries(walnut-graphics-vulkan PRIVATE SDL3::SDL3)
else()
    target_sources(walnut-graphics-vulkan PRIVATE GlfwVulkanRenderingBackend.cpp)
    target_link_libraries(walnut-graphics-vulkan PUBLIC glfw)
endif()

target_link_libraries(walnut-graphics-vulkan PUBLIC ${WALNUT_VULKAN_TARGET})
if(IOS)
    # MoltenVK adds methods to Metal's classes in Objective-C categories, which the linker leaves out of a static
    # library without this
    target_link_options(walnut-graphics-vulkan INTERFACE -ObjC)
endif()

if(vulkan-validationlayers_FOUND)
    # Create a custom target that echoes the path during the build step
    add_custom_target(PrintVulkanLayerPath ALL
        COMMAND ${CMAKE_COMMAND} -E echo "VK_LAYER_PATH for validation layers is: $<IF:$<CONFIG:Debug>,${vulkan-validationlayers_PACKAGE_FOLDER_DEBUG},Disabled for non debug builds>"
    )
endif()
