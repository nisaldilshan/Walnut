#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <Walnut/Application.h>
#if defined(__ANDROID__)
// SDL's Java activity calls SDL_main, defined at the end of this file
#elif defined(__APPLE__) && TARGET_OS_IPHONE
// Defines main(), which starts UIKit and calls SDL_main, defined at the end of this file
#include <SDL3/SDL_main.h>
#else
#include <Walnut/EntryPoint.h>
#endif
#include <Walnut/Random.h>
#include <Walnut/Timer.h>
#include <Walnut/RenderingBackend.h>
#include <Walnut/Image.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder

class ExampleLayer : public Walnut::Layer
{
public:
	ExampleLayer(Walnut::Application* app, bool useImGui)
		: appPtr(app), m_useImGui(useImGui)
	{
	}

	virtual void OnAttach() override
	{}

	virtual void OnDetach() override
	{
		if (!m_useImGui)
			appPtr->SetMainImageHandle(0);
		m_image.reset();
		delete[] m_imageData;
		m_imageData = nullptr;
	}

	virtual void OnUpdate(float ts) override
	{
		if (!m_useImGui) {
			MainImageRender();
		}
	}

	virtual void OnUIRender() override // This will be called only if UseImGui is set to true
	{
		ImGuiRender();
	}

	void MainImageRender()
    {
        Walnut::Timer timer;

		const uint32_t windowWidth = appPtr->GetFramebufferWidth();
		const uint32_t windowHeight = appPtr->GetFramebufferHeight();
		if (windowWidth == 0 || windowHeight == 0)
			return;

        if (!m_image ||
            windowWidth != m_image->GetWidth() ||
            windowHeight != m_image->GetHeight())
        {
			m_image.reset();
			m_image = std::make_shared<Walnut::Image>(windowWidth, windowHeight, Walnut::ImageFormat::RGBA);
            delete[] m_imageData;
            m_imageData = new uint32_t[windowWidth * windowHeight];
        }

        for (size_t i = 0; i < windowWidth * windowHeight; i++)
        {
            m_imageData[i] = Walnut::Random::UInt();
            m_imageData[i] |= 0xff000000; // remove randomnes from alpha channel
        }
		m_image->SetData(m_imageData);
		appPtr->SetMainImageHandle(m_image->GetHandle());

        m_lastRenderTime = timer.ElapsedMillis();
    }

	void ImGuiRender()
	{
		Walnut::Timer timer;

		ImGui::Begin("Settings");
        ImGui::Text("Last render: %.3fms", m_lastRenderTime);

		static int sleepAmountMs = 10;
        auto sleepAmountChanged = ImGui::SliderInt("SleepTime (ms)", &sleepAmountMs, 0, 50);
		if (sleepAmountChanged)
		{
			Walnut::Application::Get().SetSleepAmount(std::chrono::milliseconds(sleepAmountMs));
		}
		ImGui::End();

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("Viewport");
		const uint32_t viewportWidth = ImGui::GetContentRegionAvail().x;
        const uint32_t viewportHeight = ImGui::GetContentRegionAvail().y;
        if (m_image) {
            ImGui::Image(m_image->GetHandle(), {(float)m_image->GetWidth(),(float)m_image->GetHeight()});
		}
		ImGui::End();
        ImGui::PopStyleVar();

		ImGui::ShowDemoWindow();

		if (!m_image ||
            viewportWidth != m_image->GetWidth() ||
            viewportHeight != m_image->GetHeight())
        {
			m_image.reset();
			m_image = std::make_shared<Walnut::Image>(viewportWidth, viewportHeight, Walnut::ImageFormat::RGBA);
            delete[] m_imageData;
            m_imageData = new uint32_t[viewportWidth * viewportHeight];
        }

        for (size_t i = 0; i < viewportWidth * viewportHeight; i++)
        {
            m_imageData[i] = Walnut::Random::UInt();
            m_imageData[i] |= 0xff000000; // remove randomnes from alpha channel
        }

        m_image->SetData(m_imageData);

		m_lastRenderTime = timer.ElapsedMillis();
	}
private:
    std::shared_ptr<Walnut::Image> m_image;
    uint32_t* m_imageData = nullptr;
    float m_lastRenderTime = 0.0f;
	Walnut::Application* appPtr = nullptr;
	bool m_useImGui = true;
};

Walnut::Application* Walnut::CreateApplication(int argc, char** argv)
{
	Walnut::ApplicationSpecification spec;
	spec.Name = "Walnut Example";
	spec.Width = 1280;
	spec.Height = 720;
	spec.UseImGui = true;

	Walnut::Application* app = new Walnut::Application(spec);
	auto exampleLayer = std::make_shared<ExampleLayer>(app, spec.UseImGui);
	app->PushLayer(exampleLayer);
	// Used while there is no imgui.ini with a saved layout: on the first run, and always in the browser.
	// Viewport on the left, Settings on the top right, the ImGui demo below it.
	app->SetDefaultDockLayoutCallback([](uint32_t dockspaceId)
	{
		ImGuiID viewportId = dockspaceId;
		ImGuiID settingsId = ImGui::DockBuilderSplitNode(viewportId, ImGuiDir_Right, 0.3f, nullptr, &viewportId);
		ImGuiID demoId = ImGui::DockBuilderSplitNode(settingsId, ImGuiDir_Down, 0.75f, nullptr, &settingsId);
		ImGui::DockBuilderDockWindow("Viewport", viewportId);
		ImGui::DockBuilderDockWindow("Settings", settingsId);
		ImGui::DockBuilderDockWindow("Dear ImGui Demo", demoId);
	});
	app->SetMenubarCallback([app]()
	{
		assert(ImGui::GetCurrentContext()); // This will fail in windows if walnut shared lib is used
		if (ImGui::BeginMenu("File"))
		{
			if (ImGui::MenuItem("Exit"))
			{
				app->Close();
			}
			ImGui::EndMenu();
		}
	});

	return app;
}


#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
extern "C" int SDL_main(int argc, char *argv[])
{
    //Walnut::Application* app = Walnut::CreateApplication(argc, argv); // This is a function declared in Application.h
    //ImGuiIO& io = ImGui::GetIO();
    //io.FontGlobalScale = 2.2 * io.FontGlobalScale;
	static bool started = false;
	if (!started)
	{
		Walnut::Application* app = Walnut::CreateApplication(argc, argv);
		started = true;
		app->Run();
		delete app;
	}
    
    
    return 0;
}
#endif