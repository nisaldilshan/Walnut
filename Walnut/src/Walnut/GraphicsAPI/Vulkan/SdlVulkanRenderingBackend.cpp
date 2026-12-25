#include "VulkanRenderingBackend.h"

#include "VulkanGraphics.h"

#include <SDL3/SDL_vulkan.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <iostream>

namespace Walnut
{
    bool VulkanRenderingBackend::CreateWindowSurface(VkSurfaceKHR* surface)
    {
        // Fails on Android while the app is in the background, as the activity has no native window then
        if (!SDL_Vulkan_CreateSurface(m_windowHandle, GraphicsAPI::Vulkan::GetInstance(),
                                      GraphicsAPI::Vulkan::GetAllocator(), surface))
        {
            std::cerr << "SDL: Failed to create Vulkan surface: " << SDL_GetError() << "\n";
            return false;
        }
        return true;
    }

    void VulkanRenderingBackend::Init(WalnutWindowHandleType* windowHandle, bool enableValidation)
    {
        uint32_t sdl_extensions_count = 0;
        const char* const* sdl_extensions = SDL_Vulkan_GetInstanceExtensions(&sdl_extensions_count);
        if (*sdl_extensions == nullptr)
        {
            std::cerr << "SDL: Failed to get Vulkan instance extensions count!\n";
            assert(false);
            return;
        }
        
        std::vector<const char*> extensions;
        for (uint32_t n = 0; n < sdl_extensions_count; n++) {
            // if (std::string(sdl_extensions[n]) == "VK_KHR_portability_enumeration") { 
            //     // TODO: somehow vkCreateInstance function fails when this extension is present
            //     std::cout << "   SDL: Extension - " << sdl_extensions[n] << " skipping" << std::endl;
            //     continue;
            // }
            // else 
            {
                std::cout << "   SDL: Extension - " << sdl_extensions[n] << std::endl;
            }
            extensions.push_back(sdl_extensions[n]);
        }
        m_windowHandle = windowHandle;

        // Setup Vulkan
        GraphicsAPI::Vulkan::CreateDevice(extensions, GraphicsAPI::VulkanConfig{ enableValidation });
        // Create Window Surface
        if (!CreateWindowSurface(GraphicsAPI::Vulkan::GetSurface()))
            abort();
    }

    void VulkanRenderingBackend::CreateImGuiPipeline()
    {
        ImGui_ImplSDL3_InitForVulkan(m_windowHandle);

        ImGui_ImplVulkan_InitInfo init_info = {};
        init_info.Instance = GraphicsAPI::Vulkan::GetInstance();
        init_info.PhysicalDevice = GraphicsAPI::Vulkan::GetPhysicalDevice();
        init_info.Device = GraphicsAPI::Vulkan::GetDevice();
        init_info.QueueFamily = GraphicsAPI::Vulkan::GetQueueFamily();
        init_info.Queue = GraphicsAPI::Vulkan::GetQueue();
        init_info.PipelineCache = VK_NULL_HANDLE;
        init_info.DescriptorPool = GraphicsAPI::Vulkan::GetDescriptorPool();
        init_info.MinImageCount = GraphicsAPI::Vulkan::GetMinImageCount();
        init_info.ImageCount = GraphicsAPI::Vulkan::GetImageCount();
        init_info.Allocator = GraphicsAPI::Vulkan::GetAllocator();
        init_info.CheckVkResultFn = [](VkResult err) {
            if (err == 0)
                return;
            fprintf(stderr, "[vulkan] Error: VkResult = %d\n", err);
            if (err < 0)
                abort();
        };

        init_info.PipelineInfoMain.RenderPass = GraphicsAPI::Vulkan::GetRenderPass();
        init_info.PipelineInfoMain.Subpass = 0;
        init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        ImGui_ImplVulkan_Init(&init_info);
        ImGui_ImplVulkan_SetMinImageCount(GraphicsAPI::Vulkan::GetMinImageCount());
        m_imguiInitialized = true;
        m_pipelineSurfaceFormat = GraphicsAPI::Vulkan::GetSurfaceFormat();
    }

    void VulkanRenderingBackend::StartImGuiFrame()
    {
		ImGui_ImplVulkan_NewFrame();
		ImGui_ImplSDL3_NewFrame();
    }

    void VulkanRenderingBackend::DestroyImGuiPipeline()
    {
        m_imguiInitialized = false;
        m_pipelineSurfaceFormat = VK_FORMAT_UNDEFINED;
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplSDL3_Shutdown();
    }

}