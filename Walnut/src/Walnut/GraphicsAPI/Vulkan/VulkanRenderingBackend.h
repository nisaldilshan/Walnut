#pragma once

#include "../../RenderingBackend.h"

#include <vulkan/vulkan.h>

namespace GraphicsAPI
{
	class VulkanImageRenderPipeline;
}

namespace Walnut {

class VulkanRenderingBackend : public RenderingBackend
{
public:
	VulkanRenderingBackend();
	~VulkanRenderingBackend();
	VulkanRenderingBackend(const VulkanRenderingBackend&) = delete;
	VulkanRenderingBackend& operator=(const VulkanRenderingBackend&) = delete;
	VulkanRenderingBackend(VulkanRenderingBackend&&) = delete;
	VulkanRenderingBackend& operator=(VulkanRenderingBackend&&) = delete;

	void Init(WalnutWindowHandleType* windowHandle, bool enableValidation) override;
	void SetupWindow(int width, int height) override;
	bool NeedToResizeWindow() override;
	void ResizeWindow(int width, int height) override;
	void CreateImGuiPipeline() override;
	void DestroyImGuiPipeline() override;
	void CreateMainImagePipeline() override;
	void DestroyMainImagePipeline() override;
	void StartImGuiFrame() override;
	void FrameBegin() override;
	void FrameRender(uint64_t imageHandle) override;
	void FrameRenderImGui(void* draw_data) override;
	void FrameEnd() override;
	bool IsFrameActive() const override;
	bool ReadFramePixels(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height) override;
	void FramePresent() override;
	void OnEnterForeground() override;
	void WaitIdle() override;
	WalnutWindowHandleType* GetWindowHandle() override;
	void Shutdown() override;
	void Cleanup() override;

private:
	// Creates the window's Vulkan surface with the windowing library. Defined in SdlVulkanRenderingBackend.cpp and
	// GlfwVulkanRenderingBackend.cpp.
	bool CreateWindowSurface(VkSurfaceKHR* surface);
	void UpdatePipelinesForRenderPass(bool forceUpdate);

	WalnutWindowHandleType* m_windowHandle = nullptr;
	bool m_imguiInitialized = false;
	VkFormat m_pipelineSurfaceFormat = VK_FORMAT_UNDEFINED;
	VkDescriptorSetLayout m_mainImageDescriptorSetLayout = VK_NULL_HANDLE;
	std::unique_ptr<GraphicsAPI::VulkanImageRenderPipeline> m_imageRenderPipeline;
};


}
