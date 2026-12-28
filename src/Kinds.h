#pragma once

#include <string>
#include <string_view>
#include <vector>

// Which barrels leak though nobody listed their mesh, told by the name of the mesh file and
// the name the game shows. No game headers: test/main.cpp runs it.

namespace LeakyBarrels
{
	// Lower case, for the letters A to Z only: names may be in any language.
	std::string Lower(std::string_view a_text);

	// The file of a mesh path, without folder and extension, in lower case.
	std::string FileOf(std::string_view a_model);

	// * stands for anything. The whole text has to fit.
	bool Fits(std::string_view a_text, std::string_view a_pattern);

	// True if the word stands in the text on its own: "ale" is in "Ale Barrel", not in "Whale Barrel".
	bool HasWord(std::string_view a_text, std::string_view a_word);

	struct Kind
	{
		std::vector<std::string> meshes;  // patterns for the mesh file
		std::vector<std::string> names;   // words of the name shown in game
		std::string              liquid;
		bool                     burns{ false };
	};

	struct Detection
	{
		bool                     enabled{ false };
		std::vector<std::string> barrels;  // mesh files that are a barrel at all
		std::vector<std::string> called;   // words that make a name one of a barrel
		std::vector<std::string> skip;     // parts of the names of mesh files that are none after all
		std::string              plain;    // what a barrel holds that nothing else is known about
		std::vector<Kind>        kinds;    // the first that fits counts
	};

	struct Verdict
	{
		std::string liquid;  // empty: it does not leak
		bool        burns{ false };
		std::string why;  // for the log
	};

	// The name tells more than the mesh. Everything in a Detection is in lower case.
	Verdict Detect(const Detection& a_detection, std::string_view a_model, std::string_view a_name);

	// The kind a name speaks of, or null.
	const Kind* ByName(const Detection& a_detection, std::string_view a_name);

	// Water surfaces, puddles and other flat things carry a barrel's name as well.
	bool IsVessel(float a_width, float a_depth, float a_height);

	// Millilitres in a barrel of that size in game units, and millilitres a second from a hole
	// at its bottom, along the ones listed by hand: 6000 and 250 for the small mead barrel,
	// 45000 and 900 for the giant ones.
	float VolumeOf(float a_width, float a_depth, float a_height);
	float FlowOf(float a_volume);
}
