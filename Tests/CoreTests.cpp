// Host tests for the pure C++ core (naming, path and texture rules). Build and run: ./Tests/run.sh
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/NameDiff.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/NameSolver.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/PathRules.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/Standards.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/TextureRules.h"

#include <cstdio>
#include <map>
#include <set>
#include <random>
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

static void ChangeCases()
{
	using namespace AssetDoctor;
	const std::vector<Rule> Rules = { { u"/Script/Test.Asset", u"", u"SM_", u"" } };
	FBodyOptions Options;
	Options.bPascalCase = true;
	Options.bCleanSeparators = true;
	auto Changes = [&](const Str& Name) { return CheckName<char16_t>(Name, Rules, { 0 }, { u"S_" }, {}, Options).Changes; };

	Expect(Changes(u"SM_Rock") == 0u, "changes: none");
	Expect(Changes(u"Rock") == unsigned(NameChange_Affix), "changes: affix");
	Expect(Changes(u"SM_rock") == unsigned(NameChange_Casing), "changes: casing");
	Expect(Changes(u"SM_Rock-01") == unsigned(NameChange_Separators), "changes: separators");
	Expect(Changes(u"S_rock-big") == unsigned(NameChange_Affix | NameChange_Casing | NameChange_Separators), "changes: all three");
}

static void PathCases()
{
	using namespace AssetDoctor;
	using FolderIssues = std::vector<EFolderIssue>;
	using LocationIssues = std::vector<ELocationIssue>;
	const FPathOptions Options;
	const std::vector<Str> Disallowed = { u"Assets", u"Asset" };

	const auto Folders = SplitFolders<char16_t>(u"/Game/Env/Rocks");
	Expect(Folders.size() == 2 && Folders[0].Name == u"Env" && Folders[0].Path == u"/Game/Env" && Folders[1].Name == u"Rocks" && Folders[1].Path == u"/Game/Env/Rocks", "split folders");
	Expect(SplitFolders<char16_t>(u"/Game").empty() && SplitFolders<char16_t>(u"/Game/").empty() && SplitFolders<char16_t>(u"").empty(), "split: root only");
	Expect(SplitFolders<char16_t>(u"/MyPlugin/Art").size() == 1, "split: plugin root is skipped too");

	auto Folder = [&](const Str& Name) { return CheckFolderName<char16_t>(Name, Options, Disallowed); };
	Expect(Folder(u"Rocks").empty() && Folder(u"Rocks_01").empty() && Folder(u"3rdParty").empty() && Folder(u"UI").empty(), "folder: fine");
	Expect(Folder(u"My Rocks") == FolderIssues{ EFolderIssue::IllegalCharacters }, "folder: space");
	Expect(Folder(u"Rocks-Old") == FolderIssues{ EFolderIssue::IllegalCharacters }, "folder: hyphen");
	Expect(Folder(u"\u77f3\u5934") == FolderIssues{ EFolderIssue::IllegalCharacters }, "folder: non-ASCII");
	Expect(Folder(u"rocks") == FolderIssues{ EFolderIssue::NotPascalCase }, "folder: lowercase start");
	Expect(Folder(u"my rocks") == (FolderIssues{ EFolderIssue::IllegalCharacters, EFolderIssue::NotPascalCase }), "folder: two issues");
	Expect(Folder(u"assets") == (FolderIssues{ EFolderIssue::NotPascalCase, EFolderIssue::DisallowedName }), "folder: disallowed, any case");
	Expect(Folder(u"AssetStore").empty(), "folder: disallowed names match whole names only");

	FPathOptions Off;
	Off.bFolderCharacters = false;
	Off.bFolderPascalCase = false;
	Expect(CheckFolderName<char16_t>(u"my rocks", Off, {}).empty(), "folder: options off");

	auto Location = [&](const Str& Path, const Str& Name, bool bIsMap, const FPathOptions& Opt = FPathOptions()) { return CheckLocation<char16_t>(Path, Name, bIsMap, Opt, u"Maps"); };
	Expect(Location(u"/Game/Env/Rocks", u"SM_Rock", false).empty(), "location: fine");
	Expect(Location(u"/Game", u"SM_Rock", false) == LocationIssues{ ELocationIssue::TopLevelAsset }, "location: top level");
	Expect(Location(u"/Game/Maps", u"Arena", true).empty() && Location(u"/Game/Levels/maps/Night", u"Arena", true).empty(), "location: map in maps folder");
	Expect(Location(u"/Game/Levels", u"Arena", true) == LocationIssues{ ELocationIssue::MapOutsideMaps }, "location: map elsewhere");
	Expect(Location(u"/Game", u"Arena", true) == LocationIssues{ ELocationIssue::MapOutsideMaps }, "location: top-level map reported once");
	Expect(Location(u"/Game/MapsOld", u"Arena", true) == LocationIssues{ ELocationIssue::MapOutsideMaps }, "location: folder name must match whole");

	FPathOptions Short;
	Short.MaxPathLength = 20;
	Expect(Location(u"/Game/Env", u"SM_Rock_01", false, Short).empty(), "location: exactly at the limit (20)");
	Expect(Location(u"/Game/Env", u"SM_Rock_012", false, Short) == LocationIssues{ ELocationIssue::PathTooLong }, "location: one over the limit");
	Short.MaxPathLength = 0;
	Expect(Location(u"/Game/Env", u"SM_Rock_012", false, Short).empty(), "location: limit off");

	FPathOptions NoMaps;
	NoMaps.bMapsInMapsFolder = false;
	Expect(Location(u"/Game", u"Arena", true, NoMaps) == LocationIssues{ ELocationIssue::TopLevelAsset }, "location: maps rule off, top-level rule applies to maps");
}

static void TextureCases()
{
	using namespace AssetDoctor;
	long W = 0, H = 0;
	Expect(ParseDimensions<char16_t>(u"1024x512", W, H) && W == 1024 && H == 512, "dimensions: WxH");
	Expect(ParseDimensions<char16_t>(u"256x256x6", W, H) && W == 256 && H == 256, "dimensions: WxHxD");
	Expect(ParseDimensions<char16_t>(u"64X32", W, H) && W == 64 && H == 32, "dimensions: capital X");
	Expect(!ParseDimensions<char16_t>(u"", W, H) && !ParseDimensions<char16_t>(u"1024", W, H) && !ParseDimensions<char16_t>(u"1024x", W, H), "dimensions: incomplete");
	Expect(!ParseDimensions<char16_t>(u"0x0", W, H) && !ParseDimensions<char16_t>(u"abc", W, H) && !ParseDimensions<char16_t>(u"10 x 10", W, H) && !ParseDimensions<char16_t>(u"x10x10", W, H), "dimensions: garbage");
	Expect(!ParseDimensions<char16_t>(u"99999999999999999999x1", W, H), "dimensions: overflow");
	const std::vector<Str> Suffixes = { u"_D", u"_N", u"_ORM" };
	Expect(HasAllowedSuffix<char16_t>(u"T_Rock_D", Suffixes) && HasAllowedSuffix<char16_t>(u"T_Rock_ORM", Suffixes), "texture suffix: allowed");
	Expect(!HasAllowedSuffix<char16_t>(u"T_Rock", Suffixes) && !HasAllowedSuffix<char16_t>(u"T_Rock_d", Suffixes) && !HasAllowedSuffix<char16_t>(u"_D", Suffixes), "texture suffix: missing, wrong case, nothing before it");
	Expect(HasAllowedSuffix<char16_t>(u"T_Rock", {}), "texture suffix: empty list allows everything");
	Expect(HasAllowedSuffix<char16_t>(u"T_Rock_D_01", Suffixes) && HasAllowedSuffix<char16_t>(u"T_Rock_ORM_4K", Suffixes) && !HasAllowedSuffix<char16_t>(u"T_Rock_01", Suffixes), "texture suffix: variant number after the suffix");
	Expect(EndsWithAny<char16_t>(u"T_Rock_N", { u"_N", u"_Normal" }) && EndsWithAny<char16_t>(u"T_Rock_normal", { u"_N", u"_Normal" }), "ends with any: match in any case");
	Expect(!EndsWithAny<char16_t>(u"T_Rock_D", { u"_N" }) && !EndsWithAny<char16_t>(u"_N", { u"_N" }) && !EndsWithAny<char16_t>(u"T_Rock", {}) && !EndsWithAny<char16_t>(u"T_Rock", { u"" }), "ends with any: no match");
	Expect(EndsWithAny<char16_t>(u"T_Rock_N_01", { u"_N" }) && EndsWithAny<char16_t>(u"T_Rock_n_4K", { u"_N" }) && EndsWithAny<char16_t>(u"T_Rock_ORM_2", { u"_ORM" }), "ends with any: a variant number after the suffix");
	Expect(!EndsWithAny<char16_t>(u"T_Rock_01", { u"_N" }) && !EndsWithAny<char16_t>(u"T_Rock_N_A", { u"_N" }) && !EndsWithAny<char16_t>(u"T_Rock_N01", { u"_N" }) && !EndsWithAny<char16_t>(u"_N_01", { u"_N" }), "ends with any: variants that do not count");
	Expect(StripVariant<char16_t>(u"T_A_01") == u"T_A" && StripVariant<char16_t>(u"T_A_4K") == u"T_A" && StripVariant<char16_t>(u"T_A") == u"T_A" && StripVariant<char16_t>(u"_1") == u"_1" && StripVariant<char16_t>(u"T_A_K") == u"T_A_K" && StripVariant<char16_t>(u"") == u"", "strip variant");
	Expect(IsPowerOfTwo(1) && IsPowerOfTwo(2) && IsPowerOfTwo(4096) && !IsPowerOfTwo(0) && !IsPowerOfTwo(3) && !IsPowerOfTwo(1000) && !IsPowerOfTwo(-4), "power of two");
}

static void DiffCase(const Str& Before, const Str& After, const std::string& Expected)
{
	// Expected marks the new characters of After with '^' and the kept ones with '.'
	const std::vector<bool> Mask = AssetDoctor::AddedMask(Before, After);
	std::string Got;
	for (const bool bAdded : Mask)
	{
		Got += bAdded ? '^' : '.';
	}
	Expect(Got == Expected, "diff " + Narrow(Before) + " -> " + Narrow(After) + ": got " + Got + ", expected " + Expected);
}

static void DiffTests()
{
	DiffCase(u"Rock", u"SM_Rock", "^^^....");
	DiffCase(u"T_wing_mask", u"T_Wing_Mask", "..^....^...");
	DiffCase(u"SM_Rock-big", u"SM_Rock_Big", ".......^^..");
	DiffCase(u"S_Cliff", u"SM_Cliff", ".^......");
	DiffCase(u"Same", u"Same", "....");
	DiffCase(u"", u"New", "^^^");
	DiffCase(u"Old", u"", "");
	DiffCase(Str(600, u'a'), u"b", ".");
}

// Property test: whatever the name, fixing it once must give a name that passes, and a passing name must not be changed.
static void FuzzCases()
{
	const std::vector<Str> KnownPrefixes = { u"S_", u"T_", u"SM_", u"SK_", u"SKEL_", u"M_", u"MI_", u"BP_", u"A_", u"E_", u"TS_", u"TM_" };
	const std::vector<Str> KnownSuffixes = { u"_Cue", u"_Inst" };
	const std::vector<std::pair<Str, Str>> Affixes = { { u"SM_", u"" }, { u"T_", u"" }, { u"A_", u"_Cue" }, { u"", u"_Inst" }, { u"", u"" }, { u"E_", u"" } };
	const Str Alphabet = u"abcXYZ019__--  .+SMsmT";
	AssetDoctor::FBodyOptions Strict;
	Strict.bPascalCase = true;
	Strict.bCleanSeparators = true;

	std::mt19937 Random(42);
	for (int Round = 0; Round < 20000; ++Round)
	{
		Str Name;
		for (unsigned Length = Random() % 12; Length > 0; --Length)
		{
			Name += Alphabet[Random() % Alphabet.size()];
		}
		const auto& Affix = Affixes[Random() % Affixes.size()];
		const std::vector<Rule> Rules = { { u"/Script/Test.Asset", u"", Affix.first, Affix.second } };
		for (const AssetDoctor::FBodyOptions& Options : { AssetDoctor::FBodyOptions(), Strict })
		{
			const auto First = AssetDoctor::CheckName<char16_t>(Name, Rules, { 0 }, KnownPrefixes, KnownSuffixes, Options);
			const auto Second = AssetDoctor::CheckName<char16_t>(First.Suggested, Rules, { 0 }, KnownPrefixes, KnownSuffixes, Options);
			Expect(Second.bCompliant && (!First.bCompliant || First.Suggested == Name),
				"fuzz: '" + Narrow(Name) + "' -> '" + Narrow(First.Suggested) + "' -> '" + Narrow(Second.Suggested) + "' is not stable");
			Expect(AssetDoctor::AddedMask(Name, First.Suggested).size() == First.Suggested.size(), "fuzz: diff mask size for '" + Narrow(Name) + "'");
		}
	}
}

// ---- Standards: the rule list is generated from the standard descriptions ----

static void StandardsCases()
{
	using namespace AssetDoctor;
	using S = ESeverity;

	// The rule list as it was hard-coded before the descriptions existed: id, severity, auto fix, deep. In list order.
	struct Legacy { const char* Id; S Severity; bool bAutoFix; bool bDeep; };
	const std::vector<Legacy> Expected = {
		{ "Naming.Affix", S::Warning, true, false },
		{ "Naming.Separators", S::Warning, true, false },
		{ "Naming.Casing", S::Warning, true, false },
		{ "Naming.Characters", S::Error, false, false },
		{ "Folder.Characters", S::Error, false, false },
		{ "Folder.Casing", S::Warning, false, false },
		{ "Folder.Disallowed", S::Warning, false, false },
		{ "Location.PathTooLong", S::Error, false, false },
		{ "Location.TopLevel", S::Warning, false, false },
		{ "Location.Maps", S::Warning, false, false },
		{ "Texture.PowerOfTwo", S::Info, false, false },
		{ "Texture.TooBig", S::Warning, true, false },
		{ "Texture.Suffix", S::Warning, false, false },
		{ "Texture.NormalMap", S::Warning, true, false },
		{ "Texture.Linear", S::Warning, true, false },
		{ "StaticMesh.NoLODs", S::Warning, false, false },
		{ "Folder.Empty", S::Info, true, false },
		{ "Usage.Unreferenced", S::Info, false, false },
		{ "Usage.BrokenReference", S::Error, false, false },
		{ "Blueprint.Compile", S::Error, false, true },
		{ "Blueprint.LooseNodes", S::Info, false, true },
		{ "Blueprint.FunctionSize", S::Warning, false, true },
		{ "Blueprint.FunctionDescription", S::Info, false, true },
		{ "Blueprint.VariableTooltip", S::Info, false, true },
		{ "StaticMesh.LightmapUVs", S::Warning, false, true },
		{ "Sound.SampleRate", S::Warning, false, true },
	};

	const std::vector<const FRule*> Rules = RulesInListOrder();
	Expect(Rules.size() == Expected.size(), "standards: " + std::to_string(Rules.size()) + " rules, expected " + std::to_string(Expected.size()));
	for (std::size_t I = 0; I < Rules.size() && I < Expected.size(); ++I)
	{
		const FRule& Rule = *Rules[I];
		const Legacy& Want = Expected[I];
		Expect(std::string(Rule.Id) == Want.Id, "standards: rule " + std::to_string(I) + " is " + Rule.Id + ", expected " + Want.Id);
		Expect(Rule.Severity == Want.Severity, std::string("standards: severity of ") + Want.Id);
		Expect(Rule.bAutoFix == Want.bAutoFix, std::string("standards: auto fix flag of ") + Want.Id);
		Expect(Rule.bDeep == Want.bDeep, std::string("standards: deep flag of ") + Want.Id);
	}

	// A standard's id is the prefix of every one of its rule ids, and each rule belongs to exactly one standard.
	const std::vector<std::string> ExpectedStandards = { "Naming", "Folder", "Location", "Texture", "StaticMesh", "Usage", "Blueprint", "Sound" };
	std::vector<std::string> Ids;
	std::set<std::string> RuleIds;
	std::size_t NumRules = 0;
	for (const FStandard& Standard : GetStandards())
	{
		Ids.push_back(Standard.Id);
		Expect(!Standard.Rules.empty(), std::string("standards: ") + Standard.Id + " has rules");
		Expect(*Standard.Title.En && *Standard.Title.Zh, std::string("standards: ") + Standard.Id + " has both titles");
		for (const FRule& Rule : Standard.Rules)
		{
			++NumRules;
			RuleIds.insert(Rule.Id);
			Expect(std::string(Rule.Id).rfind(std::string(Standard.Id) + ".", 0) == 0, std::string("standards: ") + Rule.Id + " starts with " + Standard.Id);
			Expect(StandardIdOfRule(Rule.Id) == Standard.Id, std::string("standards: StandardIdOfRule ") + Rule.Id);
			Expect(*Rule.Title.En && *Rule.Title.Zh && *Rule.Why.En && *Rule.Why.Zh, std::string("standards: ") + Rule.Id + " has title and reason in both languages");
			Expect(Rule.bAutoFix || (*Rule.HowToFix.En && *Rule.HowToFix.Zh), std::string("standards: ") + Rule.Id + " without auto fix says how to fix it");
		}
	}
	Expect(Ids == ExpectedStandards, "standards: the eight built-in standards in table order");
	Expect(NumRules == RuleIds.size() && NumRules == Expected.size(), "standards: rule ids are unique and every rule is in a standard");

	// Parameters: every default is one of the offered options, option values are unique.
	for (const FStandard& Standard : GetStandards())
	{
		std::set<std::string> ParamIds;
		for (const FParam& Param : Standard.Params)
		{
			const std::string Where = std::string("standards: ") + Standard.Id + "." + Param.Id;
			Expect(ParamIds.insert(Param.Id).second, Where + " is declared once");
			std::set<std::string> Values;
			bool bDefaultOffered = false;
			for (const FParamOption& Option : Param.Options)
			{
				Expect(Values.insert(Option.Value).second, Where + " option " + Option.Value + " is unique");
				Expect(*Option.Title.En && *Option.Title.Zh, Where + " option " + Option.Value + " has both titles");
				bDefaultOffered = bDefaultOffered || Option.Value == Param.Default;
			}
			Expect(bDefaultOffered, Where + " default " + Param.Default + " is one of its options");
			Expect(*Param.Title.En && *Param.Title.Zh, Where + " has both titles");
		}
	}

	// Default values of the parameters, as the project settings ship them today.
	auto DefaultOf = [](const char* StandardId, const char* ParamId) -> std::string
	{
		const FStandard* Standard = FindStandard(StandardId);
		if (!Standard)
		{
			return "<no standard>";
		}
		for (const auto& Pair : DefaultEntry(*Standard).Params)
		{
			if (Pair.first == ParamId)
			{
				return Pair.second;
			}
		}
		return "<missing>";
	};
	Expect(DefaultOf("Naming", "scheme") == "EpicAllar", "standards: default naming scheme");
	Expect(DefaultOf("Location", "maxPathLength") == "140", "standards: default max path length");
	Expect(DefaultOf("Location", "mapsFolder") == "Maps", "standards: default maps folder");
	Expect(DefaultOf("Texture", "maxSize") == "8192", "standards: default max texture size");
	Expect(DefaultOf("StaticMesh", "maxTrianglesWithoutLODs") == "50000", "standards: default triangle limit");
	Expect(DefaultOf("Blueprint", "maxFunctionNodes") == "50", "standards: default function node limit");

	// Default entries: every standard is on, only the rules that are off by default are listed as off.
	std::set<std::string> OffByDefault;
	for (const FStandard& Standard : GetStandards())
	{
		const FEntry Entry = DefaultEntry(Standard);
		Expect(Entry.Standard == Standard.Id && Entry.bEnabled && Entry.Folders.empty() && Entry.AssetClasses.empty(), std::string("standards: default entry of ") + Standard.Id + " is on and unscoped");
		Expect(Entry.Params.size() == Standard.Params.size(), std::string("standards: default entry of ") + Standard.Id + " carries every parameter");
		for (const auto& Pair : Entry.Rules)
		{
			Expect(Pair.second == ERuleLevel::Off, "standards: default entry only switches rules off");
			OffByDefault.insert(Pair.first);
		}
	}
	Expect((OffByDefault == std::set<std::string>{ "Usage.Unreferenced", "Texture.Suffix" }), "standards: rules off by default are Usage.Unreferenced and Texture.Suffix");
	Expect(FindStandard("Nope") == nullptr, "standards: unknown standard is not found");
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
	ChangeCases();
	PathCases();
	TextureCases();
	DiffTests();
	FuzzCases();
	StandardsCases();

	std::printf(Failures == 0 ? "All core tests passed\n" : "%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
