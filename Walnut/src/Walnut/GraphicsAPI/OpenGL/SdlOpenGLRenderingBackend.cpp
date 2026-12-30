#include "OpenGLRenderingBackend.h"

#include <SDL3/SDL.h>

#include "OpenGLGraphics.h"

#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <Walnut/Image.h>

#include <iostream>

namespace Walnut
{
	SDL_GLContext g_SDLcontext = NULL;
	void OpenGLRenderingBackend::Init(WalnutWindowHandleType* windowHandle, bool /*enableValidation*/)
	{
		m_windowHandle = windowHandle;

		g_SDLcontext = SDL_GL_CreateContext(m_windowHandle);
		if (g_SDLcontext == NULL)
		{
			std::cout << "Failed to create SDL GL context: " << SDL_GetError() << std::endl;
			assert(false);
			return;
		}
		SDL_GL_MakeCurrent(m_windowHandle, g_SDLcontext);		
		m_windowFramebuffer = static_cast<uint32_t>(SDL_GetNumberProperty(SDL_GetWindowProperties(m_windowHandle),
			SDL_PROP_WINDOW_UIKIT_OPENGL_FRAMEBUFFER_NUMBER, 0));

		GraphicsAPI::OpenGL::SetupOpenGL((void*)SDL_GL_GetProcAddress);
		
	}

	void OpenGLRenderingBackend::SetupWindow(int width, int height)
	{
		GraphicsAPI::OpenGL::SetupViewport(width, height);
	}

	bool OpenGLRenderingBackend::NeedToResizeWindow()
	{
		return false;
	}

	void OpenGLRenderingBackend::ResizeWindow(int width, int height)
	{
	}

	void OpenGLRenderingBackend::CreateImGuiPipeline()
	{
		ImGui_ImplSDL3_InitForOpenGL(m_windowHandle, g_SDLcontext);
#ifdef WALNUT_OPENGL_ES
		auto result = ImGui_ImplOpenGL3_Init("#version 300 es");
		assert(result);
#else
		auto result = ImGui_ImplOpenGL3_Init("#version 410");
		assert(result);
#endif
	}

	void OpenGLRenderingBackend::StartImGuiFrame()
	{
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL3_NewFrame();
	}

	void OpenGLRenderingBackend::DestroyImGuiPipeline()
    {
		ImGui_ImplOpenGL3_Shutdown();
		ImGui_ImplSDL3_Shutdown();
    }

    void OpenGLRenderingBackend::FrameEnd()
    {
    }

    void OpenGLRenderingBackend::FramePresent()
	{
		SDL_GL_SwapWindow(m_windowHandle);
	}

	void OpenGLRenderingBackend::GetFramebufferSize(int& width, int& height)
	{
		SDL_GetWindowSizeInPixels(m_windowHandle, &width, &height);
	}

	WalnutWindowHandleType* OpenGLRenderingBackend::GetWindowHandle()
	{
		return m_windowHandle;
	}

	void OpenGLRenderingBackend::Shutdown()
	{

	}

	void OpenGLRenderingBackend::Cleanup()
	{
		SDL_GL_DestroyContext(g_SDLcontext);
	}

}