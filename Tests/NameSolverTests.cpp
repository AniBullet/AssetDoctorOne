// Host tests for the naming core. Build and run: ./Tests/run.sh
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/NameSolver.h"

#include <cstdio>
#include <string>
#include <vector>

using Str = std::u16string;
using Rule = AssetDoctor::TRule<char16_t>;

static int Failures = 0;

static std::string Narrow(const Str& In) { return std::string(In.begin(), In.end()); }

static void Expect(bool bOk, const std::string& What)
{
	if (!bOk)
	{
		++Failures;
		std::printf("FAIL  %s\n", What.c_str());
	}
}

static void NameCase(const Str& Name, const Str& Prefix, const Str& Suffix, bool bCompliant, const Str& Suggested)
{
	const std::vector<Str> KnownPrefixes = { u"S_", u"T_", u"SM_", u"SK_", u"SKEL_", u"M_", u"MI_", u"BP_", u"A_", u"E_" };
	const std::vector<Str> KnownSuffixes = { u"_Cue", u"_Inst" };
	const std::vector<Rule> Rules = { { u"/Script/Test.Asset", u"", Prefix, Suffix } };
	const auto Result = AssetDoctor::CheckName<char16_t>(Name, Rules, { 0 }, KnownPrefixes, KnownSuffixes);
	Expect(Result.bCompliant == bCompliant && Result.Suggested == Suggested,
		Narrow(Name) + " [" + Narrow(Prefix) + "|" + Narrow(Suffix) + "] -> " + Narrow(Result.Suggested) + ", expected " + Narrow(Suggested));

	// A suggested name must itself pass the rule: fixing twice changes nothing.
	const auto Again = AssetDoctor::CheckName<char16_t>(Result.Suggested, Rules, { 0 }, KnownPrefixes, KnownSuffixes);
	Expect(Again.bCompliant, Narrow(Result.Suggested) + " should be stable after one fix");
}

static void BodyCase(const Str& Name, const Str& Prefix, const Str& Suffix, const Str& Suggested)
{
	const std::vector<Str> KnownPrefixes = { u"S_", u"T_", u"SM_", u"SK_", u"SKEL_", u"M_", u"MI_", u"BP_", u"A_", u"E_" };
	const std::vector<Str> KnownSuffixes = { u"_Cue", u"_Inst" };
	const std::vector<Rule> Rules = { { u"/Script/Test.Asset", u"", Prefix, Suffix } };
	AssetDoctor::FBodyOptions Options;
	Options.bPascalCase = true;
	Options.bCleanSeparators = true;

	const auto Result = AssetDoctor::CheckName<char16_t>(Name, Rules, { 0 }, KnownPrefixes, KnownSuffixes, Options);
	Expect(Result.Suggested == Suggested && Result.bCompliant == (Name == Suggested),
		"body: " + Narrow(Name) + " -> " + Narrow(Result.Suggested) + ", expected " + Narrow(Suggested));

	const auto Again = AssetDoctor::CheckName<char16_t>(Result.Suggested, Rules, { 0 }, KnownPrefixes, KnownSuffixes, Options);
	Expect(Again.bCompliant, "body: " + Narrow(Result.Suggested) + " should be stable after one fix");
}

static void OptionCases()
{
	const std::vector<Rule> Rules = { { u"/Script/Test.Asset", u"", u"SM_", u"" } };
	AssetDoctor::FBodyOptions Pascal;
	Pascal.bPascalCase = true;
	AssetDoctor::FBodyOptions Clean;
	Clean.bCleanSeparators = true;

	Expect(AssetDoctor::CheckName<char16_t>(u"SM_rock-big__01", Rules, { 0 }, {}, {}).bCompliant, "options off: body is not checked");
	Expect(AssetDoctor::CheckName<char16_t>(u"SM_rock-big__01", Rules, { 0 }, {}, {}, Pascal).Suggested == u"SM_Rock-big__01", "pascal only keeps separators");
	Expect(AssetDoctor::CheckName<char16_t>(u"SM_rock-big__01", Rules, { 0 }, {}, {}, Clean).Suggested == u"SM_rock_big_01", "clean only keeps case");
	Expect(AssetDoctor::CheckName<char16_t>(u"my rock", Rules, {}, {}, {}, Clean).Suggested == u"my_rock", "no rule, clean");
}

static void MatchCases()
{
	const Str BP = u"/Script/Engine.Blueprint", Core = u"/Script/Engine.BlueprintCore", Obj = u"/Script/CoreUObject.Object";
	const Str Actor = u"/Script/Engine.Actor", Comp = u"/Script/Engine.ActorComponent", Scene = u"/Script/Engine.SceneComponent";
	const std::vector<Rule> Rules = {
		{ BP, u"", u"BP_", u"" },                                  // 0
		{ BP, Comp, u"AC_", u"" },                                 // 1
		{ BP, Scene, u"SC_", u"" },                                // 2
		{ u"/Script/UMGEditor.WidgetBlueprint", u"", u"WBP_", u"" }, // 3
		{ u"/Script/Engine.SoundCue", u"", u"A_", u"_Cue" },       // 4
		{ u"/Script/Engine.SoundCue", u"", u"SC_", u"" },          // 5
		{ u"/Script/Test.OnlyWithParent", Actor, u"X_", u"" },     // 6
		{ Obj, u"", u"OBJ_", u"" },                                // 7
	};
	using Idx = std::vector<std::size_t>;
	auto Match = [&](std::vector<Str> AssetChain, std::vector<Str> ParentChain) { return AssetDoctor::MatchRules<char16_t>(AssetChain, ParentChain, Rules); };

	Expect(Match({ BP, Core, Obj }, { Actor, Obj }) == Idx{ 0 }, "actor blueprint -> BP_");
	Expect(Match({ BP, Core, Obj }, { Comp, Obj }) == Idx{ 1 }, "component blueprint -> AC_");
	Expect(Match({ BP, Core, Obj }, { Scene, Comp, Obj }) == Idx{ 2 }, "nearest parent rule wins");
	Expect(Match({ BP, Core, Obj }, { u"/Game/BP_Base.BP_Base_C", Scene, Comp, Obj }) == Idx{ 2 }, "blueprint parent in the middle of the chain");
	Expect(Match({ BP, Core, Obj }, {}) == Idx{ 0 }, "no parent info -> generic rule");
	Expect(Match({ u"/Script/UMGEditor.WidgetBlueprint", BP, Core, Obj }, { Comp }) == Idx{ 3 }, "most derived asset class wins");
	Expect(Match({ u"/Script/Engine.SoundCue", Obj }, {}) == (Idx{ 4, 5 }), "alternatives keep order");
	Expect(Match({ u"/script/engine.soundcue" }, {}) == (Idx{ 4, 5 }), "class paths are case-insensitive");
	Expect(Match({ u"/Script/Test.OnlyWithParent", Obj }, { Comp }) == Idx{ 7 }, "parent-only rule that misses falls through to ancestors");
	Expect(Match({ u"/Script/Test.Unknown" }, {}).empty(), "no rule");

	// Alternatives: any match is compliant, the first one drives the suggestion.
	const auto Alt = AssetDoctor::CheckName<char16_t>(u"SC_Shot", Rules, { 4, 5 }, {}, {});
	Expect(Alt.bCompliant, "second alternative accepted");
	const auto Fix = AssetDoctor::CheckName<char16_t>(u"Shot", Rules, { 4, 5 }, {}, {});
	Expect(!Fix.bCompliant && Fix.Suggested == u"A_Shot_Cue", "first alternative drives the suggestion");
	const auto None = AssetDoctor::CheckName<char16_t>(u"Shot", Rules, {}, {}, {});
	Expect(None.bCompliant && None.Suggested == u"Shot", "no rule -> compliant");
}

int main()
{
#define ADO_NAME_CASE(Name, Prefix, Suffix, bCompliant, Suggested) NameCase(u##Name, u##Prefix, u##Suffix, bCompliant, u##Suggested);
#define ADO_BODY_CASE(Name, Prefix, Suffix, Suggested) BodyCase(u##Name, u##Prefix, u##Suffix, u##Suggested);
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Tests/NameSolverCases.inl"
#undef ADO_NAME_CASE
#undef ADO_BODY_CASE
	MatchCases();
	OptionCases();

	std::printf(Failures == 0 ? "All naming core tests passed\n" : "%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
