#include "Application.h"

//
// Adapted from Dear ImGui Vulkan example
//

#include <algorithm>
#include <iostream>
#include <thread>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder
#include <imgui_freetype.h>

#include "RenderingBackend.h"

// Emedded font
#include "ImGui/Inter-Regular.embed"

namespace Walnut {

// Font size at 100% desktop scaling. The UI scale is applied on top through style.FontScaleDpi.
static constexpr float k_BaseFontSize = 16.0f;

// RedrawMode::OnDemand: frames drawn after an event. ImGui can take more than one frame to settle, e.g. a window
// sized from its contents, or a press and release that arrive together and are processed one frame apart.
static constexpr int k_FramesAfterEvent = 3;
// RedrawMode::OnDemand: how often frames are drawn without events while an ImGui widget is hovered or in use, so
// tooltips appear after their delay and the text cursor blinks.
static constexpr std::chrono::milliseconds k_ImGuiInteractionFrameInterval(250);

	
void Application::PushLayer(const std::shared_ptr<Layer>& layer)
{
	if (!layer)
		return;

	m_LayerChanges.push_back({ LayerChange::Type::Push, layer });
	ApplyLayerChangesIfNotRunning();
}

void Application::PopLayer()
{
	m_LayerChanges.push_back({ LayerChange::Type::PopTop, nullptr });
	ApplyLayerChangesIfNotRunning();
}

void Application::PopLayer(const std::shared_ptr<Layer>& layer)
{
	if (!layer)
		return;

	// Pushed but not attached yet: dropped, so the layer never gets OnAttach
	auto pending = std::find_if(m_LayerChanges.begin(), m_LayerChanges.end(), [&](const LayerChange& change)
	{
		return change.Action == LayerChange::Type::Push && change.Target == layer;
	});
	if (pending != m_LayerChanges.end())
	{
		m_LayerChanges.erase(pending);
		return;
	}

	m_LayerChanges.push_back({ LayerChange::Type::Pop, layer });
	ApplyLayerChangesIfNotRunning();
}

void Application::InitImGui()
{
	// Setup Dear ImGui context
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;       // Enable Keyboard Controls
	//io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;           // Enable Docking
	io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;         // Enable Multi-Viewport / Platform Windows
	//io.ConfigViewportsNoAutoMerge = true;
	//io.ConfigViewportsNoTaskBarIcon = true;
	io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

	// Rasterize with FreeType instead of ImGui's default stb_truetype, which does no hinting: glyph stems
	// fall between pixels and come out gray and soft on 100% (96 DPI) displays. Light hinting snaps them
	// to the pixel grid vertically only, like the "slight" hinting most Linux desktops use, which keeps
	// the font's shapes and spacing.
	io.Fonts->SetFontLoader(ImGuiFreeType::GetFontLoader());
	io.Fonts->FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;

	// Load default font. The atlas renders glyphs on demand at whatever size is used, so one font covers every scale.
	ImFontConfig fontConfig;
	fontConfig.FontDataOwnedByAtlas = false;
	io.FontDefault = io.Fonts->AddFontFromMemoryTTF((void*)g_InterRegular, sizeof(g_InterRegular), k_BaseFontSize, &fontConfig);

	ApplyUIScale(QueryUIScale());
}

void Application::ApplyUIScale(float scale)
{
	if (scale <= 0.0f)
		scale = 1.0f;
	m_UIScale = scale;
	std::cout << "UI scale: " << scale << std::endl;

	// Rebuild the style from scratch so repeated scale changes do not compound.
	ImGuiStyle& style = ImGui::GetStyle();
	style = ImGuiStyle();
	ImGui::StyleColorsDark(&style);
	//ImGui::StyleColorsClassic(&style);

	// When viewports are enabled we tweak WindowRounding/WindowBg so platform windows can look identical to regular ones.
	if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
	{
		style.WindowRounding = 0.0f;
		style.Colors[ImGuiCol_WindowBg].w = 1.0f;
	}

	style.FontSizeBase = k_BaseFontSize;
	style.ScaleAllSizes(scale); // padding, spacing, rounding, scrollbars, ...
	style.FontScaleDpi = scale;
}

void Application::OnUIScaleChanged()
{
	if (!m_Specification.UseImGui || !ImGui::GetCurrentContext())
		return;

	const float scale = QueryUIScale();
	if (scale != m_UIScale)
		ApplyUIScale(scale);
}

void Application::SetupImGuiForOneIteration()
{
	static ImGuiDockNodeFlags dockspace_flags = ImGuiDockNodeFlags_None;

	// We are using the ImGuiWindowFlags_NoDocking flag to make the parent window not dockable into,
	// because it would be confusing to have two docking targets within each others.
	ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDocking;
	if (m_MenubarCallback)
		window_flags |= ImGuiWindowFlags_MenuBar;

	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
	window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

	// When using ImGuiDockNodeFlags_PassthruCentralNode, DockSpace() will render our background
	// and handle the pass-thru hole, so we ask Begin() to not render a background.
	if (dockspace_flags & ImGuiDockNodeFlags_PassthruCentralNode)
		window_flags |= ImGuiWindowFlags_NoBackground;

	// Important: note that we proceed even if Begin() returns false (aka window is collapsed).
	// This is because we want to keep our DockSpace() active. If a DockSpace() is inactive,
	// all active windows docked into it will lose their parent and become undocked.
	// We cannot preserve the docking relationship between an active window and an inactive docking, otherwise
	// any change of dockspace/settings would lead to windows being stuck in limbo and never being visible.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	static bool dockspaceOpen = true;

	ImGui::Begin("DockSpace Demo", &dockspaceOpen, window_flags);
	ImGui::PopStyleVar();
	ImGui::PopStyleVar(2);

	// Submit the DockSpace
	ImGuiIO &io = ImGui::GetIO();
	if (io.ConfigFlags & ImGuiConfigFlags_DockingEnable)
	{
		ImGuiID dockspace_id = ImGui::GetID("VulkanAppDockspace");
		// The node exists once imgui.ini restored it or the default layout was built.
		if (m_DockLayoutCallback && ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
		{
			ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
			ImGui::DockBuilderSetNodeSize(dockspace_id, ImGui::GetContentRegionAvail());
			m_DockLayoutCallback(dockspace_id);
			ImGui::DockBuilderFinish(dockspace_id);
		}
		ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), dockspace_flags);
	}

	LayerStackOnGui();

	ImGui::End();
}

void updateGui() 
{
	static float f = 0.0f;
	static int counter = 0;
	static bool show_demo_window = true;
	static bool show_another_window = false;
	static ImVec4 clear_color = ImVec4(0.45f, 0.55f, 0.60f, 1.00f);

	ImGui::Begin("Hello, world!");                                // Create a window called "Hello, world!" and append into it.

	ImGui::Text("This is some useful text.");                     // Display some text (you can use a format strings too)
	ImGui::Checkbox("Demo Window", &show_demo_window);            // Edit bools storing our window open/close state
	ImGui::Checkbox("Another Window", &show_another_window);

	ImGui::SliderFloat("float", &f, 0.0f, 1.0f);                  // Edit 1 float using a slider from 0.0f to 1.0f
	ImGui::ColorEdit3("clear color", (float*)&clear_color);       // Edit 3 floats representing a color

	if (ImGui::Button("Button"))                                  // Buttons return true when clicked (most widgets return true when edited/activated)
		counter++;
	ImGui::SameLine();
	ImGui::Text("counter = %d", counter);

	ImGuiIO& io = ImGui::GetIO();
	ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);
	ImGui::End();	
}

void Application::SetMenubarCallback(const std::function<void()> &menubarCallback)
{
	m_MenubarCallback = menubarCallback;
}

void Application::SetDefaultDockLayoutCallback(const std::function<void(uint32_t dockspaceId)>& dockLayoutCallback)
{
	m_DockLayoutCallback = dockLayoutCallback;
}

void Application::CaptureNextFrame(const FrameCaptureCallback& callback)
{
	m_FrameCaptureCallback = callback;
}

void Application::CaptureFrameIfRequested()
{
	if (!m_FrameCaptureCallback)
		return;

	// Cleared before the call so the callback can request another capture.
	FrameCaptureCallback callback = std::move(m_FrameCaptureCallback);
	m_FrameCaptureCallback = nullptr;

	std::vector<uint8_t> pixels;
	uint32_t width = 0, height = 0;
	if (m_RenderingBackend->ReadFramePixels(pixels, width, height))
		callback(pixels.data(), width, height);
	else
		callback(nullptr, 0, 0);
}

void Application::Close()
{
	m_Running = false;
}

void Application::RequestRedraw()
{
	m_RedrawRequested.store(true);
	// The main thread checks for requests before it waits, so only other threads have to wake it up. A request
	// made just before the main thread waits is not lost: the wake-up event is already queued then.
	if (std::this_thread::get_id() != m_MainThreadId)
		WakeEventLoop();
}

bool Application::TakeDueFrame(std::chrono::steady_clock::time_point now)
{
	if (m_RedrawRequested.exchange(false))
		m_FramesToDraw = std::max(m_FramesToDraw, 1);

	// Input that ImGui has not processed yet. Also how input is noticed in the browser, where it arrives through
	// callbacks between animation frames instead of waking up a wait.
	if (m_Specification.UseImGui && ImGui::GetCurrentContext() && !ImGui::GetCurrentContext()->InputEventsQueue.empty())
		m_FramesToDraw = std::max(m_FramesToDraw, 1);

	if (now >= m_TimedFrame)
	{
		m_TimedFrame = std::chrono::steady_clock::time_point::max();
		m_FramesToDraw = std::max(m_FramesToDraw, 1);
	}

	if (m_FramesToDraw == 0)
		return false;
	--m_FramesToDraw;
	return true;
}

void Application::ScheduleFramesAfterEvent()
{
	m_FramesToDraw = std::max(m_FramesToDraw, k_FramesAfterEvent);
}

void Application::ScheduleTimedFrame(std::chrono::steady_clock::time_point now)
{
	// Read between frames: these report the state of the frame just drawn
	const bool imguiInteraction = m_Specification.UseImGui && ImGui::GetCurrentContext()
		&& (ImGui::IsAnyItemActive() || ImGui::IsAnyItemHovered());
	m_TimedFrame = imguiInteraction ? now + k_ImGuiInteractionFrameInterval : std::chrono::steady_clock::time_point::max();
}

void Application::WaitForDueFrame()
{
	const auto now = std::chrono::steady_clock::now();
	if (TakeDueFrame(now))
		return;

	double timeoutSeconds = -1.0; // until an event
	if (m_TimedFrame != std::chrono::steady_clock::time_point::max())
		timeoutSeconds = std::chrono::duration<double>(m_TimedFrame - now).count();
	WaitForEvents(timeoutSeconds);

	// Woken up by an event, by RequestRedraw() from another thread or by the timeout: draw either way
	ScheduleFramesAfterEvent();
	TakeDueFrame(std::chrono::steady_clock::now());

	// The time spent waiting is not part of the next time step
	m_LastFrameTimePoint = std::chrono::steady_clock::now();
}

WalnutWindowHandleType* Application::GetWindowHandle() const
{
	return m_RenderingBackend->GetWindowHandle();
}

void Application::SetSleepAmount(std::chrono::milliseconds sleepAmount)
{
	m_SleepAmount = sleepAmount;
}

void Application::SetMainImageHandle(uint64_t handle)
{
	m_MainImageHandle = handle;
}

uint32_t Application::GetFramebufferWidth() const
{
	return m_FramebufferWidth;
}

uint32_t Application::GetFramebufferHeight() const
{
	return m_FramebufferHeight;
}

void Application::ApplyLayerChangesIfNotRunning()
{
	// Before Run() there is no frame to wait for, so a layer is attached as soon as it is pushed
	if (!m_Running)
		ApplyLayerChanges();
}

void Application::ApplyLayerChanges()
{
	// Taken out first: layers that push or pop from OnAttach or OnDetach queue changes for the next frame
	std::vector<LayerChange> changes;
	changes.swap(m_LayerChanges);

	// Pops first, so a layer is detached before its replacement is attached
	bool gpuIdle = false;
	for (LayerChange& change : changes)
	{
		if (change.Action == LayerChange::Type::Push)
			continue;

		// Not kept in the change, so the layer can be destroyed right after it is detached
		std::shared_ptr<Layer> target = std::move(change.Target);
		auto it = m_LayerStack.end();
		if (change.Action == LayerChange::Type::Pop)
			it = std::find(m_LayerStack.begin(), m_LayerStack.end(), target);
		else if (!m_LayerStack.empty())
			it = std::prev(m_LayerStack.end());
		target.reset();
		if (it == m_LayerStack.end())
			continue;

		// The last frames may still be rendering with the layer's resources, e.g. an image drawn through ImGui.
		// Once per batch is enough: the uploads and frees done by OnDetach wait for the GPU themselves.
		if (!gpuIdle)
		{
			m_RenderingBackend->WaitIdle();
			gpuIdle = true;
		}
		std::shared_ptr<Layer> layer = std::move(*it);
		m_LayerStack.erase(it);
		layer->OnDetach();
		// layer is released here, so it is destroyed before the next change unless the client still holds it
	}

	for (LayerChange& change : changes)
	{
		if (change.Action != LayerChange::Type::Push)
			continue;

		m_LayerStack.push_back(change.Target);
		change.Target->OnAttach();
	}
}

void Application::LayerStackOnUpdate()
{
	ApplyLayerChanges();

	for (auto& layer : m_LayerStack)
		layer->OnUpdate(m_TimeStep);
}

void Application::LayerStackOnGui()
{
	if (m_MenubarCallback)
	{
		if (ImGui::BeginMenuBar())
		{
			m_MenubarCallback();
			ImGui::EndMenuBar();
		}
	}

	for (auto& layer : m_LayerStack)
		layer->OnUIRender();
}

void Application::LayerStackShutdown()
{
	// Layers still queued were never attached, so they are not detached either
	m_LayerChanges.clear();

	if (!m_LayerStack.empty())
		m_RenderingBackend->WaitIdle();

	std::vector<std::shared_ptr<Layer>> layers = std::move(m_LayerStack);
	m_LayerStack.clear();
	for (auto& layer : layers)
		layer->OnDetach();
	// Changes queued by OnDetach have nothing left to apply to
	m_LayerChanges.clear();
	for (auto& layer : layers)
		layer.reset();
}

}
