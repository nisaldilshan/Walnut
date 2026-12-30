#pragma once

#include "../../RenderingBackend.h"

namespace Walnut {

class OpenGLRenderingBackend : public RenderingBackend
{
public:
	OpenGLRenderingBackend();
	~OpenGLRenderingBackend();
	OpenGLRenderingBackend(const OpenGLRenderingBackend&) = delete;
	OpenGLRenderingBackend& operator=(const OpenGLRenderingBackend&) = delete;
	OpenGLRenderingBackend(OpenGLRenderingBackend&&) = delete;
	OpenGLRenderingBackend& operator=(OpenGLRenderingBackend&&) = delete;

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
	bool ReadFramePixels(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height) override;
	void FramePresent() override;
	void WaitIdle() override;
	WalnutWindowHandleType* GetWindowHandle() override;
	void Shutdown() override;
	void Cleanup() override;

private:
	void GetFramebufferSize(int& width, int& height);

	uint32_t m_extensions_count = 0;
	const char** m_extensions = nullptr;
	WalnutWindowHandleType* m_windowHandle = nullptr;
	uint32_t m_imageRenderShaderProgram = 0;
	uint32_t m_emptyVAO = 0;
	uint32_t m_windowFramebuffer = 0; // not 0 on iOS, where SDL creates the window's framebuffer
};


}
