// Runs an application with RedrawMode::OnDemand and checks when it draws frames:
//  - with no events and no requests, it stops drawing frames
//  - RequestRedraw() from another thread wakes it up at once
//  - RequestRedraw() from every OnUpdate draws a frame each time, like an animation
//  - the time spent waiting is not part of the time step
//
// Typing or moving the mouse over the window while the test runs draws frames, as it should, and fails the idle
// check. CI runs it on a virtual display without input.
//
// Exit code: 0 when all of these hold, 1 otherwise.

#include <Walnut/Application.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// Frames drawn after this much time without events count as idle frames. The time before it is left to the
// window's startup events (mapping, focus, first resize).
constexpr auto k_SettleTime = 700ms;
// When the other thread calls RequestRedraw()
constexpr auto k_RequestTime = 1500ms;
// Frames the animation draws by calling RequestRedraw() from OnUpdate
constexpr int k_AnimationFrames = 30;
// Gives up after this long, e.g. if a request never wakes the application up
constexpr auto k_Timeout = 20s;

struct Shared
{
	Clock::time_point Start;
	std::atomic<bool> Requested{ false };
	std::atomic<Clock::time_point> RequestedAt{ Clock::time_point() };
	std::atomic<bool> TimedOut{ false };
};

class OnDemandLayer : public Walnut::Layer
{
public:
	OnDemandLayer(Walnut::Application& app, Shared& shared) : m_App(app), m_Shared(shared) {}

	int IdleFrames = 0;
	double WakeLatencyMs = -1.0;
	int AnimationFrames = 0;
	float MaxAnimationTimeStep = 0.0f;
	double AnimationDurationMs = 0.0;

	void OnUpdate(float ts) override
	{
		const auto now = Clock::now();
		if (m_Shared.TimedOut)
		{
			m_App.Close();
			return;
		}

		if (!m_Shared.Requested)
		{
			if (now - m_Shared.Start >= k_SettleTime)
				IdleFrames++;
			return;
		}

		if (WakeLatencyMs < 0.0)
		{
			WakeLatencyMs = std::chrono::duration<double, std::milli>(now - m_Shared.RequestedAt.load()).count();
			m_AnimationStart = now;
		}
		else
		{
			// The first frame after waking up reports the time step of the frame before the wait
			MaxAnimationTimeStep = std::max(MaxAnimationTimeStep, ts);
		}

		if (AnimationFrames == k_AnimationFrames)
		{
			AnimationDurationMs = std::chrono::duration<double, std::milli>(now - m_AnimationStart).count();
			m_App.Close();
			return;
		}
		AnimationFrames++;
		m_App.RequestRedraw();
	}

private:
	Walnut::Application& m_App;
	Shared& m_Shared;
	Clock::time_point m_AnimationStart;
};

}

int main(int argc, char** argv)
{
	Walnut::ApplicationSpecification spec;
	spec.Name = "Walnut Redraw Test";
	spec.Width = 400;
	spec.Height = 300;
	spec.EnableGraphicsValidation = true; // Vulkan: CTest fails the test on any validation message
	spec.Redraw = Walnut::RedrawMode::OnDemand;

	Shared shared;
	std::shared_ptr<OnDemandLayer> layer;
	{
		Walnut::Application app(spec);
		layer = app.PushLayer<OnDemandLayer>(app, shared);

		std::mutex mutex;
		std::condition_variable finished;
		bool done = false;
		auto waitUntil = [&](Clock::time_point time) {
			std::unique_lock<std::mutex> lock(mutex);
			return !finished.wait_until(lock, time, [&] { return done; });
		};

		shared.Start = Clock::now();
		std::thread requester([&] {
			if (!waitUntil(shared.Start + k_RequestTime))
				return;
			shared.RequestedAt = Clock::now();
			shared.Requested = true;
			app.RequestRedraw();
		});
		std::thread watchdog([&] {
			if (!waitUntil(shared.Start + k_Timeout))
				return;
			shared.TimedOut = true;
			app.RequestRedraw();
		});

		app.Run();

		// The threads use the application, so they are done before it is destroyed
		{
			std::lock_guard<std::mutex> lock(mutex);
			done = true;
		}
		finished.notify_all();
		requester.join();
		watchdog.join();
	}

	// Continuous drawing would give dozens of idle frames; a few are allowed for stray window events.
	const bool idle = layer->IdleFrames <= 6;
	const bool woken = !shared.TimedOut && layer->WakeLatencyMs >= 0.0 && layer->WakeLatencyMs < 500.0;
	const bool animated = layer->AnimationFrames == k_AnimationFrames;
	// Time steps are clamped to 0.1 s: a step that included the wait would hit the clamp
	const bool timeStep = layer->MaxAnimationTimeStep < 0.09f;

	std::printf("idle frames: %d\n", layer->IdleFrames);
	std::printf("wake-up latency: %.1f ms\n", layer->WakeLatencyMs);
	std::printf("animation: %d frames in %.1f ms, largest time step %.1f ms\n",
		layer->AnimationFrames, layer->AnimationDurationMs, layer->MaxAnimationTimeStep * 1000.0f);
	if (shared.TimedOut)
		std::printf("timed out\n");
	if (!idle)
		std::printf("frames were drawn without events or requests\n");
	if (!woken)
		std::printf("RequestRedraw() from another thread did not wake the application up in time\n");
	if (!animated)
		std::printf("RequestRedraw() from OnUpdate did not draw a frame each time\n");
	if (!timeStep)
		std::printf("the time spent waiting was counted in a time step\n");

	const bool pass = idle && woken && animated && timeStep;
	std::printf("%s\n", pass ? "PASS" : "FAILED");
	return pass ? 0 : 1;
}
