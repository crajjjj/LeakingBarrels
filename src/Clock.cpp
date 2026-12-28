#include "Clock.h"

#include "Leaks.h"
#include "Pools.h"

#include <condition_variable>
#include <thread>

namespace LeakyBarrels::Clock
{
	namespace
	{
		constexpr auto  kBeat = 250ms;
		constexpr float kLongestBeat = 0.5f;  // seconds; a loading screen is no time passed

		std::mutex              g_lock;
		std::condition_variable g_wake;
		bool                    g_wanted{ false };
		bool                    g_queued{ false };

		void Tick()
		{
			static auto last = std::chrono::steady_clock::now();
			const auto  now = std::chrono::steady_clock::now();
			const float delta = std::min(std::chrono::duration<float>(now - last).count(), kLongestBeat);
			last = now;
			{
				const std::scoped_lock lock(g_lock);
				g_queued = false;
			}
			g_wake.notify_one();
			auto* ui = RE::UI::GetSingleton();
			if (ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME))) {
				return;
			}
			{
				const std::scoped_lock lock(g_lock);
				g_wanted = false;
			}
			try {
				const bool leaks = Leaks::Tick();
				const bool pools = Pools::Tick(delta);
				if (leaks || pools) {
					Start();
				}
			} catch (const std::exception& error) {
				logger::error("looking after the leaks failed: {}", error.what());
			}
		}

		[[noreturn]] void Run()
		{
			for (;;) {
				{
					std::unique_lock lock(g_lock);
					g_wake.wait(lock, [] { return g_wanted && !g_queued; });
				}
				std::this_thread::sleep_for(kBeat);
				if (auto* tasks = SKSE::GetTaskInterface()) {
					{
						const std::scoped_lock lock(g_lock);
						g_queued = true;
					}
					tasks->AddTask(Tick);
				}
			}
		}
	}

	void Start()
	{
		static std::once_flag once;
		std::call_once(once, [] { std::thread(Run).detach(); });  // for as long as the game runs
		{
			const std::scoped_lock lock(g_lock);
			g_wanted = true;
		}
		g_wake.notify_one();
	}
}
