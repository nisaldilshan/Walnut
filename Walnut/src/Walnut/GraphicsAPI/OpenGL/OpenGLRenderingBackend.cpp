#include "OpenGLRenderingBackend.h"

#include "OpenGLGraphics.h"

#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

#ifdef WALNUT_OPENGL_ES
#define WALNUT_GLSL_VERSION "#version 300 es\nprecision mediump float;\n"
#else
#define WALNUT_GLSL_VERSION "#version 330 core\n"
#endif

namespace Walnut
{ 
    GLuint CompileShader(GLenum type, const std::string_view source) 
	{
		GLuint id = glCreateShader(type);
		const char* src = source.data();
		glShaderSource(id, 1, &src, nullptr);
		glCompileShader(id);

		int result;
		glGetShaderiv(id, GL_COMPILE_STATUS, &result);
		if (result == GL_FALSE) 
		{
			int length;
			glGetShaderiv(id, GL_INFO_LOG_LENGTH, &length);
			std::vector<char> message(length);
			glGetShaderInfoLog(id, length, &length, message.data());
			
			std::cerr << "Failed to compile " 
					<< (type == GL_VERTEX_SHADER ? "vertex" : "fragment") 
					<< " shader!" << std::endl;
			std::cerr << message.data() << std::endl;
			
			glDeleteShader(id);
			return 0;
		}

		return id;
	}

	GLuint CreateShaderProgram(const std::string_view vertexShaderSrc, const std::string_view fragmentShaderSrc) 
	{
		GLuint program = glCreateProgram();
		GLuint vs = CompileShader(GL_VERTEX_SHADER, vertexShaderSrc);
		GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fragmentShaderSrc);

		// Attach and link them together
		glAttachShader(program, vs);
		glAttachShader(program, fs);
		glLinkProgram(program);

		// Error handling for linking
		int result;
		glGetProgramiv(program, GL_LINK_STATUS, &result);
		if (result == GL_FALSE) 
		{
			int length;
			glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
			std::vector<char> message(length);
			glGetProgramInfoLog(program, length, &length, message.data());
			
			std::cerr << "Failed to link shader program!" << std::endl;
			std::cerr << message.data() << std::endl;
			
			glDeleteProgram(program);
			return 0;
		}

		// Always detach and delete the individual shaders once linked
		// They are now baked into the program object and just taking up memory
		glDetachShader(program, vs);
		glDetachShader(program, fs);
		glDeleteShader(vs);
		glDeleteShader(fs);

		return program;
	}

	OpenGLRenderingBackend::OpenGLRenderingBackend()
	{}

	OpenGLRenderingBackend::~OpenGLRenderingBackend()
	{}

	void OpenGLRenderingBackend::CreateMainImagePipeline()
    {
		glGenVertexArrays(1, &m_emptyVAO);

		constexpr std::string_view vertexSrc = WALNUT_GLSL_VERSION R"(
			out vec2 v_TexCoord;
			void main() {
				v_TexCoord = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
				gl_Position = vec4(v_TexCoord * 2.0 - 1.0, 0.0, 1.0);
			}
		)";

		constexpr std::string_view fragmentSrc = WALNUT_GLSL_VERSION R"(
			layout(location = 0) out vec4 color;
			in vec2 v_TexCoord;
			uniform float u_TilingFactor;
			uniform sampler2D u_Texture;
			void main() {
				color = texture(u_Texture, v_TexCoord * u_TilingFactor);
			}
		)";

		m_imageRenderShaderProgram = CreateShaderProgram(vertexSrc, fragmentSrc);

		if (m_imageRenderShaderProgram == 0) {
			assert(false && "Shader program creation failed!");
		}

		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glDisable(GL_DEPTH_TEST);
    }

    void OpenGLRenderingBackend::DestroyMainImagePipeline()
    {
		if (m_imageRenderShaderProgram != 0)
		{
			glDeleteProgram(m_imageRenderShaderProgram);
			m_imageRenderShaderProgram = 0;
		}
		if (m_emptyVAO != 0)
		{
			glDeleteVertexArrays(1, &m_emptyVAO);
			m_emptyVAO = 0;
		}
    }

    void OpenGLRenderingBackend::FrameBegin()
    {
#ifndef WALNUT_OPENGL_UIKIT
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
#endif
		glDisable(GL_SCISSOR_TEST);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
    }

    void OpenGLRenderingBackend::FrameRender(uint64_t imageHandle)
    {
		if (imageHandle == 0)
			return;

#ifndef WALNUT_OPENGL_UIKIT
		// UIKit has no default framebuffer: SDL keeps the window's framebuffer object bound
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
#endif
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_SCISSOR_TEST);

		// Bind your texture to texture unit 0
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(imageHandle));

		// Bind your shader and textures via uniforms
		glUseProgram(m_imageRenderShaderProgram);
		glUniform1i(glGetUniformLocation(m_imageRenderShaderProgram, "u_Texture"), 0);
		glUniform1f(glGetUniformLocation(m_imageRenderShaderProgram, "u_TilingFactor"), 1.0f); 

		glBindVertexArray(m_emptyVAO); // Bind the empty VAO
		// Draw exactly 3 vertices. The Vertex Shader handles the rest!
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindVertexArray(0); // Unbind the VAO
	}

	void OpenGLRenderingBackend::FrameRenderImGui(void* draw_data)
	{
#ifndef WALNUT_OPENGL_ES // OpenGL ES has no GL_FRAMEBUFFER_SRGB
		glDisable(GL_FRAMEBUFFER_SRGB); // <--- DISABLE THIS for ImGui
#endif
		ImGui_ImplOpenGL3_RenderDrawData((ImDrawData*)draw_data);
	}

	bool OpenGLRenderingBackend::ReadFramePixels(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height)
	{
		int w = 0, h = 0;
		GetFramebufferSize(w, h);
		if (w <= 0 || h <= 0)
			return false;

		std::vector<uint8_t> bottomUp(size_t(w) * h * 4);
#ifdef WALNUT_OPENGL_UIKIT
		// The window's framebuffer object, which SDL keeps bound
		glReadBuffer(GL_COLOR_ATTACHMENT0);
#else
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glReadBuffer(GL_BACK);
#endif
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bottomUp.data());
		if (glGetError() != GL_NO_ERROR)
			return false;

		// OpenGL's first row is the bottom one
		const size_t rowSize = size_t(w) * 4;
		pixels.resize(bottomUp.size());
		for (int y = 0; y < h; y++)
			std::copy_n(&bottomUp[(h - 1 - y) * rowSize], rowSize, &pixels[y * rowSize]);

		width = w;
		height = h;
		return true;
	}

	void OpenGLRenderingBackend::WaitIdle()
	{
		glFinish();
	}

} // namespace Walnut
