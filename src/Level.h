#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

// How much is left in a barrel with holes in it. No game headers: test/main.cpp runs it.
// Heights and levels are parts of the barrel's height: 0 the bottom, 1 the top. A barrel
// counts as equally wide all the way up, so they are parts of its volume as well.

namespace LeakyBarrels
{
	inline constexpr float       kLeastHead = 0.05f;  // liquid above a hole it takes to make a leak
	inline constexpr std::size_t kMostHoles = 4;      // running at once; PourFX lets 8 pours run in all

	struct Hole
	{
		float        height{ 0.0f };
		float        share{ 0.0f };    // of the barrel: what its pour was given
		float        counted{ 0.0f };  // of that: what was taken off the level already
		std::int32_t pour{ 0 };        // 0: not running yet

		float point[3]{};  // the mouth, in the barrel's axes and game units
		float normal[3]{};
	};

	class Level
	{
	public:
		using IsPouring = std::function<bool(std::int32_t)>;
		using Stop = std::function<void(std::int32_t)>;
		using Poured = std::function<float(std::int32_t)>;  // millilitres; 0 once it has ended

		// Where the liquid stands now. Nothing keeps track in between: the pours
		// were given exactly what stood above their holes, so they end where the liquid does.
		// A pour that is gone is counted as run dry, also when it was cut short because the
		// player left: the barrel went on leaking.
		[[nodiscard]] float Now(float a_volume, const IsPouring& a_isPouring, const Poured& a_poured) const;

		// Takes off what ran out since the last call and forgets the holes that ran dry.
		void Settle(float a_volume, const IsPouring& a_isPouring, const Poured& a_poured);

		// Adds a hole and divides what is above the holes between them. False: the liquid
		// stands no higher than the hole, and nothing changed. With kMostHoles running the
		// highest closes for it: PourFX would end one of its own choice, and that would count
		// as run dry.
		bool Open(const Hole& a_hole, const Stop& a_stop);

		// Forgets the holes that got no pour: what they were to let out stays in the barrel.
		void DropRefused();

		[[nodiscard]] float              Left() const { return _level; }
		[[nodiscard]] std::vector<Hole>& Holes() { return _holes; }  // the ones that run

	private:
		void Divide();

		float             _level{ 1.0f };
		std::vector<Hole> _holes;
	};
}
