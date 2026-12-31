#include "Console.h"
#include "Hooks.h"
#include "Leaks.h"
#include "Pools.h"
#include "Settings.h"

namespace
{
	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		switch (a_message->type) {
		case SKSE::MessagingInterface::kPostLoad:
			if (LeakyBarrels::Leaks::Connect()) {
				LeakyBarrels::Hooks::Install();
			} else {
				logger::error("PourFX.dll is not loaded or too old; barrels will not leak");
			}
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			LeakyBarrels::Leaks::Reset();  // PourFX drops its pours at the same moment
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			LeakyBarrels::Settings::Load();  // loading a save is enough to try new values
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	(void)REL::IDDB::get();  // a missing Address Library fails here, at game start
	LeakyBarrels::Settings::Load();

	auto* messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnMessage)) {
		logger::error("could not register the SKSE message listener; the plugin stays off");
		return false;
	}
	if (const auto* saves = SKSE::GetSerializationInterface()) {
		LeakyBarrels::Pools::Register(*saves);
	}
	if (const auto* papyrus = SKSE::GetPapyrusInterface(); !papyrus || !papyrus->Register(LeakyBarrels::Console::Register)) {
		logger::warn("could not register the console harness' natives; \"barrel place\" stands barrels at the height of your feet");
	}
	return true;
}
