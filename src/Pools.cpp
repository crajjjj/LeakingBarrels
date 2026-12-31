#include "Pools.h"

#include "Clock.h"
#include "Settings.h"

namespace LeakyBarrels::Pools
{
	namespace
	{
		constexpr RE::FormID    kTrapOilPool01 = 0x000862CC;  // Skyrim.esm
		constexpr std::uint32_t kPlugin = 'LKBR';
		constexpr std::uint32_t kRecord = 'POOL';
		constexpr std::uint32_t kVersion = 1;
		constexpr float         kFade = 4.0f;        // seconds the mesh takes to fade out, and a bit
		constexpr float         kLongestFire = 60.0f;  // seconds; it takes about 15

		struct Pool
		{
			RE::FormID pool{ 0 };
			RE::FormID barrel{ 0 };
			float      age{ 0.0f };
			float      fading{ -1.0f };  // seconds since it was told to; below 0 not yet
		};

		std::mutex        g_lock;
		std::vector<Pool> g_pools;

		void Remove(RE::TESObjectREFR& a_pool)
		{
			if (!a_pool.IsDisabled()) {
				a_pool.Disable();
			}
			a_pool.SetDelete(true);
		}

		// True once the pool is gone.
		bool Age(Pool& a_pool, float a_delta, float a_life)
		{
			auto* form = RE::TESForm::LookupByID(a_pool.pool);
			if (!form) {
				return false;  // its cell is not loaded; it is looked for again
			}
			const RE::NiPointer<RE::TESObjectREFR> ref(form->As<RE::TESObjectREFR>());
			const auto*                            base = ref ? ref->GetBaseObject() : nullptr;
			if (!base || base->GetFormID() != kTrapOilPool01 || ref->IsDeleted()) {
				return true;  // no longer ours
			}
			const auto* cell = ref->GetParentCell();
			const char* why = nullptr;
			a_pool.age += a_delta;
			if (a_pool.fading >= 0.0f) {
				a_pool.fading += a_delta;
				why = a_pool.fading >= kFade ? "it dried up" : nullptr;
			} else if (ref->IsDisabled()) {
				why = "it burnt out";  // the game's script disables it then
			} else if (!cell || !cell->IsAttached()) {
				why = "the player left";
			} else if (a_pool.age >= a_life + (ref->IsDestroyed() ? kLongestFire : 0.0f)) {  // destroyed: on fire
				ref->NotifyAnimationGraph("stopeffect");
				a_pool.fading = 0.0f;
			}
			if (why) {
				logger::info("oil pool {:08X} removed: {}", a_pool.pool, why);
				Remove(*ref);
			}
			return why != nullptr;
		}

		void Save(SKSE::SerializationInterface* a_saves)
		{
			const std::scoped_lock lock(g_lock);
			if (g_pools.empty() || !a_saves->OpenRecord(kRecord, kVersion)) {
				return;
			}
			a_saves->WriteRecordData(static_cast<std::uint32_t>(g_pools.size()));
			for (const auto& pool : g_pools) {
				a_saves->WriteRecordData(pool.pool);
				a_saves->WriteRecordData(pool.barrel);
				a_saves->WriteRecordData(pool.age);
			}
		}

		void Load(SKSE::SerializationInterface* a_saves)
		{
			std::vector<Pool> pools;
			std::uint32_t     type = 0, version = 0, length = 0;
			while (a_saves->GetNextRecordInfo(type, version, length)) {
				std::uint32_t count = 0;
				if (type != kRecord || version != kVersion || !a_saves->ReadRecordData(count)) {
					continue;
				}
				for (std::uint32_t i = 0; i < count; ++i) {
					Pool pool;
					if (!a_saves->ReadRecordData(pool.pool) || !a_saves->ReadRecordData(pool.barrel) || !a_saves->ReadRecordData(pool.age)) {
						break;
					}
					RE::FormID barrel = 0;
					if (a_saves->ResolveFormID(pool.pool, pool.pool)) {
						pool.barrel = a_saves->ResolveFormID(pool.barrel, barrel) ? barrel : 0;
						pools.push_back(pool);
					}
				}
			}
			if (!pools.empty()) {
				logger::info("{} oil pools in this save", pools.size());
				const std::scoped_lock lock(g_lock);
				g_pools = std::move(pools);
				Clock::Start();
			}
		}

		void Revert(SKSE::SerializationInterface*)
		{
			const std::scoped_lock lock(g_lock);
			g_pools.clear();
		}
	}

	bool Lay(const RE::TESObjectREFR& a_barrel, RE::TESObjectCELL& a_cell, const Point& a_point, std::string_view a_on)
	{
		auto* base = RE::TESForm::LookupByID<RE::TESBoundObject>(kTrapOilPool01);
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!base || !data) {
			logger::warn("the game's oil pool {:08X} is missing", kTrapOilPool01);
			return false;
		}
		const RE::NiPoint3 turn{ 0.0f, 0.0f, std::fmod(a_point.x + a_point.y, 2.0f * std::numbers::pi_v<float>) };  // so that two do not look alike
		const auto         pool = data->CreateReferenceAtLocation(base, { a_point.x, a_point.y, a_point.z }, turn, &a_cell, a_barrel.GetWorldspace(), nullptr, nullptr, {}, false, true).get();
		if (!pool) {
			logger::warn("the game would not place an oil pool");
			return false;
		}
		logger::info("{:08X}: oil pool {:08X} at ({:.1f}, {:.1f}, {:.1f}), on {}", a_barrel.GetFormID(), pool->GetFormID(), a_point.x, a_point.y, a_point.z, a_on);
		const std::scoped_lock lock(g_lock);
		g_pools.push_back({ pool->GetFormID(), a_barrel.GetFormID() });
		return true;
	}

	bool Has(RE::FormID a_barrel)
	{
		const std::scoped_lock lock(g_lock);
		return std::ranges::contains(g_pools, a_barrel, &Pool::barrel);
	}

	bool Tick(float a_delta)
	{
		// Taken out while the game is called: it may save, and Save asks for the lock.
		std::vector<Pool> pools;
		{
			const std::scoped_lock lock(g_lock);
			pools = g_pools;
		}
		const float             life = Settings::Get()->poolLife;
		std::vector<RE::FormID> gone;
		for (auto& pool : pools) {
			if (Age(pool, a_delta, life)) {
				gone.push_back(pool.pool);
			}
		}
		const std::scoped_lock lock(g_lock);
		for (const auto& aged : pools) {
			if (const auto found = std::ranges::find(g_pools, aged.pool, &Pool::pool); found != g_pools.end()) {
				*found = aged;
			}
		}
		std::erase_if(g_pools, [&](const Pool& a_pool) { return std::ranges::contains(gone, a_pool.pool); });
		return !g_pools.empty();
	}

	void Register(const SKSE::SerializationInterface& a_saves)
	{
		a_saves.SetUniqueID(kPlugin);
		a_saves.SetSaveCallback(Save);
		a_saves.SetLoadCallback(Load);
		a_saves.SetRevertCallback(Revert);
	}
}
