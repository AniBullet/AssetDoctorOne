// Host tests for the pure C++ core (naming, path and texture rules). Build and run: ./Tests/run.sh
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/NameDiff.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/NameSolver.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/Catalog.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/LegacyIni.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/LegacySettings.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/NamingTable.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/PathRules.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/Profile.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/ProfileEdit.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/ProfileReader.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/ProfileWriter.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/Standards.h"
#include "../AssetDoctorOne/Source/AssetDoctorOne/Private/Core/TextureRules.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <random>
#include <regex>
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

static std::string ReadWholeFile(const std::string& Path);

static std::vector<std::string> UnknownIdsSeen;

static void RecordUnknownId(const std::string& StandardId, const std::string& Id)
{
	UnknownIdsSeen.push_back(StandardId + "|" + Id);
}

// A typo in an id the scan asks about must not quietly read as "off": the plan reports it (the editor makes that an ensure).
static void UnknownIdCases()
{
	using namespace AssetDoctor;
	Expect(FindRule("Texture.TooBig") && std::string(FindRule("Texture.TooBig")->Id) == "Texture.TooBig", "find rule: by id");
	Expect(!FindRule("texture.toobig") && !FindRule("Texture.Nope") && !FindRule(""), "find rule: exact id only");
	Expect(FindRule("texture.toobig", true) && std::string(FindRule("texture.toobig", true)->Id) == "Texture.TooBig", "find rule: ignoring letter case when asked");

	UnknownIdHook() = &RecordUnknownId;
	FProfile Profile = DefaultProfile();
	for (FEntry& Entry : Profile.Entries)
	{
		Entry.bEnabled = Entry.Standard != "Location"; // a switched-off standard still reports a typo
	}
	const FResolver Resolver(Profile);
	const FStandardPlan Naming = Resolver.Resolve("Naming", "/Game/A", {});
	const FStandardPlan Location = Resolver.Resolve("Location", "/Game/A", {});
	UnknownIdsSeen.clear();
	Expect(Naming.IsOn("Naming.Affix") && Naming.Text("scheme") == "Epic" && Location.Number("maxPathLength") == 140 && !Location.IsOn("Location.Maps"), "unknown id: known ids work");
	Expect(UnknownIdsSeen.empty(), "unknown id: known ids are not reported");
	Expect(!Naming.IsOn("Naming.Afix") && !Location.IsOn("Location.Mapz"), "unknown id: an unknown rule is off");
	Location.Number("maxPathLenght");
	Naming.Text("schema");
	Naming.List("legacyPrefix");
	Naming.IsCustom("schemes");
	Resolver.Resolve("Namming", "/Game/A", {});
	const std::vector<std::string> Want = { "Naming|Naming.Afix", "Location|Location.Mapz", "Location|maxPathLenght", "Naming|schema", "Naming|legacyPrefix", "Naming|schemes", "Namming|" };
	Expect(UnknownIdsSeen == Want, "unknown id: every unknown rule, parameter and standard is reported");
	UnknownIdHook() = nullptr;

	// Every id the engine code asks for by name exists: rule ids, parameter ids, standard ids.
	namespace fs = std::filesystem;
	const std::regex RuleCall(R"re(\.(?:IsOn|Level)\("([^"]*)"\))re");
	const std::regex ParamCall(R"re(\.(?:Number|Text|List|IsCustom)\("([^"]*)"\))re");
	const std::regex StandardCall(R"re((?:ForAsset|ForFolder)\("([^"]*)")re");
	int Checked = 0;
	for (const fs::directory_entry& File : fs::recursive_directory_iterator("../AssetDoctorOne/Source/AssetDoctorOne/Private"))
	{
		if (File.path().extension() != ".cpp")
		{
			continue;
		}
		const std::string Text = ReadWholeFile(File.path().string());
		const std::string Name = File.path().filename().string();
		for (std::sregex_iterator It(Text.begin(), Text.end(), RuleCall), End; It != End; ++It, ++Checked)
		{
			Expect(FindRule((*It)[1].str()) != nullptr, Name + ": no rule \"" + (*It)[1].str() + "\"");
		}
		for (std::sregex_iterator It(Text.begin(), Text.end(), ParamCall), End; It != End; ++It, ++Checked)
		{
			bool bKnown = false;
			for (const FStandard& Standard : GetStandards())
			{
				bKnown = bKnown || std::any_of(Standard.Params.begin(), Standard.Params.end(), [&](const FParam& Param) { return (*It)[1].str() == Param.Id; });
			}
			Expect(bKnown, Name + ": no parameter \"" + (*It)[1].str() + "\"");
		}
		for (std::sregex_iterator It(Text.begin(), Text.end(), StandardCall), End; It != End; ++It, ++Checked)
		{
			Expect(FindStandard((*It)[1].str()) != nullptr, Name + ": no standard \"" + (*It)[1].str() + "\"");
		}
	}
	Expect(Checked > 40, "ids in engine code: the scan found the calls (" + std::to_string(Checked) + ")");
}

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
	Expect(DefaultOf("Naming", "scheme") == "Epic", "standards: default naming scheme");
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

// ---- Profile: which entry rules an asset, which rules run, at what level, with which parameters ----

static AssetDoctor::FEntry Entry(const char* Standard, std::vector<std::string> Folders = {}, std::vector<std::string> Classes = {})
{
	AssetDoctor::FEntry E = AssetDoctor::DefaultEntry(*AssetDoctor::FindStandard(Standard));
	E.Folders = std::move(Folders);
	E.AssetClasses = std::move(Classes);
	return E;
}

static std::string LevelName(AssetDoctor::ERuleLevel Level)
{
	switch (Level)
	{
	case AssetDoctor::ERuleLevel::Off: return "off";
	case AssetDoctor::ERuleLevel::Error: return "error";
	case AssetDoctor::ERuleLevel::Warning: return "warning";
	default: return "info";
	}
}

static void ExpectLevel(const AssetDoctor::FStandardPlan& Plan, const char* RuleId, AssetDoctor::ERuleLevel Want, const std::string& Where)
{
	Expect(Plan.Level(RuleId) == Want, Where + ": " + RuleId + " is " + LevelName(Plan.Level(RuleId)) + ", expected " + LevelName(Want));
}

static void ProfileCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;
	const std::vector<std::string> Tex = { "/Script/Engine.Texture2D", "/Script/Engine.Texture", "/Script/CoreUObject.Object" };
	const std::vector<std::string> Mesh = { "/Script/Engine.StaticMesh", "/Script/Engine.StreamableRenderAsset", "/Script/CoreUObject.Object" };

	// The default profile: every standard on, every rule at its default level, parameters at their defaults.
	{
		const FResolver Resolver(DefaultProfile());
		const FStandardPlan Texture = Resolver.Resolve("Texture", "/Game/Env", Tex);
		Expect(Texture.IsEnabled() && Texture.EntryIndex >= 0, "profile: default profile has an entry for Texture");
		ExpectLevel(Texture, "Texture.TooBig", L::Warning, "default");
		ExpectLevel(Texture, "Texture.PowerOfTwo", L::Info, "default");
		ExpectLevel(Texture, "Texture.Suffix", L::Off, "default (off by default)");
		ExpectLevel(Texture, "Nope.Rule", L::Off, "default (unknown rule)");
		Expect(Texture.Number("maxSize") == 8192, "profile: default max texture size");
		Expect((Texture.List("normalSuffixes") == std::vector<std::string>{ "_N", "_Normal" }), "profile: default normal map suffixes come from the option");
		ExpectLevel(Resolver.Resolve("Usage", "/Game/Env", Tex), "Usage.Unreferenced", L::Off, "default");
		ExpectLevel(Resolver.Resolve("Usage", "/Game/Env", Tex), "Usage.BrokenReference", L::Error, "default");
		ExpectLevel(Resolver.Resolve("Blueprint", "/Game/Env", {}), "Blueprint.Compile", L::Error, "default");
		Expect(Resolver.Resolve("Location", "/Game", {}).Text("mapsFolder") == "Maps", "profile: default maps folder");
		Expect(Resolver.IsExcluded("/Game/Developers/Bob") && Resolver.IsExcluded("/Game/L10N") && !Resolver.IsExcluded("/Game/Env"), "profile: default profile skips Developers and L10N");
	}

	// A standard the profile does not mention, and a standard no entry covers here, fall back to the built-in default.
	{
		FProfile Profile;
		Profile.Entries.push_back(Entry("Naming", { "/Game/ThirdParty" }));
		Profile.Entries.back().bEnabled = false;
		const FResolver Resolver(Profile);
		Expect(Resolver.Resolve("Texture", "/Game/Env", Tex).IsEnabled() && Resolver.Resolve("Texture", "/Game/Env", Tex).EntryIndex == -1, "profile: unmentioned standard uses the built-in default entry");
		ExpectLevel(Resolver.Resolve("Texture", "/Game/Env", Tex), "Texture.TooBig", L::Warning, "unmentioned");
		Expect(!Resolver.Resolve("Naming", "/Game/ThirdParty/Pack", {}).IsEnabled(), "profile: scoped entry switches the standard off inside its folder");
		Expect(Resolver.Resolve("Naming", "/Game/ThirdParty", {}).EntryIndex == 0, "profile: the folder itself is covered");
		Expect(Resolver.Resolve("Naming", "/Game/Env", {}).IsEnabled() && Resolver.Resolve("Naming", "/Game/Env", {}).EntryIndex == -1, "profile: outside the folder the default entry applies");
		Expect(Resolver.Resolve("Naming", "/Game/ThirdPartyStuff", {}).IsEnabled(), "profile: a folder selector matches whole folder names only");
		Expect(!Resolver.Resolve("Naming", "/game/thirdparty/pack", {}).IsEnabled(), "profile: folder selectors ignore letter case");
		ExpectLevel(Resolver.Resolve("Naming", "/Game/ThirdParty/Pack", {}), "Naming.Affix", L::Off, "disabled standard");
	}

	// Most specific entry wins: deeper folder, then a type selector, then the later entry. It replaces, never merges.
	{
		FProfile Profile;
		Profile.Entries.push_back(Entry("Texture"));                                    // 0: everywhere
		Profile.Entries.back().Params = { { "maxSize", "4096" } };
		Profile.Entries.push_back(Entry("Texture", { "/Game/UI" }));                     // 1: folder depth 2
		Profile.Entries.push_back(Entry("Texture", { "/Game/UI/Icons" }));               // 2: folder depth 3
		Profile.Entries.push_back(Entry("Texture", {}, { "/Script/Engine.Texture2D" })); // 3: type only
		Profile.Entries.push_back(Entry("Texture", { "/Game" }));                        // 4: folder depth 1
		const FResolver Resolver(Profile);
		Expect(Resolver.Resolve("Texture", "/Game/Env", Tex).EntryIndex == 4, "profile: a folder selector beats a type-only one");
		Expect(Resolver.Resolve("Texture", "/Game/UI", Tex).EntryIndex == 1, "profile: deeper folder beats shallower");
		Expect(Resolver.Resolve("Texture", "/Game/UI/Icons/Small", Tex).EntryIndex == 2, "profile: deepest matching folder wins");
		Expect(Resolver.Resolve("Texture", "/Game/UI/Icons", Mesh).EntryIndex == 2, "profile: folder depth decides before type");
		Expect(Resolver.Resolve("Texture", "/Plugin/Stuff", Tex).EntryIndex == 3, "profile: type-only entry covers other roots");
		Expect(Resolver.Resolve("Texture", "/Plugin/Stuff", Mesh).EntryIndex == 0, "profile: type-only entry does not cover other types");
		Expect(Resolver.Resolve("Texture", "/Game/Env", Tex).Number("maxSize") == 8192, "profile: the winning entry replaces, the other entry's maxSize 4096 is not merged");
		Expect(Resolver.Resolve("Texture", "/Plugin/Stuff", Mesh).Number("maxSize") == 4096, "profile: parameter value of the winning entry");

		// Same folder depth: the entry naming a type wins; still equal: the later one.
		FProfile Same;
		Same.Entries.push_back(Entry("Texture", { "/Game/UI" }, { "/Script/Engine.Texture2D" }));
		Same.Entries.push_back(Entry("Texture", { "/Game/UI" }));
		Same.Entries.push_back(Entry("Texture", { "/Game/UI" }));
		const FResolver SameResolver(Same);
		Expect(SameResolver.Resolve("Texture", "/Game/UI", Tex).EntryIndex == 0, "profile: at equal folder depth the entry that names a type wins");
		Expect(SameResolver.Resolve("Texture", "/Game/UI", Mesh).EntryIndex == 2, "profile: equally specific entries: the later one wins");

		// A type selector matches subclasses (the class chain), by full path or by short name, ignoring case.
		FProfile Types;
		Types.Entries.push_back(Entry("Texture", {}, { "Texture" }));
		const FResolver TypeResolver(Types);
		Expect(TypeResolver.Resolve("Texture", "/Game/A", Tex).EntryIndex == 0, "profile: type selector matches an ancestor class by short name");
		Expect(TypeResolver.Resolve("Texture", "/Game/A", Mesh).EntryIndex == -1, "profile: type selector skips other classes");
		Expect(TypeResolver.Resolve("Texture", "/Game/A", {}).EntryIndex == -1, "profile: a folder has no type, so type selectors do not cover it");
		Expect(TypeResolver.HasTypeSelectors() && !FResolver(DefaultProfile()).HasTypeSelectors(), "profile: HasTypeSelectors");
		FProfile Full;
		Full.Entries.push_back(Entry("Texture", {}, { "/script/engine.texture2d" }));
		Expect(FResolver(Full).Resolve("Texture", "/Game/A", Tex).EntryIndex == 0, "profile: type selector by full class path");
	}

	// Rule overrides and parameters of one entry.
	{
		FProfile Profile;
		FEntry E = Entry("Texture", { "/Game/UI" });
		SetRule(E, "Texture.PowerOfTwo", L::Off);
		SetRule(E, "Texture.TooBig", L::Error);
		SetRule(E, "Texture.Suffix", L::Warning);
		SetParam(E, "maxSize", "1234");
		SetList(E, "suffixes", { "_X", "_Y" });
		SetList(E, "linearSuffixes", { "_ORM", "_ARM", "_MRA", "_RMA", "_R", "_AO", "_Mask", "_Roughness", "_Metallic", "_Height" });
		Profile.Entries.push_back(E);
		const FResolver Resolver(Profile);
		const FStandardPlan Plan = Resolver.Resolve("Texture", "/Game/UI", Tex);
		ExpectLevel(Plan, "Texture.PowerOfTwo", L::Off, "override");
		ExpectLevel(Plan, "Texture.TooBig", L::Error, "override");
		ExpectLevel(Plan, "Texture.Suffix", L::Warning, "override turns a default-off rule on");
		ExpectLevel(Plan, "Texture.NormalMap", L::Warning, "override leaves other rules alone");
		Expect(Plan.IsOn("Texture.TooBig") && !Plan.IsOn("Texture.PowerOfTwo"), "profile: IsOn follows the level");
		Expect(Plan.Number("maxSize") == 1234, "profile: custom number");
		Expect((Plan.List("suffixes") == std::vector<std::string>{ "_X", "_Y" }), "profile: custom list");
		Expect(Plan.IsCustom("suffixes") && !Plan.IsCustom("normalSuffixes"), "profile: IsCustom tells a custom value from an option");
		Expect(Plan.List("linearSuffixes").size() == 10 && !Plan.IsCustom("linearSuffixes"), "profile: a list equal to an option is stored as the option");
		Expect(Plan.Number("nope") == 0 && Plan.Text("nope").empty() && Plan.List("nope").empty(), "profile: unknown parameter reads as empty");

		// Partial entries: a parameter the entry does not mention keeps the standard's default.
		FProfile Partial;
		FEntry P;
		P.Standard = "Texture";
		P.Params = { { "maxSize", "2048" } };
		Partial.Entries.push_back(P);
		const FResolver PartialResolver(Partial);
		const FStandardPlan PartialPlan = PartialResolver.Resolve("Texture", "/Game/A", Tex);
		Expect(PartialPlan.Number("maxSize") == 2048 && PartialPlan.List("normalSuffixes").size() == 2, "profile: missing parameters fall back to the default");
		ExpectLevel(PartialPlan, "Texture.TooBig", L::Warning, "partial entry");
		ExpectLevel(PartialPlan, "Texture.Suffix", L::Off, "partial entry keeps default-off rules off");

		// A value that is not a number reads as the default.
		FProfile Bad;
		Bad.Entries.push_back(Entry("Texture"));
		SetParam(Bad.Entries.back(), "maxSize", "huge");
		Expect(FResolver(Bad).Resolve("Texture", "/Game/A", Tex).Number("maxSize") == 8192, "profile: a value that is not a number reads as the default");

		// Mesh limits and a custom text.
		FProfile Misc;
		Misc.Entries.push_back(Entry("StaticMesh"));
		SetParam(Misc.Entries.back(), "maxTrianglesWithoutLODs", "20000");
		Misc.Entries.push_back(Entry("Location"));
		SetParam(Misc.Entries.back(), "mapsFolder", "Levels");
		const FResolver MiscResolver(Misc);
		Expect(MiscResolver.Resolve("StaticMesh", "/Game/A", Mesh).Number("maxTrianglesWithoutLODs") == 20000, "profile: triangle limit");
		Expect(MiscResolver.Resolve("Location", "/Game/A", {}).Text("mapsFolder") == "Levels", "profile: custom text");
	}

	// The naming scheme: an option, or the project's own table.
	{
		FProfile Profile;
		Profile.Entries.push_back(Entry("Naming", { "/Game/Custom" }));
		SetNameTable(Profile.Entries.back(), { { "/Script/Engine.StaticMesh", "", "Mesh_", "" }, { "/Script/Engine.Blueprint", "/Script/Engine.Actor", "BPA_", "_X" } });
		Profile.Entries.push_back(Entry("Naming"));
		const FResolver Resolver(Profile);
		const FStandardPlan Custom = Resolver.Resolve("Naming", "/Game/Custom", {});
		Expect(Custom.IsCustom("scheme") && Custom.NameTable().size() == 2 && Custom.NameTable()[1].Suffix == "_X" && Custom.NameTable()[1].ParentClass == "/Script/Engine.Actor", "profile: custom naming table");
		const FStandardPlan Plain = Resolver.Resolve("Naming", "/Game/Env", {});
		Expect(!Plain.IsCustom("scheme") && Plain.Text("scheme") == "Epic" && Plain.NameTable().empty(), "profile: default naming scheme has no table of its own");
		Expect(Plain.List("legacyPrefixes").size() == 9, "profile: default legacy prefixes");
	}

	// Rule levels per rule: switching a rule off or changing its severity does not touch the others.
	{
		FProfile Profile;
		Profile.Entries.push_back(Entry("Naming"));
		SetRule(Profile.Entries.back(), "Naming.Casing", L::Off);
		SetRule(Profile.Entries.back(), "Naming.Characters", L::Warning);
		SetRule(Profile.Entries.back(), "Naming.Affix", L::Error);
		const FResolver Resolver(Profile);
		const FStandardPlan Plan = Resolver.Resolve("Naming", "/Game/A", {});
		ExpectLevel(Plan, "Naming.Casing", L::Off, "rule off");
		ExpectLevel(Plan, "Naming.Characters", L::Warning, "severity changed");
		ExpectLevel(Plan, "Naming.Affix", L::Error, "severity changed");
		ExpectLevel(Plan, "Naming.Separators", L::Warning, "untouched rule");
		// Setting a rule back to its default removes the override: the file only holds differences.
		SetRule(Profile.Entries.back(), "Naming.Affix", L::Warning);
		Expect(Profile.Entries.back().Rules.size() == 2, "profile: SetRule to the default level removes the override");
	}

	// Excluded folders, ignored assets and ignored single issues.
	{
		FProfile Profile;
		Profile.ExcludedFolders = { "/Game/ThirdParty/", "/Game/Developers" };
		Profile.IgnoredAssets = { "/Game/Env/Rock" };
		Profile.IgnoredIssues = { "Naming.Affix|/Game/Env/Tree", "Folder.Casing|/Game/env" };
		const FResolver Resolver(Profile);
		Expect(Resolver.IsExcluded("/Game/ThirdParty") && Resolver.IsExcluded("/Game/ThirdParty/Pack/Deep") && Resolver.IsExcluded("/game/developers/bob"), "profile: excluded folder covers itself and everything below, any letter case, trailing slash ignored");
		Expect(!Resolver.IsExcluded("/Game/ThirdPartyStuff") && !Resolver.IsExcluded("/Game/Env"), "profile: excluded folder matches whole names only");
		Expect(!Resolver.IsExcluded("/Game/L10N"), "profile: the built-in exclusions are part of the default profile, not of an empty one");
		Expect(Resolver.IsAssetIgnored("/Game/Env/Rock") && Resolver.IsAssetIgnored("/game/env/rock") && !Resolver.IsAssetIgnored("/Game/Env/Rock2"), "profile: ignored asset by package name");
		Expect(Resolver.IsIssueIgnored("Naming.Affix", "/Game/Env/Tree") && !Resolver.IsIssueIgnored("Naming.Casing", "/Game/Env/Tree"), "profile: ignored issue is one rule on one asset");
		Expect(Resolver.IsIssueIgnored("Folder.Casing", "/Game/Env"), "profile: ignored issue key ignores letter case");
	}

	// Entries naming a standard that does not exist never match anything.
	{
		FProfile Profile;
		FEntry E;
		E.Standard = "Imaginary";
		Profile.Entries.push_back(E);
		const FResolver Resolver(Profile);
		Expect(Resolver.Resolve("Imaginary", "/Game/A", {}).Standard == nullptr, "profile: unknown standard resolves to no plan");
		Expect(!Resolver.Resolve("Imaginary", "/Game/A", {}).IsEnabled() && Resolver.Resolve("Imaginary", "/Game/A", {}).Level("X.Y") == L::Off, "profile: an unknown standard runs nothing");
	}

	// The default profile lists every standard once and its parameters; it is what a first edit writes out.
	{
		const FProfile Profile = DefaultProfile();
		Expect(Profile.Entries.size() == GetStandards().size() && Profile.Version == 1, "profile: default profile has one entry per standard");
		Expect((Profile.ExcludedFolders == std::vector<std::string>{ "/Game/Developers", "/Game/L10N" }), "profile: default excluded folders");
	}
}

// ---- Legacy project settings: the in-memory profile equal to them ----

static AssetDoctor::FStandardPlan PlanOf(const AssetDoctor::FResolver& Resolver, const char* Standard)
{
	return Resolver.Resolve(Standard, "/Game/Env", { "/Script/Engine.Texture2D" });
}

static void LegacySettingsCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;

	// Untouched settings give the same behavior as the built-in default profile: every rule level and every parameter.
	{
		const FResolver Default(DefaultProfile());
		const FResolver FromSettings(ProfileFromLegacySettings(FLegacySettings()));
		for (const FStandard& Standard : GetStandards())
		{
			const FStandardPlan Want = PlanOf(Default, Standard.Id);
			const FStandardPlan Got = PlanOf(FromSettings, Standard.Id);
			Expect(Want.IsEnabled() == Got.IsEnabled(), std::string("legacy: default settings, ") + Standard.Id + " enabled");
			for (const FRule& Rule : Standard.Rules)
			{
				ExpectLevel(Got, Rule.Id, Want.Level(Rule.Id), "legacy defaults");
			}
			for (const FParam& Param : Standard.Params)
			{
				const std::string Where = std::string("legacy: default settings, ") + Standard.Id + "." + Param.Id;
				Expect(Want.Text(Param.Id) == Got.Text(Param.Id), Where + " value");
				Expect(Want.List(Param.Id) == Got.List(Param.Id), Where + " list");
				Expect(Want.IsCustom(Param.Id) == Got.IsCustom(Param.Id), Where + " custom flag");
			}
		}
		Expect(FromSettings.IsExcluded("/Game/Developers/X") && FromSettings.IsExcluded("/Game/L10N/zh") && !FromSettings.IsExcluded("/Game/Env"), "legacy: default excluded folders");
		Expect(FromSettings.GetProfile().Entries.size() == GetStandards().size(), "legacy: one entry per standard");
	}

	// A threshold of 0 and an empty list used to mean "check off": they become a rule that is off.
	{
		FLegacySettings S;
		S.MaxTextureSize = 0;
		S.MaxPathLength = 0;
		S.MaxTrianglesWithoutLODs = 0;
		S.MaxFunctionNodes = 0;
		S.MapsFolderName = "";
		S.NormalMapSuffixes = {};
		S.LinearTextureSuffixes = {};
		S.AllowedSampleRates = {};
		const FResolver Resolver(ProfileFromLegacySettings(S));
		ExpectLevel(PlanOf(Resolver, "Texture"), "Texture.TooBig", L::Off, "legacy: size 0");
		ExpectLevel(PlanOf(Resolver, "Texture"), "Texture.NormalMap", L::Off, "legacy: no normal suffixes");
		ExpectLevel(PlanOf(Resolver, "Texture"), "Texture.Linear", L::Off, "legacy: no linear suffixes");
		ExpectLevel(PlanOf(Resolver, "Texture"), "Texture.PowerOfTwo", L::Info, "legacy: power of two stays");
		ExpectLevel(PlanOf(Resolver, "Location"), "Location.PathTooLong", L::Off, "legacy: path length 0");
		ExpectLevel(PlanOf(Resolver, "Location"), "Location.Maps", L::Off, "legacy: no maps folder");
		ExpectLevel(PlanOf(Resolver, "Location"), "Location.TopLevel", L::Warning, "legacy: top level stays");
		ExpectLevel(PlanOf(Resolver, "StaticMesh"), "StaticMesh.NoLODs", L::Off, "legacy: triangles 0");
		ExpectLevel(PlanOf(Resolver, "Blueprint"), "Blueprint.FunctionSize", L::Off, "legacy: nodes 0");
		ExpectLevel(PlanOf(Resolver, "Blueprint"), "Blueprint.Compile", L::Error, "legacy: compile stays");
		ExpectLevel(PlanOf(Resolver, "Sound"), "Sound.SampleRate", L::Off, "legacy: no sample rates");
	}

	// Switches and values that differ from the default.
	{
		FLegacySettings S;
		S.bEnforcePascalCase = false;
		S.bCleanSeparators = false;
		S.bCheckAssetNameCharacters = false;
		S.bCheckFolderCharacters = false;
		S.bCheckFolderPascalCase = false;
		S.bCheckEmptyFolders = false;
		S.bNoTopLevelAssets = false;
		S.bCheckTexturePowerOfTwo = false;
		S.bCheckBrokenReferences = false;
		S.bCheckUnreferenced = true;
		S.bCheckBlueprintCompile = false;
		S.bCheckBlueprintLooseNodes = false;
		S.bCheckFunctionDescriptions = false;
		S.bCheckVariableTooltips = false;
		S.bCheckLightmapUVs = false;
		S.MaxTextureSize = 4096;
		S.MaxPathLength = 120;
		S.MaxTrianglesWithoutLODs = 12345;
		S.MaxFunctionNodes = 80;
		S.MapsFolderName = "Levels";
		S.DisallowedFolderNames = { "Stuff" };
		S.AllowedTextureSuffixes = { "_D", "_N" };
		S.LegacyPrefixes = {};
		S.AllowedSampleRates = { 44100, 48000 };
		const FResolver Resolver(ProfileFromLegacySettings(S));
		const FStandardPlan Naming = PlanOf(Resolver, "Naming");
		for (const char* Rule : { "Naming.Casing", "Naming.Separators", "Naming.Characters" })
		{
			ExpectLevel(Naming, Rule, L::Off, "legacy switches");
		}
		ExpectLevel(Naming, "Naming.Affix", L::Warning, "legacy switches");
		Expect(Naming.List("legacyPrefixes").empty() && !Naming.IsCustom("legacyPrefixes"), "legacy: no old prefixes is the 'none' option");
		const FStandardPlan Folder = PlanOf(Resolver, "Folder");
		ExpectLevel(Folder, "Folder.Characters", L::Off, "legacy switches");
		ExpectLevel(Folder, "Folder.Casing", L::Off, "legacy switches");
		ExpectLevel(Folder, "Folder.Empty", L::Off, "legacy switches");
		ExpectLevel(Folder, "Folder.Disallowed", L::Warning, "legacy switches");
		Expect((Folder.List("disallowedNames") == std::vector<std::string>{ "Stuff" }) && Folder.IsCustom("disallowedNames"), "legacy: custom disallowed names");
		const FStandardPlan Location = PlanOf(Resolver, "Location");
		ExpectLevel(Location, "Location.TopLevel", L::Off, "legacy switches");
		Expect(Location.Number("maxPathLength") == 120 && Location.Text("mapsFolder") == "Levels", "legacy: path length and maps folder");
		const FStandardPlan Texture = PlanOf(Resolver, "Texture");
		ExpectLevel(Texture, "Texture.PowerOfTwo", L::Off, "legacy switches");
		ExpectLevel(Texture, "Texture.Suffix", L::Warning, "legacy: suffixes turn the rule on at its default severity");
		Expect(Texture.Number("maxSize") == 4096 && (Texture.List("suffixes") == std::vector<std::string>{ "_D", "_N" }), "legacy: texture size and suffixes");
		ExpectLevel(PlanOf(Resolver, "Usage"), "Usage.BrokenReference", L::Off, "legacy switches");
		ExpectLevel(PlanOf(Resolver, "Usage"), "Usage.Unreferenced", L::Info, "legacy: unreferenced on at its default severity");
		Expect(PlanOf(Resolver, "StaticMesh").Number("maxTrianglesWithoutLODs") == 12345, "legacy: triangle limit");
		ExpectLevel(PlanOf(Resolver, "StaticMesh"), "StaticMesh.LightmapUVs", L::Off, "legacy switches");
		const FStandardPlan Blueprint = PlanOf(Resolver, "Blueprint");
		for (const char* Rule : { "Blueprint.Compile", "Blueprint.LooseNodes", "Blueprint.FunctionDescription", "Blueprint.VariableTooltip" })
		{
			ExpectLevel(Blueprint, Rule, L::Off, "legacy switches");
		}
		Expect(Blueprint.Number("maxFunctionNodes") == 80, "legacy: function node limit");
		Expect((PlanOf(Resolver, "Sound").List("sampleRates") == std::vector<std::string>{ "44100", "48000" }) && !PlanOf(Resolver, "Sound").IsCustom("sampleRates"), "legacy: 44.1k + 48k is an option");
	}

	// A custom naming table, custom sample rates, and the lists that stay as they were.
	{
		FLegacySettings S;
		S.bCustomNamingTable = true;
		S.NamingTable = { { "/Script/Engine.StaticMesh", "", "Mesh_", "" } };
		S.AllowedSampleRates = { 48000 };
		S.ExcludedFolders = { "/Game/ThirdParty" };
		S.IgnoredAssets = { "/Game/Env/Rock" };
		S.IgnoredIssues = { "Naming.Affix|/Game/Env/Tree" };
		const FResolver Resolver(ProfileFromLegacySettings(S));
		const FStandardPlan Naming = PlanOf(Resolver, "Naming");
		Expect(Naming.IsCustom("scheme") && Naming.NameTable().size() == 1 && Naming.NameTable()[0].Prefix == "Mesh_", "legacy: a project's own naming table is the custom scheme");
		Expect(PlanOf(Resolver, "Sound").IsCustom("sampleRates") && PlanOf(Resolver, "Sound").List("sampleRates") == std::vector<std::string>{ "48000" }, "legacy: custom sample rates");
		Expect(Resolver.IsExcluded("/Game/ThirdParty/X") && !Resolver.IsExcluded("/Game/Developers/X"), "legacy: excluded folders replace the built-in ones");
		Expect(Resolver.IsAssetIgnored("/Game/Env/Rock") && Resolver.IsIssueIgnored("Naming.Affix", "/Game/Env/Tree"), "legacy: ignore lists carry over");
	}
}

// ---- Reading a profile file ----

// A just-enough JSON text reader for the tests: the editor module converts the engine's JSON tree into the same nodes.
struct FMiniJson
{
	const std::string& Text;
	std::size_t Pos = 0;

	void Space() { while (Pos < Text.size() && (Text[Pos] == ' ' || Text[Pos] == '\n' || Text[Pos] == '\t' || Text[Pos] == '\r')) ++Pos; }

	std::string Str()
	{
		std::string Out;
		++Pos; // opening quote
		while (Pos < Text.size() && Text[Pos] != '"')
		{
			if (Text[Pos] != '\\')
			{
				Out += Text[Pos++];
				continue;
			}
			const char Escaped = Text[Pos + 1];
			Pos += 2;
			switch (Escaped)
			{
			case 'n': Out += '\n'; break;
			case 'r': Out += '\r'; break;
			case 't': Out += '\t'; break;
			case 'u': Out += char(std::strtol(Text.substr(Pos, 4).c_str(), nullptr, 16)); Pos += 4; break; // the writer only escapes ASCII controls
			default: Out += Escaped; break;
			}
		}
		++Pos;
		return Out;
	}

	AssetDoctor::FJsonNode Value()
	{
		using AssetDoctor::FJsonNode;
		Space();
		if (Text[Pos] == '{')
		{
			std::vector<std::pair<std::string, FJsonNode>> Members;
			++Pos;
			Space();
			while (Text[Pos] != '}')
			{
				Space();
				const std::string Key = Str();
				Space();
				++Pos; // colon
				Members.emplace_back(Key, Value());
				Space();
				if (Text[Pos] == ',') { ++Pos; Space(); }
			}
			++Pos;
			return FJsonNode::Object(std::move(Members));
		}
		if (Text[Pos] == '[')
		{
			std::vector<FJsonNode> Items;
			++Pos;
			Space();
			while (Text[Pos] != ']')
			{
				Items.push_back(Value());
				Space();
				if (Text[Pos] == ',') { ++Pos; Space(); }
			}
			++Pos;
			return FJsonNode::Array(std::move(Items));
		}
		if (Text[Pos] == '"')
		{
			return FJsonNode::String(Str());
		}
		if (Text.compare(Pos, 4, "true") == 0) { Pos += 4; return FJsonNode::Bool(true); }
		if (Text.compare(Pos, 5, "false") == 0) { Pos += 5; return FJsonNode::Bool(false); }
		if (Text.compare(Pos, 4, "null") == 0) { Pos += 4; return FJsonNode(); }
		char* End = nullptr;
		const double Number = std::strtod(Text.c_str() + Pos, &End);
		Pos = std::size_t(End - Text.c_str());
		return FJsonNode::Number(Number);
	}
};

static AssetDoctor::FProfileRead ReadText(const std::string& Json)
{
	FMiniJson Reader{ Json };
	return AssetDoctor::ReadProfile(Reader.Value());
}

/** "unknown entries[0].colour" for every problem, sorted: the test compares the whole list. */
static std::vector<std::string> ProblemList(const AssetDoctor::FProfileRead& Read)
{
	std::vector<std::string> Out;
	for (const AssetDoctor::FProfileProblem& Problem : Read.Problems)
	{
		Out.push_back(std::string(Problem.Kind == AssetDoctor::EProfileProblem::UnknownField ? "unknown " : "invalid ") + Problem.Path);
	}
	std::sort(Out.begin(), Out.end());
	return Out;
}

static void ExpectProblems(const AssetDoctor::FProfileRead& Read, std::vector<std::string> Want, const std::string& Where)
{
	std::sort(Want.begin(), Want.end());
	const std::vector<std::string> Got = ProblemList(Read);
	if (Got != Want)
	{
		std::string Text;
		for (const std::string& Line : Got) { Text += "[" + Line + "] "; }
		Expect(false, Where + ": problems were " + Text);
	}
}

static void ProfileReadCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;
	const std::vector<std::string> Tex = { "/Script/Engine.Texture2D", "/Script/Engine.Texture", "/Script/CoreUObject.Object" };

	// Only a version: every standard runs on its defaults, the built-in folders are excluded.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1 })");
		ExpectProblems(Read, {}, "read: bare version");
		const FResolver Resolver(Read.Profile);
		ExpectLevel(Resolver.Resolve("Texture", "/Game/Env", Tex), "Texture.TooBig", L::Warning, "read: bare version");
		Expect(Resolver.IsExcluded("/Game/Developers/Bob"), "read: no excludedFolders keeps the built-in excluded folders");
	}

	// The example of docs/design/profile.md.
	{
		const FProfileRead Read = ReadText(R"({
			"version": 1,
			"entries": [
				{ "standard": "Naming", "params": { "scheme": "EpicAllar" } },
				{ "standard": "Naming", "folders": ["/Game/ThirdParty"], "enabled": false },
				{ "standard": "Texture", "params": { "maxSize": 4096 },
					"rules": { "Texture.PowerOfTwo": "off", "Texture.TooBig": "error" } },
				{ "standard": "Texture", "folders": ["/Game/UI"], "types": ["/Script/Engine.Texture2D"], "rules": { "Texture.PowerOfTwo": "off" } }
			],
			"excludedFolders": ["/Game/Developers"],
			"ignoredAssets": ["/Game/Env/Rock"],
			"ignoredIssues": ["Naming.Affix|/Game/Env/rock"]
		})");
		ExpectProblems(Read, {}, "read: the documented example");
		const FResolver Resolver(Read.Profile);
		Expect(!Resolver.Resolve("Naming", "/Game/ThirdParty/Pack", {}).IsEnabled(), "read: folder entry switches Naming off");
		Expect(Resolver.Resolve("Naming", "/Game/Env", {}).IsEnabled(), "read: Naming elsewhere stays on");
		const FStandardPlan Env = Resolver.Resolve("Texture", "/Game/Env", Tex);
		Expect(Env.Number("maxSize") == 4096, "read: a number parameter");
		ExpectLevel(Env, "Texture.TooBig", L::Error, "read: severity override");
		ExpectLevel(Env, "Texture.PowerOfTwo", L::Off, "read: rule off");
		ExpectLevel(Env, "Texture.NormalMap", L::Warning, "read: other rules keep their default");
		const FStandardPlan Ui = Resolver.Resolve("Texture", "/Game/UI/Icons", Tex);
		Expect(Ui.EntryIndex == 3 && Ui.Number("maxSize") == 8192, "read: the UI entry replaces, it does not merge maxSize 4096");
		ExpectLevel(Ui, "Texture.TooBig", L::Warning, "read: UI entry: default severity");
		Expect(Resolver.IsExcluded("/Game/Developers") && !Resolver.IsExcluded("/Game/L10N"), "read: excludedFolders replaces the built-in ones");
		Expect(Resolver.IsAssetIgnored("/Game/Env/Rock") && Resolver.IsIssueIgnored("Naming.Affix", "/Game/Env/rock"), "read: ignore lists");
	}

	// An explicit empty excludedFolders means nothing is excluded.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1, "excludedFolders": [] })");
		Expect(!FResolver(Read.Profile).IsExcluded("/Game/Developers/Bob"), "read: empty excludedFolders excludes nothing");
	}

	// A default-off rule is switched on by naming a level; naming "off" for it is the default.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1, "entries": [ { "standard": "Usage", "rules": { "Usage.Unreferenced": "info", "Usage.BrokenReference": "off" } } ] })");
		ExpectProblems(Read, {}, "read: switch a rule on");
		const FResolver Resolver(Read.Profile);
		const FStandardPlan Usage = Resolver.Resolve("Usage", "/Game", Tex);
		ExpectLevel(Usage, "Usage.Unreferenced", L::Info, "read: default-off rule switched on");
		ExpectLevel(Usage, "Usage.BrokenReference", L::Off, "read: rule switched off");
	}

	// Parameters: option values, custom numbers, custom texts, custom lists, a custom naming table.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1, "entries": [
			{ "standard": "Location", "params": { "maxPathLength": 100, "mapsFolder": "Levels" } },
			{ "standard": "Folder", "params": { "disallowedNames": ["Misc", "Temp"] } },
			{ "standard": "Sound", "params": { "sampleRates": [44100, 48000] } },
			{ "standard": "Texture", "params": { "maxSize": "4096", "suffixes": ["_X"], "normalSuffixes": "none" } },
			{ "standard": "Naming", "folders": ["/Game/Mine"], "params": { "scheme": {
				"/Script/Engine.StaticMesh": "Mesh_",
				"/Script/Engine.SoundCue": { "prefix": "A_", "suffix": "_Cue" },
				"/Script/Engine.Material": ["M_", "PPM_"],
				"/Script/Engine.Blueprint": { "prefix": "AC_", "parent": "/Script/Engine.ActorComponent" } } } }
		] })");
		ExpectProblems(Read, {}, "read: parameters");
		const FResolver Resolver(Read.Profile);
		const FStandardPlan Location = Resolver.Resolve("Location", "/Game", {});
		Expect(Location.Number("maxPathLength") == 100 && !Location.IsCustom("maxPathLength"), "read: number that is an option");
		Expect(Location.Text("mapsFolder") == "Levels" && Location.IsCustom("mapsFolder"), "read: custom text");
		const FStandardPlan Folder = Resolver.Resolve("Folder", "/Game", {});
		Expect((Folder.List("disallowedNames") == std::vector<std::string>{ "Misc", "Temp" }) && Folder.IsCustom("disallowedNames"), "read: custom list");
		Expect((Resolver.Resolve("Sound", "/Game", {}).List("sampleRates") == std::vector<std::string>{ "44100", "48000" }), "read: a list of numbers");
		Expect(!Resolver.Resolve("Sound", "/Game", {}).IsCustom("sampleRates"), "read: a list equal to an option is that option");
		const FStandardPlan Texture = Resolver.Resolve("Texture", "/Game", Tex);
		Expect(Texture.Number("maxSize") == 4096, "read: number given as option text");
		Expect((Texture.List("suffixes") == std::vector<std::string>{ "_X" }) && Texture.List("normalSuffixes").empty(), "read: custom list and the 'none' option");
		const FStandardPlan Naming = Resolver.Resolve("Naming", "/Game/Mine/X", {});
		Expect(Naming.IsCustom("scheme") && Naming.NameTable().size() == 5, "read: custom naming table has a row per prefix");
		if (Naming.NameTable().size() == 5)
		{
			const std::vector<FNameRow>& Table = Naming.NameTable();
			Expect(Table[0].AssetClass == "/Script/Engine.StaticMesh" && Table[0].Prefix == "Mesh_" && Table[0].Suffix.empty() && Table[0].ParentClass.empty(), "read: table row from a string");
			Expect(Table[1].Prefix == "A_" && Table[1].Suffix == "_Cue", "read: table row with a suffix");
			Expect(Table[2].Prefix == "M_" && Table[3].Prefix == "PPM_" && Table[3].AssetClass == "/Script/Engine.Material", "read: several prefixes for one class");
			Expect(Table[4].ParentClass == "/Script/Engine.ActorComponent", "read: table row with a parent class");
		}
		Expect(!Resolver.Resolve("Naming", "/Game/Env", {}).IsCustom("scheme"), "read: the custom table is scoped to its folder");
	}

	// Unknown fields are reported, everything understood still applies.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1, "colour": 1, "entries": [
			{ "standard": "Texture", "colour": "red", "params": { "maxSzie": 4096, "maxSize": 2048 }, "rules": { "Texture.Nope": "off", "Naming.Affix": "off", "Texture.TooBig": "info" } },
			{ "standard": "Mesh" },
			{ "standard": "Usage", "folders": ["/Game/A"] }
		] })");
		ExpectProblems(Read, { "unknown colour", "unknown entries[0].colour", "unknown entries[0].params.maxSzie", "unknown entries[0].rules.Texture.Nope",
			"unknown entries[0].rules.Naming.Affix", "unknown entries[1].standard" }, "read: unknown fields");
		const FResolver Resolver(Read.Profile);
		const FStandardPlan Texture = Resolver.Resolve("Texture", "/Game", Tex);
		Expect(Texture.Number("maxSize") == 2048, "read: known parameter of an entry with unknown fields applies");
		ExpectLevel(Texture, "Texture.TooBig", L::Info, "read: known rule override applies");
		Expect(Resolver.Resolve("Usage", "/Game/A", Tex).EntryIndex >= 0, "read: entries after a dropped one are kept");
		Expect(Read.Profile.Entries.size() == 2, "read: the entry with an unknown standard is dropped");
	}

	// Invalid values are reported and fall back to the default, they are not silently taken.
	{
		const FProfileRead Read = ReadText(R"({ "version": "one", "entries": [
			{ "standard": "Texture", "enabled": "yes", "params": { "maxSize": "huge" }, "rules": { "Texture.TooBig": "fatal", "Texture.NormalMap": 3 } },
			{ "standard": "Location", "folders": "/Game", "types": [1], "enabled": false },
			{ "standard": "Naming", "folders": ["Game/UI", "/Game/Ok"], "enabled": false },
			{ "standard": "Location", "params": { "maxPathLength": 12.5, "mapsFolder": "" } },
			{ "standard": "Sound", "params": { "sampleRates": [44100, true], "x": 1 } },
			{ "params": {} },
			42
		], "excludedFolders": "/Game/X", "ignoredAssets": [5], "ignoredIssues": ["NoPipe", "Naming.Affix|/Game/Ok", "Nope.Rule|/Game/Ok"] })");
		ExpectProblems(Read, {
			"invalid version", "invalid entries[0].enabled", "invalid entries[0].params.maxSize", "invalid entries[0].rules.Texture.TooBig", "invalid entries[0].rules.Texture.NormalMap",
			"invalid entries[1].folders", "invalid entries[1].types[0]", "invalid entries[1]", "invalid entries[2].folders[0]", "invalid entries[2]",
			"invalid entries[3].params.maxPathLength", "invalid entries[3].params.mapsFolder",
			"invalid entries[4].params.sampleRates[1]", "unknown entries[4].params.x",
			"invalid entries[5].standard", "invalid entries[6]", "invalid excludedFolders", "invalid ignoredAssets[0]", "invalid ignoredIssues[0]", "unknown ignoredIssues[2]" }, "read: invalid values");
		const FResolver Resolver(Read.Profile);
		const FStandardPlan Texture = Resolver.Resolve("Texture", "/Game", Tex);
		Expect(Texture.IsEnabled() && Texture.Number("maxSize") == 8192, "read: invalid enabled / maxSize fall back to the defaults");
		ExpectLevel(Texture, "Texture.TooBig", L::Warning, "read: invalid level falls back to the default");
		const FStandardPlan Location = Resolver.Resolve("Location", "/Game", {});
		Expect(Location.EntryIndex == 1 && Location.Number("maxPathLength") == 140 && Location.Text("mapsFolder") == "Maps", "read: invalid number / text fall back, the entry stays");
		Expect(Location.IsEnabled(), "read: an entry with a wrong selector is dropped, not widened to everywhere");
		Expect(Resolver.Resolve("Naming", "/Game/Ok", {}).IsEnabled() && Resolver.Resolve("Naming", "/Game/Other", {}).IsEnabled(), "read: an entry with a wrong folder is dropped as a whole");
		Expect((Resolver.Resolve("Sound", "/Game", {}).List("sampleRates") == std::vector<std::string>{ "22050", "44100", "48000" }), "read: a list with a bad item falls back as a whole");
		Expect(Resolver.IsExcluded("/Game/Developers/Bob"), "read: invalid excludedFolders falls back to the built-in ones");
		Expect(Resolver.IsIssueIgnored("Naming.Affix", "/Game/Ok"), "read: valid ignored issue kept");
		Expect(Read.Profile.Version == 1, "read: invalid version reads as 1");
	}

	// Version: missing and newer are reported, the file is still read.
	{
		ExpectProblems(ReadText(R"({ "entries": [] })"), { "invalid version" }, "read: missing version");
		const FProfileRead Newer = ReadText(R"({ "version": 2, "entries": [ { "standard": "Usage", "folders": ["/Game/A"] } ] })");
		ExpectProblems(Newer, { "invalid version" }, "read: newer version");
		Expect(Newer.Profile.Entries.size() == 1, "read: a newer file is read as far as it is understood");
	}

	// Not an object at all.
	{
		const FProfileRead Read = ReadText(R"([1, 2])");
		ExpectProblems(Read, { "invalid " }, "read: root is not an object");
		Expect(FResolver(Read.Profile).Resolve("Texture", "/Game", Tex).Number("maxSize") == 8192, "read: not an object reads as the default profile");
	}

	// Every problem says where and what, in both languages.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1, "entries": [ { "standard": "Texture", "params": { "maxSize": "huge" } } ] })");
		Expect(Read.Problems.size() == 1 && Read.Problems[0].Path == "entries[0].params.maxSize"
			&& !Read.Problems[0].MessageEn.empty() && !Read.Problems[0].MessageZh.empty()
			&& Read.Problems[0].MessageEn.find("huge") != std::string::npos, "read: problem carries path and texts that quote the value");
	}
}

// ---- Standards catalog, profile check result, JSON text ----

static const AssetDoctor::FJsonNode* Member(const AssetDoctor::FJsonNode* Node, const std::string& Key)
{
	if (!Node || !Node->IsObject())
	{
		return nullptr;
	}
	for (std::size_t Index = 0; Index < Node->Keys.size(); ++Index)
	{
		if (Node->Keys[Index] == Key)
		{
			return &Node->Items[Index];
		}
	}
	return nullptr;
}

/** The item of an array whose "id" is Id. */
static const AssetDoctor::FJsonNode* ById(const AssetDoctor::FJsonNode* Array, const std::string& Id)
{
	if (!Array || !Array->IsArray())
	{
		return nullptr;
	}
	for (const AssetDoctor::FJsonNode& Item : Array->Items)
	{
		const AssetDoctor::FJsonNode* Value = Member(&Item, "id");
		if (Value && Value->IsString() && Value->Text == Id)
		{
			return &Item;
		}
	}
	return nullptr;
}

static std::string TextOf(const AssetDoctor::FJsonNode* Node)
{
	return Node && Node->IsString() ? Node->Text : std::string("<not a string>");
}

static double NumberOf(const AssetDoctor::FJsonNode* Node)
{
	return Node && Node->IsNumber() ? Node->Num : -1.0;
}

static bool BoolOf(const AssetDoctor::FJsonNode* Node, bool bFallback)
{
	return Node && Node->Type == AssetDoctor::FJsonNode::EType::Bool ? Node->bValue : bFallback;
}

static std::size_t CountOf(const AssetDoctor::FJsonNode* Node)
{
	return Node && Node->IsArray() ? Node->Items.size() : 9999;
}

static bool HasBothLanguages(const AssetDoctor::FJsonNode* Label)
{
	const AssetDoctor::FJsonNode* En = Member(Label, "en");
	const AssetDoctor::FJsonNode* Zh = Member(Label, "zh");
	return En && Zh && En->IsString() && Zh->IsString() && !En->Text.empty() && !Zh->Text.empty();
}

static AssetDoctor::FJsonNode ParseJson(const std::string& Text)
{
	FMiniJson Reader{ Text };
	return Reader.Value();
}

static void JsonTextCases()
{
	using namespace AssetDoctor;
	Expect(ToJsonText(FJsonNode::Number(4096)) == "4096", "json text: a whole number has no decimals");
	Expect(ToJsonText(FJsonNode::Number(-3)) == "-3", "json text: negative number");
	Expect(ToJsonText(FJsonNode::Number(0.5)) == "0.5", "json text: fraction");
	Expect(ToJsonText(FJsonNode::Bool(true)) == "true" && ToJsonText(FJsonNode::Bool(false)) == "false", "json text: booleans");
	Expect(ToJsonText(FJsonNode()) == "null", "json text: null");
	Expect(ToJsonText(FJsonNode::String(std::string("a\"b\\c\nd\te\x01") + "\xE4\xB8\xAD")) == "\"a\\\"b\\\\c\\nd\\te\\u0001\xE4\xB8\xAD\"", "json text: escapes quotes, backslash, control characters and keeps UTF-8");
	Expect(ToJsonText(FJsonNode::Array({})) == "[]" && ToJsonText(FJsonNode::Object({})) == "{}", "json text: empty array and object");
	const FJsonNode Sample = FJsonNode::Object({
		{ "a", FJsonNode::Number(1) },
		{ "b", FJsonNode::Array({ FJsonNode::Number(1), FJsonNode::String("x") }) },
		{ "c", FJsonNode::Array({ FJsonNode::Object({ { "d", FJsonNode::Bool(true) } }) }) },
	});
	Expect(ToJsonText(Sample) == "{\n  \"a\": 1,\n  \"b\": [1, \"x\"],\n  \"c\": [\n    {\n      \"d\": true\n    }\n  ]\n}",
		"json text: 2-space indent, lists of plain values on one line, got:\n" + ToJsonText(Sample));
}

static void CatalogCases()
{
	using namespace AssetDoctor;
	const FJsonNode Catalog = ParseJson(ToJsonText(BuildCatalog()));
	const FJsonNode* Standards = Member(&Catalog, "standards");

	Expect(TextOf(Member(&Catalog, "tool")) == "AssetDoctorOne" && NumberOf(Member(&Catalog, "schema")) == 1, "catalog: tool and schema");
	const FJsonNode* File = Member(&Catalog, "profile");
	Expect(TextOf(Member(File, "file")) == "Config/AssetDoctorOne/Profile.json" && NumberOf(Member(File, "version")) == 1, "catalog: names the profile file and its version");
	Expect(CountOf(Member(File, "ruleLevels")) == 4 && TextOf(&Member(File, "ruleLevels")->Items[0]) == "off", "catalog: the four rule levels");
	Expect(HasBothLanguages(Member(File, "precedence")), "catalog: the precedence rule is explained in both languages");
	Expect(CountOf(Member(File, "entryFields")) >= 5, "catalog: the entry fields are described");
	if (Member(File, "entryFields"))
	{
		for (const FJsonNode& Field : Member(File, "entryFields")->Items)
		{
			Expect(HasBothLanguages(Member(&Field, "description")), "catalog: entry field " + TextOf(Member(&Field, "name")) + " has both languages");
		}
	}

	std::vector<std::string> Ids;
	std::size_t NumRules = 0;
	if (Standards && Standards->IsArray())
	{
		for (const FJsonNode& Standard : Standards->Items)
		{
			Ids.push_back(TextOf(Member(&Standard, "id")));
			NumRules += CountOf(Member(&Standard, "rules"));
			Expect(HasBothLanguages(Member(&Standard, "title")), "catalog: standard " + Ids.back() + " has a title in both languages");
			Expect(Member(&Standard, "defaultEntry") != nullptr, "catalog: standard " + Ids.back() + " has a default entry");
		}
	}
	Expect(Ids == std::vector<std::string>({ "Naming", "Folder", "Location", "Texture", "StaticMesh", "Usage", "Blueprint", "Sound" }), "catalog: the eight standards in order");
	Expect(NumRules == 26, "catalog: 26 rules in all");

	const FJsonNode* Texture = ById(Standards, "Texture");
	const FJsonNode* Rules = Member(Texture, "rules");
	const FJsonNode* TooBig = ById(Rules, "Texture.TooBig");
	Expect(TextOf(Member(TooBig, "severity")) == "warning" && TextOf(Member(TooBig, "defaultLevel")) == "warning", "catalog: Texture.TooBig is a warning by default");
	Expect(BoolOf(Member(TooBig, "autoFix"), false) && !BoolOf(Member(TooBig, "deep"), true) && BoolOf(Member(TooBig, "defaultOn"), false), "catalog: Texture.TooBig is auto-fixable, not deep, on by default");
	Expect(HasBothLanguages(Member(TooBig, "title")) && HasBothLanguages(Member(TooBig, "why")) && HasBothLanguages(Member(TooBig, "howToFix")), "catalog: Texture.TooBig has title, why and howToFix in both languages");
	const FJsonNode* Suffix = ById(Rules, "Texture.Suffix");
	Expect(TextOf(Member(Suffix, "defaultLevel")) == "off" && !BoolOf(Member(Suffix, "defaultOn"), true) && TextOf(Member(Suffix, "severity")) == "warning", "catalog: Texture.Suffix is off by default and a warning when switched on");
	Expect(BoolOf(Member(ById(Member(ById(Standards, "Blueprint"), "rules"), "Blueprint.Compile"), "deep"), false), "catalog: Blueprint.Compile is a deep rule");
	const FJsonNode* Affix = ById(Member(ById(Standards, "Naming"), "rules"), "Naming.Affix");
	Expect(Affix && Member(Affix, "howToFix") == nullptr && BoolOf(Member(Affix, "autoFix"), false), "catalog: a rule the one-click fix handles has no howToFix text");

	const FJsonNode* MaxSize = ById(Member(Texture, "params"), "maxSize");
	Expect(TextOf(Member(MaxSize, "kind")) == "number" && NumberOf(Member(MaxSize, "default")) == 8192 && BoolOf(Member(MaxSize, "allowCustom"), false), "catalog: maxSize is a number parameter, default 8192, custom allowed");
	const FJsonNode* Options = Member(MaxSize, "options");
	Expect(CountOf(Options) == 3 && NumberOf(Member(&Options->Items[0], "value")) == 2048 && NumberOf(Member(&Options->Items[2], "value")) == 8192, "catalog: maxSize options are the numbers 2048, 4096, 8192");
	Expect(HasBothLanguages(Member(MaxSize, "title")) && HasBothLanguages(Member(&Options->Items[0], "title")), "catalog: maxSize and its options are described in both languages");
	Expect(TextOf(Member(Member(MaxSize, "custom"), "type")) == "number" && HasBothLanguages(Member(Member(MaxSize, "custom"), "description")), "catalog: maxSize custom value is a number");

	const FJsonNode* Maps = ById(Member(ById(Standards, "Location"), "params"), "mapsFolder");
	Expect(TextOf(Member(Maps, "kind")) == "text" && TextOf(Member(Maps, "default")) == "Maps" && TextOf(Member(Member(Maps, "custom"), "type")) == "string", "catalog: mapsFolder is a text parameter, default \"Maps\"");

	const FJsonNode* Scheme = ById(Member(ById(Standards, "Naming"), "params"), "scheme");
	Expect(TextOf(Member(Scheme, "kind")) == "choice" && TextOf(Member(Scheme, "default")) == "Epic" && TextOf(Member(Member(Scheme, "custom"), "type")) == "object", "catalog: Naming scheme is a choice, default Epic, custom = a table object");
	Expect(CountOf(Member(Scheme, "options")) == 2 && Member(Member(Scheme, "custom"), "itemType") == nullptr, "catalog: Naming scheme has two ready-made options and no item type");

	const FJsonNode* Rates = ById(Member(ById(Standards, "Sound"), "params"), "sampleRates");
	Expect(TextOf(Member(Rates, "kind")) == "list" && TextOf(Member(Rates, "default")) == "common", "catalog: sampleRates is a list parameter, default common");
	const FJsonNode* Common = nullptr;
	if (const FJsonNode* RateOptions = Member(Rates, "options"))
	{
		for (const FJsonNode& Option : RateOptions->Items)
		{
			if (TextOf(Member(&Option, "value")) == "common") { Common = &Option; }
		}
	}
	Expect(CountOf(Member(Common, "items")) == 3 && NumberOf(&Member(Common, "items")->Items[0]) == 22050, "catalog: the sample rate list holds numbers");
	Expect(TextOf(Member(Member(Rates, "custom"), "type")) == "array" && TextOf(Member(Member(Rates, "custom"), "itemType")) == "number", "catalog: a custom sample rate list is an array of numbers");
	const FJsonNode* Legacy = ById(Member(ById(Standards, "Naming"), "params"), "legacyPrefixes");
	Expect(TextOf(Member(Member(Legacy, "custom"), "itemType")) == "string", "catalog: a custom prefix list is an array of texts");
}

/** Everything the catalog says can be written into a profile reads back without a problem, as the same value. */
static void CatalogRoundTripCases()
{
	using namespace AssetDoctor;
	const FJsonNode Catalog = ParseJson(ToJsonText(BuildCatalog()));
	const FJsonNode* Standards = Member(&Catalog, "standards");
	for (const FJsonNode& Standard : Standards->Items)
	{
		const std::string StandardId = TextOf(Member(&Standard, "id"));
		const FJsonNode* Params = Member(&Standard, "params");
		for (const FJsonNode& Param : Params ? Params->Items : std::vector<FJsonNode>())
		{
			const std::string ParamId = TextOf(Member(&Param, "id"));
			std::vector<std::string> Written; // JSON texts of the values the catalog offers
			Written.push_back(ToJsonText(*Member(&Param, "default")));
			for (const FJsonNode& Option : Member(&Param, "options")->Items)
			{
				Written.push_back(ToJsonText(*Member(&Option, "value")));
			}
			for (const std::string& Value : Written)
			{
				const std::string Where = "catalog round trip: " + StandardId + "." + ParamId + " = " + Value;
				const FProfileRead Read = ReadText("{ \"version\": 1, \"entries\": [ { \"standard\": \"" + StandardId + "\", \"params\": { \"" + ParamId + "\": " + Value + " } } ] }");
				Expect(Read.Problems.empty() && Read.Profile.Entries.size() == 1, Where + " reads without problems (" + (Read.Problems.empty() ? "" : Read.Problems[0].MessageEn) + ")");
				if (!Read.Profile.Entries.empty())
				{
					std::string Held;
					for (const auto& Pair : Read.Profile.Entries[0].Params)
					{
						if (Pair.first == ParamId) { Held = Pair.second; }
					}
					std::string Want = Value;
					if (!Want.empty() && Want[0] == '"') { Want = Want.substr(1, Want.size() - 2); }
					Expect(Held == Want, Where + " reads back as \"" + Held + "\"");
				}
			}
		}
	}

	// The default entries, written out as the catalog shows them, are the built-in default profile.
	std::vector<FJsonNode> Entries;
	for (const FJsonNode& Standard : Standards->Items)
	{
		Entries.push_back(*Member(&Standard, "defaultEntry"));
	}
	const FProfileRead Read = ReadText(ToJsonText(FJsonNode::Object({ { "version", FJsonNode::Number(1) }, { "entries", FJsonNode::Array(Entries) } })));
	Expect(Read.Problems.empty(), "catalog round trip: the default entries read without problems");
	const FProfile Default = DefaultProfile();
	Expect(Read.Profile.Entries.size() == Default.Entries.size(), "catalog round trip: one default entry per standard");
	for (std::size_t Index = 0; Index < Read.Profile.Entries.size() && Index < Default.Entries.size(); ++Index)
	{
		const FEntry& Got = Read.Profile.Entries[Index];
		const FEntry& Want = Default.Entries[Index];
		Expect(Got.Standard == Want.Standard && Got.bEnabled == Want.bEnabled && Got.Params == Want.Params && Got.Folders.empty() && Got.AssetClasses.empty(),
			"catalog round trip: the default entry of " + Want.Standard + " is the built-in one");
	}
	// Rules: what counts is the level each rule ends up with.
	const FResolver FromCatalog(Read.Profile);
	const FResolver Builtin(DefaultProfile());
	for (const FRule* Rule : RulesInListOrder())
	{
		const std::string Standard = StandardIdOfRule(Rule->Id);
		Expect(FromCatalog.Resolve(Standard, "/Game/X", {}).Level(Rule->Id) == Builtin.Resolve(Standard, "/Game/X", {}).Level(Rule->Id),
			std::string("catalog round trip: ") + Rule->Id + " has its default level");
	}
}

static void EntryToNodeCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;
	FEntry Naming = Entry("Naming", { "/Game/UI" }, { "/Script/Engine.Texture2D" });
	Naming.bEnabled = false;
	SetNameTable(Naming, {
		{ "/Script/Engine.StaticMesh", "", "SM_", "" },
		{ "/Script/Engine.Material", "", "M_", "" },
		{ "/Script/Engine.Material", "", "PPM_", "" },
		{ "/Script/Engine.SoundCue", "", "A_", "_Cue" },
		{ "/Script/Engine.Blueprint", "/Script/Engine.ActorComponent", "BPC_", "" },
		{ "/Script/Engine.Texture2D", "", "", "_T" },
	});
	SetList(Naming, "legacyPrefixes", { "X_", "Y_" });
	SetRule(Naming, "Naming.Affix", L::Error);
	SetRule(Naming, "Naming.Casing", L::Off);

	FEntry Texture = Entry("Texture");
	SetParam(Texture, "maxSize", "3000");
	SetList(Texture, "suffixes", { "_D", "_N" });
	SetRule(Texture, "Texture.Suffix", L::Info); // a default-off rule switched on

	const std::string One = ToJsonText(EntryToNode(Naming));
	const std::string Two = ToJsonText(EntryToNode(Texture));
	const std::string Plain = ToJsonText(EntryToNode(Entry("Texture")));
	Expect(One.find("\"enabled\": false") != std::string::npos, "entry json: a disabled entry says enabled: false");
	Expect(Two.find("\"enabled\"") == std::string::npos, "entry json: an enabled entry does not write enabled");
	Expect(Plain.find("\"folders\"") == std::string::npos && Plain.find("\"types\"") == std::string::npos, "entry json: no selector is not written");
	Expect(One.find("\"types\": [\"/Script/Engine.Texture2D\"]") != std::string::npos && One.find("\"folders\": [\"/Game/UI\"]") != std::string::npos, "entry json: selectors");
	Expect(One.find("\"/Script/Engine.Material\": [\"M_\", \"PPM_\"]") != std::string::npos, "entry json: two prefixes of one class are a list");
	Expect(One.find("\"/Script/Engine.StaticMesh\": \"SM_\"") != std::string::npos, "entry json: a prefix alone is a text");
	Expect(One.find("\"suffix\": \"_Cue\"") != std::string::npos && One.find("\"parent\": \"/Script/Engine.ActorComponent\"") != std::string::npos, "entry json: suffix and parent make an object");
	Expect(One.find("\"Naming.Affix\": \"error\"") != std::string::npos && One.find("\"Naming.Casing\": \"off\"") != std::string::npos, "entry json: rule levels");
	Expect(Two.find("\"maxSize\": 3000") != std::string::npos, "entry json: a custom number is a number");
	Expect(Two.find("\"suffixes\": [\"_D\", \"_N\"]") != std::string::npos, "entry json: a custom list is an array");
	Expect(Two.find("\"Texture.Suffix\": \"info\"") != std::string::npos, "entry json: a default-off rule switched on is written with its level");
	Expect(Plain.find("\"maxSize\": 8192") != std::string::npos, "entry json: an option of a number parameter is a number");

	const FProfileRead Read = ReadText(ToJsonText(FJsonNode::Object({ { "version", FJsonNode::Number(1) }, { "entries", FJsonNode::Array({ EntryToNode(Naming), EntryToNode(Texture) }) } })));
	Expect(Read.Problems.empty(), "entry json: what it writes reads without problems (" + (Read.Problems.empty() ? std::string() : Read.Problems[0].MessageEn) + ")");
	Expect(Read.Profile.Entries.size() == 2 && ToJsonText(EntryToNode(Read.Profile.Entries[0])) == One && ToJsonText(EntryToNode(Read.Profile.Entries[1])) == Two,
		"entry json: written, read and written again is the same text");
}

static void ProfileCheckCases()
{
	using namespace AssetDoctor;
	const FProfileRead Bad = ReadText(R"({ "version": 1, "colour": "red", "entries": [ { "standard": "Texture", "params": { "maxSize": "huge" } } ] })");
	const FJsonNode Result = ParseJson(ToJsonText(ProfileCheckToNode("D:/Proj/Config/p.json", false, Bad.Problems, Bad.Profile.Entries.size())));
	Expect(TextOf(Member(&Result, "tool")) == "AssetDoctorOne" && NumberOf(Member(&Result, "schema")) == 1, "check: tool and schema");
	Expect(TextOf(Member(&Result, "file")) == "D:/Proj/Config/p.json", "check: names the file");
	Expect(!BoolOf(Member(&Result, "valid"), true) && !BoolOf(Member(&Result, "unreadable"), true), "check: a file with problems is not valid but readable");
	Expect(NumberOf(Member(&Result, "entries")) == 1, "check: counts the entries that apply");
	const FJsonNode* Problems = Member(&Result, "problems");
	Expect(CountOf(Problems) == 2, "check: both problems are listed");
	if (CountOf(Problems) == 2)
	{
		const FJsonNode* First = &Problems->Items[0];
		const FJsonNode* Second = &Problems->Items[1];
		const FJsonNode* Unknown = TextOf(Member(First, "path")) == "colour" ? First : Second;
		const FJsonNode* Invalid = Unknown == First ? Second : First;
		Expect(TextOf(Member(Unknown, "kind")) == "unknownField" && TextOf(Member(Unknown, "path")) == "colour" && HasBothLanguages(Member(Unknown, "message")), "check: an unknown field is reported with both languages");
		Expect(TextOf(Member(Invalid, "kind")) == "invalidValue" && TextOf(Member(Invalid, "path")) == "entries[0].params.maxSize"
			&& TextOf(Member(Member(Invalid, "message"), "en")).find("huge") != std::string::npos, "check: an invalid value is reported with its place and the value");
	}

	const FProfileRead Good = ReadText(R"({ "version": 1, "entries": [ { "standard": "Texture", "params": { "maxSize": 4096 } } ] })");
	const std::string GoodText = ToJsonText(ProfileCheckToNode("p.json", false, Good.Problems, Good.Profile.Entries.size()));
	const FJsonNode GoodResult = ParseJson(GoodText);
	Expect(BoolOf(Member(&GoodResult, "valid"), false) && CountOf(Member(&GoodResult, "problems")) == 0 && GoodText.find("\"problems\": []") != std::string::npos, "check: a clean file is valid with an empty problem list");

	const FProfileProblem NotJson{ EProfileProblem::InvalidValue, "", "Expected a value (line 3)", "Expected a value (line 3)" };
	const FJsonNode Broken = ParseJson(ToJsonText(ProfileCheckToNode("p.json", true, { NotJson }, 0)));
	Expect(!BoolOf(Member(&Broken, "valid"), true) && BoolOf(Member(&Broken, "unreadable"), false) && CountOf(Member(&Broken, "problems")) == 1, "check: a file that is not JSON is unreadable and not valid");
}

// ---- The agent skill: its examples are profile files the plugin reads without a complaint ----

static const char* SkillDir = "../AssetDoctorOne/Skills/asset-doctor/";

static std::string ReadWholeFile(const std::string& Path)
{
	std::ifstream In(Path, std::ios::binary);
	std::string Text((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Text.erase(std::remove(Text.begin(), Text.end(), '\r'), Text.end()); // a checkout with CRLF line ends
	return Text;
}

/** The text of every ```json fence in a Markdown file. */
static std::vector<std::string> JsonFences(const std::string& Markdown)
{
	std::vector<std::string> Out;
	const std::string Open = "```json\n";
	for (std::size_t At = Markdown.find(Open); At != std::string::npos; At = Markdown.find(Open, At))
	{
		const std::size_t Start = At + Open.size();
		const std::size_t End = Markdown.find("```", Start);
		if (End == std::string::npos)
		{
			break;
		}
		Out.push_back(Markdown.substr(Start, End - Start));
		At = End + 3;
	}
	return Out;
}

static void SkillCases()
{
	using namespace AssetDoctor;
	const std::vector<std::string> Documents = { "SKILL.md", "references/profile.md", "references/automation.md" };

	// A project that follows the closest scheme except for one asset type writes that difference as one entry limited to the type.
	{
		const FProfileRead Read = ReadText(R"({ "version": 1, "entries": [
			{ "standard": "Naming", "types": ["/Script/Engine.Material"], "params": { "scheme": { "/Script/Engine.Material": "MAT_" }, "legacyPrefixes": ["M_"] } } ] })");
		ExpectProblems(Read, {}, "skill: a difference written as an entry for one type");
		const FResolver Resolver(Read.Profile);
		const FStandardPlan Material = Resolver.Resolve("Naming", "/Game/Env", { "/Script/Engine.Material", "/Script/Engine.MaterialInterface", "/Script/CoreUObject.Object" });
		const FStandardPlan Mesh = Resolver.Resolve("Naming", "/Game/Env", { "/Script/Engine.StaticMesh", "/Script/CoreUObject.Object" });
		Expect(Material.IsCustom("scheme") && Material.NameTable().size() == 1 && Material.NameTable()[0].Prefix == "MAT_", "skill: materials follow the project's own prefix");
		Expect((Material.List("legacyPrefixes") == std::vector<std::string>{ "M_" }) && Mesh.List("legacyPrefixes") != Material.List("legacyPrefixes"), "skill: the old prefix is told to that entry only");
		Expect(!Mesh.IsCustom("scheme") && Mesh.Text("scheme") == "Epic", "skill: every other type keeps the scheme");
	}

	// The documents exist, and every profile in them is a valid one.
	std::size_t Examples = 0;
	for (const std::string& Document : Documents)
	{
		const std::string Text = ReadWholeFile(std::string(SkillDir) + Document);
		Expect(!Text.empty(), std::string("skill: ") + Document + " exists");
		for (const std::string& Fence : JsonFences(Text))
		{
			if (Fence.find("\"entries\"") == std::string::npos && Fence.find("\"version\"") == std::string::npos)
			{
				continue; // output of a tool, not a profile
			}
			++Examples;
			const FProfileRead Read = ReadText(Fence);
			ExpectProblems(Read, {}, "skill: example profile #" + std::to_string(Examples) + " in " + Document);
		}
	}
	Expect(Examples >= 2, "skill: the documents show at least two example profiles (found " + std::to_string(Examples) + ")");
}

// ---- Writing a profile file ----

static std::string WriteText(const AssetDoctor::FProfile& Profile)
{
	return AssetDoctor::ToProfileText(AssetDoctor::WriteProfile(Profile));
}

static AssetDoctor::FJsonNode ParseText(const std::string& Json)
{
	FMiniJson Reader{ Json };
	return Reader.Value();
}

static bool Contains(const std::string& Text, const std::string& Part) { return Text.find(Part) != std::string::npos; }

static std::string ListOf(const AssetDoctor::FJsonNode& Root, const std::string& Field)
{
	std::string Out;
	for (std::size_t Index = 0; Index < Root.Keys.size(); ++Index)
	{
		if (Root.Keys[Index] == Field)
		{
			for (const AssetDoctor::FJsonNode& Item : Root.Items[Index].Items)
			{
				Out += "[" + Item.Text + "]";
			}
			return Out;
		}
	}
	return "<absent>";
}

static void ProfileWriteCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;
	const std::vector<std::string> Tex = { "/Script/Engine.Texture2D", "/Script/Engine.Texture", "/Script/CoreUObject.Object" };

	// The default profile: every standard has its entry, the text reads back without a problem and writes the same again.
	{
		const std::string Text = WriteText(DefaultProfile());
		const FProfileRead Read = ReadText(Text);
		ExpectProblems(Read, {}, "write: the default profile reads back clean");
		Expect(Read.Profile.Entries.size() == GetStandards().size(), "write: one entry per standard");
		for (const FStandard& Standard : GetStandards())
		{
			Expect(Contains(Text, std::string("\"standard\": \"") + Standard.Id + "\""), std::string("write: the default profile names the standard ") + Standard.Id);
		}
		Expect(WriteText(Read.Profile) == Text, "write: writing what was read gives the same text");
		Expect(Text.back() == '\n' && Contains(Text, "\"version\": 1"), "write: version and a final newline");
		Expect(Contains(Text, "\"excludedFolders\": [\n    \"/Game/Developers\",\n    \"/Game/L10N\"\n  ]"), "write: the built-in excluded folders are written out, one per line");
		Expect(Contains(Text, "\"ignoredAssets\": []") && Contains(Text, "\"ignoredIssues\": []"), "write: empty lists are written");
		Expect(!Contains(Text, "\"rules\""), "write: a rule at its default level is not written (reading drops it, so rewriting must not add it back)");
		const FResolver Resolver(Read.Profile);
		ExpectLevel(Resolver.Resolve("Texture", "/Game", Tex), "Texture.Suffix", L::Off, "write: the default-off rule is still off");
		ExpectLevel(Resolver.Resolve("Texture", "/Game", Tex), "Texture.TooBig", L::Warning, "write: default level");
		Expect(Resolver.Resolve("Texture", "/Game", Tex).Number("maxSize") == 8192, "write: default number parameter is a number");
	}

	// The exact shape of an entry: numbers are numbers, only what differs from the plain entry is written.
	{
		FProfile Profile;
		Profile.ExcludedFolders = {};
		FEntry Entry;
		Entry.Standard = "Texture";
		Entry.Folders = { "/Game/UI" };
		Entry.AssetClasses = { "/Script/Engine.Texture2D" };
		Entry.bEnabled = false;
		SetParam(Entry, "maxSize", "4096");
		SetRule(Entry, "Texture.PowerOfTwo", L::Off);
		SetRule(Entry, "Texture.TooBig", L::Error);
		Profile.Entries.push_back(Entry);
		FEntry Usage;
		Usage.Standard = "Usage";
		Profile.Entries.push_back(Usage);
		const std::string Want =
			"{\n"
			"  \"version\": 1,\n"
			"  \"entries\": [\n"
			"    {\n"
			"      \"standard\": \"Texture\",\n"
			"      \"folders\": [\n"
			"        \"/Game/UI\"\n"
			"      ],\n"
			"      \"types\": [\n"
			"        \"/Script/Engine.Texture2D\"\n"
			"      ],\n"
			"      \"enabled\": false,\n"
			"      \"params\": {\n"
			"        \"maxSize\": 4096\n"
			"      },\n"
			"      \"rules\": {\n"
			"        \"Texture.PowerOfTwo\": \"off\",\n"
			"        \"Texture.TooBig\": \"error\"\n"
			"      }\n"
			"    },\n"
			"    {\n"
			"      \"standard\": \"Usage\"\n"
			"    }\n"
			"  ],\n"
			"  \"excludedFolders\": [],\n"
			"  \"ignoredAssets\": [],\n"
			"  \"ignoredIssues\": []\n"
			"}\n";
		const std::string Got = WriteText(Profile);
		Expect(Got == Want, "write: exact text of a small profile, got:\n" + Got);
	}

	// Everything a profile can hold survives write and read.
	{
		FProfile Profile = DefaultProfile();
		Profile.ExcludedFolders = { "/Game/ThirdParty" };
		Profile.IgnoredAssets = { "/Game/Env/Rock", "/Game/\xE6\x9D\x90\xE8\xB4\xA8/M_Stone" };
		Profile.IgnoredIssues = { "Naming.Affix|/Game/Env/rock" };

		FEntry Naming;
		Naming.Standard = "Naming";
		Naming.Folders = { "/Game/Custom", "/Game/Other/" };
		SetNameTable(Naming, { { "/Script/Engine.StaticMesh", "", "Mesh_", "" }, { "/Script/Engine.StaticMesh", "", "SMX_", "" },
			{ "/Script/Engine.Blueprint", "/Script/Engine.Actor", "BPA_", "_X" }, { "/Script/Engine.SoundCue", "", "", "_Cue" } });
		SetList(Naming, "legacyPrefixes", { "Old_", "Tmp_" });
		SetRule(Naming, "Naming.Casing", L::Off);
		Profile.Entries.push_back(Naming);

		FEntry Texture;
		Texture.Standard = "Texture";
		Texture.AssetClasses = { "/Script/Engine.Texture2D" };
		SetParam(Texture, "maxSize", "5000");
		SetRule(Texture, "Texture.Suffix", L::Info);
		SetRule(Texture, "Texture.TooBig", L::Error);
		Profile.Entries.push_back(Texture);

		FEntry Sound;
		Sound.Standard = "Sound";
		SetList(Sound, "sampleRates", { "32000", "48000" });
		Profile.Entries.push_back(Sound);

		const std::string Text = WriteText(Profile);
		const FProfileRead Read = ReadText(Text);
		ExpectProblems(Read, {}, "write: a full profile reads back clean");
		Expect(WriteText(Read.Profile) == Text, "write: a full profile writes the same text after a round trip");
		Expect(Read.Profile.Entries.size() == Profile.Entries.size(), "write: all entries survive");
		const FResolver Resolver(Read.Profile);
		const FStandardPlan Custom = Resolver.Resolve("Naming", "/Game/Custom/X", {});
		Expect(Custom.IsCustom("scheme") && Custom.NameTable().size() == 4, "write: the custom naming table survives (4 rows)");
		Expect(Custom.NameTable().size() == 4 && Custom.NameTable()[1].Prefix == "SMX_" && Custom.NameTable()[2].ParentClass == "/Script/Engine.Actor" && Custom.NameTable()[2].Suffix == "_X"
			&& Custom.NameTable()[3].Prefix.empty() && Custom.NameTable()[3].Suffix == "_Cue", "write: rows keep their order, parent and suffix");
		Expect(Custom.List("legacyPrefixes") == std::vector<std::string>({ "Old_", "Tmp_" }), "write: a custom text list survives");
		ExpectLevel(Custom, "Naming.Casing", L::Off, "write: a rule override survives");
		Expect(Resolver.Resolve("Naming", "/Game/Other/Y", {}).IsCustom("scheme"), "write: a folder with a trailing slash still selects");
		const FStandardPlan Tex2D = Resolver.Resolve("Texture", "/Game/Env", Tex);
		Expect(Tex2D.Number("maxSize") == 5000, "write: a custom number survives");
		ExpectLevel(Tex2D, "Texture.Suffix", L::Info, "write: a default-off rule switched on survives");
		ExpectLevel(Tex2D, "Texture.TooBig", L::Error, "write: a severity override survives");
		Expect(Resolver.Resolve("Sound", "/Game", {}).List("sampleRates") == std::vector<std::string>({ "32000", "48000" }), "write: custom sample rates survive");
		Expect(!Contains(Text, "\"32000\"") && Contains(Text, "32000,"), "write: whole numbers in a list are written as numbers");
		Expect(Resolver.IsExcluded("/Game/ThirdParty/A") && !Resolver.IsExcluded("/Game/Developers"), "write: excluded folders survive");
		Expect(Resolver.IsAssetIgnored("/Game/Env/Rock") && Resolver.IsAssetIgnored("/Game/\xE6\x9D\x90\xE8\xB4\xA8/M_Stone"), "write: ignored assets survive, UTF-8 included");
		Expect(Contains(Text, "\xE6\x9D\x90\xE8\xB4\xA8"), "write: UTF-8 text is written as it is, not escaped");
		Expect(Resolver.IsIssueIgnored("Naming.Affix", "/Game/Env/rock"), "write: ignored issues survive");
	}

	// Option values stay text, and escapes are valid JSON.
	{
		FProfile Profile;
		FEntry Entry;
		Entry.Standard = "Naming";
		SetParam(Entry, "scheme", "Epic");
		Profile.Entries.push_back(Entry);
		Profile.IgnoredAssets = { "/Game/Quo\"te\\Back\tTab" };
		const std::string Text = WriteText(Profile);
		Expect(Contains(Text, "\"scheme\": \"Epic\""), "write: an option value is a text");
		Expect(Contains(Text, "Quo\\\"te\\\\Back\\tTab"), "write: quotes, backslashes and tabs are escaped");
		const FProfileRead Read = ReadText(Text);
		Expect(Read.Profile.IgnoredAssets.size() == 1 && Read.Profile.IgnoredAssets[0] == Profile.IgnoredAssets[0], "write: escapes read back to the original text");
	}

	// Editing a file that is already there keeps what the plugin does not know, and where it stood.
	{
		FJsonNode Root = ParseText(R"({ "version": 1, "colour": "red",
			"entries": [ { "standard": "Naming", "flavour": 3 } ],
			"ignoredIssues": ["Naming.Affix|/Game/A"] })");
		Expect(AddIgnoredIssue(Root, "Naming.Casing|/Game/B"), "edit: adding an ignored issue works");
		Expect(AddIgnoredIssue(Root, "naming.affix|/game/a"), "edit: adding one that is there (any case) works and changes nothing");
		Expect(ListOf(Root, "ignoredIssues") == "[Naming.Affix|/Game/A][Naming.Casing|/Game/B]", "edit: the issue is appended once, got " + ListOf(Root, "ignoredIssues"));
		Expect(AddIgnoredAsset(Root, "/Game/Env/Rock"), "edit: adding an ignored asset to a file that has none works");
		Expect(ListOf(Root, "ignoredAssets") == "[/Game/Env/Rock]", "edit: the missing list is created");
		const std::string Text = ToProfileText(Root);
		Expect(Contains(Text, "\"colour\": \"red\"") && Contains(Text, "\"flavour\": 3"), "edit: unknown fields are kept");
		Expect(Text.find("\"version\"") < Text.find("\"colour\"") && Text.find("\"colour\"") < Text.find("\"entries\""), "edit: members keep their order");
		const FProfileRead Read = ReadText(Text);
		Expect(Read.Profile.IgnoredAssets.size() == 1 && Read.Profile.IgnoredIssues.size() == 2, "edit: the edited file reads back");
	}

	// Adding to excludedFolders when the file does not list them: the built-in ones must not vanish.
	{
		FJsonNode Root = ParseText(R"({ "version": 1 })");
		Expect(AddExcludedFolder(Root, "/Game/Mine"), "edit: exclude a folder in a file without excludedFolders");
		Expect(ListOf(Root, "excludedFolders") == "[/Game/Developers][/Game/L10N][/Game/Mine]", "edit: the built-in excluded folders stay, got " + ListOf(Root, "excludedFolders"));
		Expect(AddExcludedFolder(Root, "/game/mine/"), "edit: the same folder again, other case and a slash");
		Expect(ListOf(Root, "excludedFolders") == "[/Game/Developers][/Game/L10N][/Game/Mine]", "edit: no duplicate folder, got " + ListOf(Root, "excludedFolders"));

		FJsonNode None = ParseText(R"({ "version": 1, "excludedFolders": [] })");
		AddExcludedFolder(None, "/Game/Mine");
		Expect(ListOf(None, "excludedFolders") == "[/Game/Mine]", "edit: an explicit empty list stays what the user made it, got " + ListOf(None, "excludedFolders"));
	}

	// A file that cannot be edited safely is left alone.
	{
		FJsonNode Odd = ParseText(R"({ "version": 1, "ignoredIssues": "Naming.Affix|/Game/A" })");
		const std::string Before = ToProfileText(Odd);
		Expect(!AddIgnoredIssue(Odd, "Naming.Casing|/Game/B"), "edit: a field that is not a list is not touched");
		Expect(ToProfileText(Odd) == Before, "edit: the file is unchanged after a refused edit");
		FJsonNode NotObject = ParseText("[1, 2]");
		Expect(!AddIgnoredAsset(NotObject, "/Game/A"), "edit: a root that is not an object is refused");
	}
}

// ---- Old project settings ini: what it holds becomes a profile (migration) ----

// A DefaultAssetDoctorOne.ini the way the editor writes it (taken from a real save): every property, arrays as "+Key=" lines,
// strings unquoted, structs with quoted strings, a null class as "None". An empty array is not written at all.
static std::string UeWrittenIni(const std::vector<std::string>& Overrides = {}, bool bEpicAllarNameRows = true)
{
	std::string Text = "[/Script/AssetDoctorOne.AssetDoctorOneSettings]\n";
	if (bEpicAllarNameRows)
	{
		for (const AssetDoctor::FNameRow& Row : AssetDoctor::EpicAllarNameRows())
		{
			Text += "+NamingRules=(AssetClass=\"" + Row.AssetClass + "\",ParentClass=" + (Row.ParentClass.empty() ? std::string("None") : "\"" + Row.ParentClass + "\"")
				+ ",Prefix=\"" + Row.Prefix + "\",Suffix=\"" + Row.Suffix + "\")\n";
		}
	}
	const std::vector<std::string> Lines = {
		"+LegacyPrefixes=S_", "+LegacyPrefixes=SKM_", "+LegacyPrefixes=BPI_", "+LegacyPrefixes=TBP_", "+LegacyPrefixes=NS_", "+LegacyPrefixes=NE_",
		"+LegacyPrefixes=SW_", "+LegacyPrefixes=TEX_", "+LegacyPrefixes=MAT_",
		"bEnforcePascalCase=True", "bCleanSeparators=True", "bCheckAssetNameCharacters=True", "bFixRedirectorsAfterRename=True",
		"bCheckFolderCharacters=True", "bCheckFolderPascalCase=True", "+DisallowedFolderNames=Assets", "+DisallowedFolderNames=Asset",
		"MaxPathLength=140", "bNoTopLevelAssets=True", "MapsFolderName=Maps", "bCheckTexturePowerOfTwo=True", "MaxTextureSize=8192",
		"+NormalMapSuffixes=_N", "+NormalMapSuffixes=_Normal",
		"+LinearTextureSuffixes=_ORM", "+LinearTextureSuffixes=_ARM", "+LinearTextureSuffixes=_MRA", "+LinearTextureSuffixes=_RMA", "+LinearTextureSuffixes=_R",
		"+LinearTextureSuffixes=_AO", "+LinearTextureSuffixes=_Mask", "+LinearTextureSuffixes=_Roughness", "+LinearTextureSuffixes=_Metallic", "+LinearTextureSuffixes=_Height",
		"MaxTrianglesWithoutLODs=50000", "bCheckEmptyFolders=True", "bCheckUnreferenced=False", "bCheckBrokenReferences=True",
		"bCheckBlueprintCompile=True", "bCheckBlueprintLooseNodes=True", "MaxFunctionNodes=50", "bCheckFunctionDescriptions=True", "bCheckVariableTooltips=True",
		"bCheckLightmapUVs=True", "+AllowedSampleRates=22050", "+AllowedSampleRates=44100", "+AllowedSampleRates=48000", "bNotifyOnNewAssets=True",
		"+ExcludedFolders=(Path=\"/Game/Developers\")", "+ExcludedFolders=(Path=\"/Game/L10N\")",
	};
	// An override replaces every line of the same key (its "+" lines too), so a test names only what differs.
	auto KeyOf = [](const std::string& Line)
	{
		const std::size_t Start = (Line[0] == '+' || Line[0] == '-' || Line[0] == '.' || Line[0] == '!') ? 1 : 0;
		return Line.substr(Start, Line.find('=') - Start);
	};
	std::set<std::string> Replaced;
	for (const std::string& Override : Overrides)
	{
		Replaced.insert(KeyOf(Override));
	}
	for (const std::string& Line : Lines)
	{
		if (Replaced.count(KeyOf(Line)) == 0)
		{
			Text += Line + "\n";
		}
	}
	for (const std::string& Override : Overrides)
	{
		Text += Override + "\n";
	}
	return Text;
}

static AssetDoctor::FStandardPlan PlanOfEntry(const AssetDoctor::FEntry& Entry);

static std::string Resolver_Maps(const AssetDoctor::FProfile& Profile)
{
	return AssetDoctor::FResolver(Profile).Resolve("Location", "/Game/A", {}).Text("mapsFolder");
}

static void LegacyIniCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;

	// The built-in naming table, as a table.
	{
		const std::vector<FNameRow>& Rows = EpicAllarNameRows();
		Expect(Rows.size() > 80, "name table: the built-in table is there (" + std::to_string(Rows.size()) + " rows)");
		std::set<std::string> Seen;
		bool bAllHaveAffix = true;
		bool bDuplicate = false;
		for (const FNameRow& Row : Rows)
		{
			bAllHaveAffix = bAllHaveAffix && (!Row.Prefix.empty() || !Row.Suffix.empty()) && Row.AssetClass.rfind("/Script/", 0) == 0;
			bDuplicate = !Seen.insert(Row.AssetClass + "|" + Row.ParentClass + "|" + Row.Prefix + "|" + Row.Suffix).second || bDuplicate;
		}
		Expect(bAllHaveAffix, "name table: every row names a class and has a prefix or a suffix");
		Expect(!bDuplicate, "name table: no row twice");
	}

	// An untouched file: nothing to migrate, personal preferences at their defaults.
	{
		const FMigration Migration = MigrateLegacyIni(UeWrittenIni());
		Expect(Migration.bFound, "ini: the section is found");
		Expect(!Migration.bDiffers, "ini: values equal to the defaults make no profile worth writing");
		Expect(Migration.bNotifyOnNewAssets && Migration.bFixRedirectorsAfterRename, "ini: personal preferences stay on");
		const FResolver Resolver(Migration.Profile);
		Expect(!Resolver.Resolve("Naming", "/Game/A", {}).IsCustom("scheme"), "ini: the written default table is not a custom table");
	}

	// A file with changes, written the way the editor does.
	{
		const FMigration Migration = MigrateLegacyIni(UeWrittenIni({
			"MaxPathLength=99", "MapsFolderName=Levels", "+AllowedTextureSuffixes=_D", "+AllowedTextureSuffixes=_N", "+AllowedSampleRates=44100",
			"bCheckUnreferenced=True", "bFixRedirectorsAfterRename=False", "bNotifyOnNewAssets=False", "MaxTextureSize=0", "bCheckFolderPascalCase=False",
			"+ExcludedFolders=(Path=\"/Game/Foo\")", "+ExcludedFolders=(Path=\"/Game/L10N\")", "+IgnoredIssues=Naming.Affix|/Game/A", "+IgnoredAssets=/Game/B",
			"+DisallowedFolderNames=Stuff", "+DisallowedFolderNames=Assets" }));
		Expect(Migration.bFound && Migration.bDiffers, "ini: changes are found");
		Expect(!Migration.bFixRedirectorsAfterRename && !Migration.bNotifyOnNewAssets, "ini: the two personal preferences are read, they are not part of the profile");
		const FResolver Resolver(Migration.Profile);
		const FStandardPlan Location = Resolver.Resolve("Location", "/Game/A", {});
		Expect(Location.Number("maxPathLength") == 99 && Location.IsCustom("maxPathLength"), "ini: path length 99 is a custom value");
		Expect(Location.Text("mapsFolder") == "Levels", "ini: maps folder name");
		const FStandardPlan Texture = Resolver.Resolve("Texture", "/Game/A", {});
		ExpectLevel(Texture, "Texture.TooBig", L::Off, "ini: texture size 0 is off");
		ExpectLevel(Texture, "Texture.Suffix", L::Warning, "ini: a suffix list switches the default-off rule on at its own level");
		Expect(Texture.List("suffixes") == std::vector<std::string>({ "_D", "_N" }), "ini: texture suffixes");
		ExpectLevel(Resolver.Resolve("Usage", "/Game/A", {}), "Usage.Unreferenced", L::Info, "ini: unreferenced check on");
		ExpectLevel(Resolver.Resolve("Folder", "/Game/A", {}), "Folder.Casing", L::Off, "ini: folder casing off");
		Expect(Resolver.Resolve("Folder", "/Game/A", {}).List("disallowedNames") == std::vector<std::string>({ "Stuff", "Assets" }), "ini: disallowed folder names keep their order");
		Expect(Resolver.Resolve("Sound", "/Game/A", {}).List("sampleRates") == std::vector<std::string>({ "44100" }), "ini: sample rates");
		Expect(Resolver.IsExcluded("/Game/Foo/X") && Resolver.IsExcluded("/Game/L10N/zh") && !Resolver.IsExcluded("/Game/Developers/X"), "ini: excluded folders are the ones in the file");
		Expect(Resolver.IsIssueIgnored("Naming.Affix", "/Game/A") && Resolver.IsAssetIgnored("/Game/B"), "ini: ignored issues and assets");
	}

	// The profile the ini stands for is the one the old values stand for: same thing as filling the old struct by hand.
	{
		FLegacySettings S;
		S.MaxPathLength = 99;
		S.MapsFolderName = "Levels";
		S.AllowedTextureSuffixes = { "_D", "_N" };
		S.bCheckUnreferenced = true;
		S.MaxTextureSize = 0;
		S.bCheckFolderPascalCase = false;
		S.ExcludedFolders = { "/Game/Foo" };
		const FMigration Migration = MigrateLegacyIni(UeWrittenIni({ "MaxPathLength=99", "MapsFolderName=Levels", "+AllowedTextureSuffixes=_D", "+AllowedTextureSuffixes=_N",
			"bCheckUnreferenced=True", "MaxTextureSize=0", "bCheckFolderPascalCase=False", "+ExcludedFolders=(Path=\"/Game/Foo\")" }));
		Expect(ToProfileText(WriteProfile(Migration.Profile)) == ToProfileText(WriteProfile(ProfileFromLegacySettings(S))), "ini: the same profile as the old struct would give");
	}

	// Not there, or not ours.
	{
		Expect(!MigrateLegacyIni("").bFound, "ini: an empty file has no section");
		Expect(!MigrateLegacyIni("[/Script/Engine.Engine]\nMaxPathLength=5\n").bFound, "ini: another section is not ours");
		const FMigration Other = MigrateLegacyIni("[/Script/Other.Thing]\nMaxPathLength=5\n[/Script/AssetDoctorOne.AssetDoctorOneSettings]\nMapsFolderName=Levels\n");
		Expect(Other.bFound && Other.bDiffers, "ini: the section is found after another one");
		Expect(Resolver_Maps(Other.Profile) == "Levels", "ini: and only its own lines count, got " + Resolver_Maps(Other.Profile));
		const FMigration OnlySection = MigrateLegacyIni("[/Script/AssetDoctorOne.AssetDoctorOneSettings]\n");
		Expect(OnlySection.bFound && !OnlySection.bDiffers, "ini: a section with nothing in it changes nothing");
	}

	// A key that is missing keeps the default, whatever it is (the editor does not write empty arrays, and reads them back as the default).
	{
		const FMigration Migration = MigrateLegacyIni("[/Script/AssetDoctorOne.AssetDoctorOneSettings]\nMaxPathLength=99\n");
		const FResolver Resolver(Migration.Profile);
		Expect(Resolver.Resolve("Texture", "/Game/A", {}).List("normalSuffixes") == std::vector<std::string>({ "_N", "_Normal" }), "ini: a missing list is the default");
		Expect(Resolver.IsExcluded("/Game/Developers/X"), "ini: missing excluded folders are the default ones");
		Expect(Resolver.Resolve("Texture", "/Game/A", {}).Number("maxSize") == 8192, "ini: a missing number is the default");
	}

	// Array operators, comments, line ends, a byte order mark.
	{
		const std::string Text = "\xEF\xBB\xBF; a comment\r\n[/Script/AssetDoctorOne.AssetDoctorOneSettings]\r\n"
			"!DisallowedFolderNames=ClearArray\r\n+DisallowedFolderNames=Misc\r\n+DisallowedFolderNames=Misc\r\n.DisallowedFolderNames=Stuff\r\n.DisallowedFolderNames=Stuff\r\n-DisallowedFolderNames=Misc\r\n"
			"MaxPathLength=100\r\nMaxPathLength=180\r\n\r\n";
		const FResolver Resolver(MigrateLegacyIni(Text).Profile);
		const FStandardPlan Folder = Resolver.Resolve("Folder", "/Game/A", {});
		Expect(Folder.List("disallowedNames") == std::vector<std::string>({ "Stuff", "Stuff" }), "ini: clear, add unique, add, remove");
		Expect(Resolver.Resolve("Location", "/Game/A", {}).Number("maxPathLength") == 180, "ini: the last value of a scalar wins");
	}

	// Values that are not what they should be read as not written.
	{
		const FMigration Migration = MigrateLegacyIni("[/Script/AssetDoctorOne.AssetDoctorOneSettings]\nMaxPathLength=long\nbCheckFolderCharacters=maybe\n+AllowedSampleRates=high\n+AllowedSampleRates=44100\nbCheckEmptyFolders=false\n");
		const FResolver Resolver(Migration.Profile);
		Expect(Resolver.Resolve("Location", "/Game/A", {}).Number("maxPathLength") == 140, "ini: a number that is not one is the default");
		ExpectLevel(Resolver.Resolve("Folder", "/Game/A", {}), "Folder.Characters", L::Error, "ini: a switch that is neither true nor false is the default");
		ExpectLevel(Resolver.Resolve("Folder", "/Game/A", {}), "Folder.Empty", L::Off, "ini: lower-case false is false");
		Expect(Resolver.Resolve("Sound", "/Game/A", {}).List("sampleRates") == std::vector<std::string>({ "44100" }), "ini: a sample rate that is not a number is left out");
	}

	// A table of the project's own.
	{
		const FMigration Migration = MigrateLegacyIni(UeWrittenIni({
			"+NamingRules=(AssetClass=\"/Script/Engine.StaticMesh\",ParentClass=None,Prefix=\"Mesh_\",Suffix=\"\")",
			"+NamingRules=(AssetClass=/Script/Engine.Blueprint,ParentClass=\"/Script/Engine.Actor\",Prefix=\"BP_\",Suffix=\"_Act\")",
			"+NamingRules=(AssetClass=\"/Script/Engine.SoundCue\",Prefix=\"A_\",Suffix=\"_Cue\")",
			"+NamingRules=(AssetClass=None,Prefix=\"X_\")" }, false));
		Expect(Migration.bDiffers, "ini: an own table is a difference");
		const FResolver Resolver(Migration.Profile); // the plan points into the resolver, so it must outlive the plan
		const FStandardPlan Naming = Resolver.Resolve("Naming", "/Game/A", {});
		Expect(Naming.IsCustom("scheme"), "ini: an own table makes the scheme custom");
		const std::vector<FNameRow>& Rows = Naming.NameTable();
		Expect(Rows.size() == 3, "ini: a row without a class is left out, got " + std::to_string(Rows.size()));
		if (Rows.size() == 3)
		{
			Expect(Rows[0].AssetClass == "/Script/Engine.StaticMesh" && Rows[0].ParentClass.empty() && Rows[0].Prefix == "Mesh_" && Rows[0].Suffix.empty(), "ini: row 1");
			Expect(Rows[1].AssetClass == "/Script/Engine.Blueprint" && Rows[1].ParentClass == "/Script/Engine.Actor" && Rows[1].Prefix == "BP_" && Rows[1].Suffix == "_Act", "ini: row 2 (unquoted class), got " + Rows[1].AssetClass + "|" + Rows[1].ParentClass + "|" + Rows[1].Prefix + "|" + Rows[1].Suffix);
			Expect(Rows[2].AssetClass == "/Script/Engine.SoundCue" && Rows[2].ParentClass.empty() && Rows[2].Suffix == "_Cue", "ini: row 3 (a field that is not written is empty)");
		}
	}

	// The default table, with the UserDefinedStruct class under the other engine path, is still the default table.
	{
		std::string Text = UeWrittenIni();
		const std::string Engine = "/Script/Engine.UserDefinedStruct";
		const std::string Core = "/Script/CoreUObject.UserDefinedStruct";
		for (std::size_t At = Text.find(Core); At != std::string::npos; At = Text.find(Core, At + Engine.size()))
		{
			Text.replace(At, Core.size(), Engine);
		}
		Expect(Text.find(Core) == std::string::npos && Text.find(Engine) != std::string::npos, "ini: test file uses the engine path");
		Expect(!MigrateLegacyIni(Text).bDiffers, "ini: UserDefinedStruct under Engine or CoreUObject is the same row");
	}

	// A prefix with a quote or a comma in it.
	{
		const FMigration Migration = MigrateLegacyIni(UeWrittenIni({ "+NamingRules=(AssetClass=\"/Script/Engine.StaticMesh\",ParentClass=None,Prefix=\"SM,\\\"_\",Suffix=\"\")" }, false));
		const FResolver Resolver(Migration.Profile);
		const FStandardPlan Naming = Resolver.Resolve("Naming", "/Game/A", {});
		const std::vector<FNameRow>& Rows = Naming.NameTable();
		Expect(Rows.size() == 1 && Rows[0].Prefix == "SM,\"_", "ini: a quoted value may hold a comma and an escaped quote");
	}

	// The naming scheme decides the table: "Epic" is Epic's own list (Recommended Asset Naming Conventions, UE 5.9 docs), nothing more.
	{
		auto PrefixesOf = [](const std::vector<FNameRow>& Rows, const std::string& Class, const std::string& Parent = "")
		{
			std::string Out;
			for (const FNameRow& Row : Rows)
			{
				if (Row.AssetClass == Class && Row.ParentClass == Parent)
				{
					Out += "[" + Row.Prefix + "]";
				}
			}
			return Out;
		};
		auto EntryWithScheme = [](const char* Scheme)
		{
			FEntry Entry = DefaultEntry(*FindStandard("Naming"));
			if (Scheme)
			{
				SetParam(Entry, "scheme", Scheme);
			}
			return Entry;
		};
		const FEntry EpicEntry = EntryWithScheme("Epic");
		const FEntry DefaultNaming = EntryWithScheme(nullptr);
		const FEntry AllarEntry = EntryWithScheme("EpicAllar");
		const std::vector<FNameRow> Epic = NameRowsOf(PlanOfEntry(EpicEntry));
		const std::vector<FNameRow> Default = NameRowsOf(PlanOfEntry(DefaultNaming));
		const std::vector<FNameRow> Allar = NameRowsOf(PlanOfEntry(AllarEntry));
		Expect(Default.size() == Epic.size() && PrefixesOf(Default, "/Script/Engine.MaterialFunction").empty(), "scheme: the default is Epic's own table, nothing added");
		Expect(PrefixesOf(Allar, "/Script/Engine.MaterialFunction") == "[MF_]" && PrefixesOf(Allar, "/Script/Engine.SoundWave") == "[A_]", "scheme: the opt-in table has the Allar rows");
		Expect(PrefixesOf(Epic, "/Script/Engine.MaterialFunction").empty() && PrefixesOf(Epic, "/Script/Engine.SoundWave").empty()
			&& PrefixesOf(Epic, "/Script/Engine.Blueprint", "/Script/Engine.BlueprintFunctionLibrary").empty() && PrefixesOf(Epic, "/Script/Engine.ParticleSystem").empty(),
			"scheme: Epic has no rows Epic does not list (material function, sound, function library, Cascade)");
		Expect(PrefixesOf(Epic, "/Script/Engine.StaticMesh") == "[SM_]" && PrefixesOf(Epic, "/Script/Engine.SkeletalMesh") == "[SK_]" && PrefixesOf(Epic, "/Script/Engine.Material") == "[M_][PPM_]"
			&& PrefixesOf(Epic, "/Script/Engine.MaterialInstanceConstant") == "[MI_]" && PrefixesOf(Epic, "/Script/Engine.TextureCube") == "[HDR_]"
			&& PrefixesOf(Epic, "/Script/Engine.Texture2D") == "[T_]" && PrefixesOf(Epic, "/Script/PhysicsCore.PhysicalMaterial") == "[PM_]",
			"scheme: Epic's general prefixes");
		Expect(PrefixesOf(Epic, "/Script/Engine.Blueprint") == "[BP_]" && PrefixesOf(Epic, "/Script/Engine.Blueprint", "/Script/Engine.ActorComponent") == "[AC_]"
			&& PrefixesOf(Epic, "/Script/Engine.Blueprint", "/Script/CoreUObject.Interface") == "[BI_]" && PrefixesOf(Epic, "/Script/Engine.CurveTable") == "[CT_]"
			&& PrefixesOf(Epic, "/Script/Engine.UserDefinedEnum") == "[E_]" && PrefixesOf(Epic, "/Script/Engine.UserDefinedStruct") == "[F_]",
			"scheme: Epic's Blueprint prefixes");
		Expect(PrefixesOf(Epic, "/Script/Niagara.NiagaraSystem") == "[FXS_]" && PrefixesOf(Epic, "/Script/ControlRigDeveloper.ControlRigBlueprint") == "[Rig_]"
			&& PrefixesOf(Epic, "/Script/Engine.AnimSequence") == "[AS_]" && PrefixesOf(Epic, "/Script/LevelSequence.LevelSequence") == "[LS_][EDIT_]"
			&& PrefixesOf(Epic, "/Script/MediaFrameworkUtilities.MediaProfile") == "[MPR_]" && PrefixesOf(Epic, "/Script/RemoteControl.RemoteControlPreset") == "[RCP_]"
			&& PrefixesOf(Epic, "/Script/DisplayCluster.DisplayClusterBlueprint") == "[NDC_]",
			"scheme: Epic's effects, animation, media, ICVFX and other prefixes");
		Expect(SchemeNameRows("Epic").size() == Epic.size() && SchemeNameRows("EpicAllar").size() == Allar.size() && SchemeNameRows("something else").size() == Epic.size(),
			"scheme: a scheme name gives its table, an unknown one the default");

		FEntry Custom = DefaultEntry(*FindStandard("Naming"));
		SetNameTable(Custom, { { "/Script/Engine.StaticMesh", "", "Mesh_", "" } });
		Expect(NameRowsOf(PlanOfEntry(Custom)).size() == 1 && NameRowsOf(PlanOfEntry(Custom))[0].Prefix == "Mesh_", "scheme: custom is the project's own table");
	}

	// Once migrated, the old file says so, for the whole team: it is never read or migrated again, even without a profile file.
	{
		const std::string Old = UeWrittenIni({ "MaxPathLength=30" });
		const FMigration Before = MigrateLegacyIni(Old);
		Expect(Before.bFound && Before.bDiffers && !Before.bAlreadyMigrated, "ini marker: an old file that was never migrated is not marked");
		const std::string Marked = MarkLegacyIniMigrated(Old);
		const FMigration After = MigrateLegacyIni(Marked);
		Expect(After.bAlreadyMigrated, "ini marker: a marked file says it was migrated");
		Expect(Contains(Marked, "MaxPathLength=30") && Contains(Marked, "[/Script/AssetDoctorOne.AssetDoctorOneSettings]"), "ini marker: the settings stay in the file");
		Expect(Marked.size() > Old.size() && Marked.compare(Marked.size() - Old.size() + Old.find('\n') + 1, std::string::npos, Old, Old.find('\n') + 1, std::string::npos) == 0,
			"ini marker: the lines after the section header are unchanged:\n" + Marked);
		Expect(MarkLegacyIniMigrated(Marked) == Marked, "ini marker: marking twice changes nothing");

		const std::string Crlf = "[/Script/AssetDoctorOne.AssetDoctorOneSettings]\r\nMaxPathLength=30\r\n";
		const std::string MarkedCrlf = MarkLegacyIniMigrated(Crlf);
		Expect(MigrateLegacyIni(MarkedCrlf).bAlreadyMigrated && MarkedCrlf.find("\r\n") != std::string::npos && MarkedCrlf.find("\n") == MarkedCrlf.find("\r\n") + 1,
			"ini marker: a file with CRLF line ends keeps them");
		Expect(MigrateLegacyIni("[/script/assetdoctorone.assetdoctoronesettings]\nmigratedtoprofile=true\n").bAlreadyMigrated, "ini marker: letter case does not matter");
		Expect(!MigrateLegacyIni("[/Script/AssetDoctorOne.AssetDoctorOneSettings]\nMigratedToProfile=False\nMaxPathLength=30\n").bAlreadyMigrated, "ini marker: False is not migrated");
		Expect(!MigrateLegacyIni("[/Script/Other.Thing]\nMigratedToProfile=True\n[/Script/AssetDoctorOne.AssetDoctorOneSettings]\nMaxPathLength=30\n").bAlreadyMigrated,
			"ini marker: the key counts only in our section");
		Expect(MigrateLegacyIni(MarkLegacyIniMigrated("")).bAlreadyMigrated, "ini marker: a file without the section gets one with the marker");
	}
}

// ---- Editing a profile from the rules page ----

/** The entry as the rules page sees it after it was saved and read back. */
static AssetDoctor::FEntry RoundTrip(const AssetDoctor::FEntry& Entry)
{
	AssetDoctor::FProfile Profile;
	Profile.Entries.push_back(Entry);
	const AssetDoctor::FProfileRead Read = ReadText(WriteText(Profile));
	return Read.Profile.Entries.empty() ? AssetDoctor::FEntry() : Read.Profile.Entries[0];
}

static const AssetDoctor::FParam& ParamOf(const char* StandardId, const char* ParamId)
{
	return *AssetDoctor::CatalogDetail::FindParam(StandardId, ParamId);
}

static const AssetDoctor::FRule& RuleOf(const char* RuleId)
{
	for (const AssetDoctor::FRule& Rule : AssetDoctor::FindStandard(AssetDoctor::StandardIdOfRule(RuleId))->Rules)
	{
		if (std::string(Rule.Id) == RuleId)
		{
			return Rule;
		}
	}
	std::printf("test bug: no rule %s\n", RuleId);
	std::abort();
}

static AssetDoctor::FStandardPlan PlanOfEntry(const AssetDoctor::FEntry& Entry)
{
	AssetDoctor::FStandardPlan Plan;
	Plan.Standard = AssetDoctor::FindStandard(Entry.Standard);
	Plan.Entry = &Entry;
	return Plan;
}

static void ProfileEditCases()
{
	using namespace AssetDoctor;
	using L = ERuleLevel;

	// Rules: on / off and the severity are two controls over one override.
	{
		FEntry Texture = DefaultEntry(*FindStandard("Texture"));
		Expect(RuleLevelOf(Texture, RuleOf("Texture.TooBig")) == L::Warning, "edit rule: default level");
		Expect(RuleLevelOf(Texture, RuleOf("Texture.Suffix")) == L::Off, "edit rule: a default-off rule is off");
		Expect(CountRulesOn(Texture) == 4, "edit rule: 4 of 5 texture rules are on by default");

		SetRuleOn(Texture, RuleOf("Texture.TooBig"), false);
		Expect(RuleLevelOf(Texture, RuleOf("Texture.TooBig")) == L::Off && CountRulesOn(Texture) == 3, "edit rule: unticked is off");
		SetRuleOn(Texture, RuleOf("Texture.TooBig"), true);
		Expect(RuleLevelOf(Texture, RuleOf("Texture.TooBig")) == L::Warning, "edit rule: ticked again is the default level");
		Expect(Texture.Rules.size() == 1 && Texture.Rules[0].first == "Texture.Suffix", "edit rule: back to default leaves no override behind");

		SetRuleOn(Texture, RuleOf("Texture.Suffix"), true);
		Expect(RuleLevelOf(Texture, RuleOf("Texture.Suffix")) == L::Warning, "edit rule: a default-off rule ticked runs at its severity");
		Expect(Texture.Rules.size() == 1 && Texture.Rules[0].first == "Texture.Suffix" && Texture.Rules[0].second == L::Warning, "edit rule: a default-off rule that is on is stored with its severity");

		SetRuleSeverity(Texture, RuleOf("Texture.TooBig"), L::Error);
		Expect(RuleLevelOf(Texture, RuleOf("Texture.TooBig")) == L::Error, "edit rule: severity changed");
		SetRuleSeverity(Texture, RuleOf("Texture.TooBig"), L::Warning);
		bool bStored = false;
		for (const auto& Pair : Texture.Rules)
		{
			bStored = bStored || Pair.first == "Texture.TooBig";
		}
		Expect(!bStored, "edit rule: the default severity stores nothing");
		SetRuleOn(Texture, RuleOf("Texture.PowerOfTwo"), false);
		SetRuleSeverity(Texture, RuleOf("Texture.PowerOfTwo"), L::Error);
		Expect(RuleLevelOf(Texture, RuleOf("Texture.PowerOfTwo")) == L::Error, "edit rule: choosing a severity for an off rule turns it on");

		const FEntry Back = RoundTrip(Texture);
		Expect(RuleLevelOf(Back, RuleOf("Texture.PowerOfTwo")) == L::Error && RuleLevelOf(Back, RuleOf("Texture.Suffix")) == L::Warning, "edit rule: survives write and read");
	}

	// Parameters: an option, or "custom" with the user's own value.
	{
		const FParam& MaxSize = ParamOf("Texture", "maxSize");
		FEntry Texture = DefaultEntry(*FindStandard("Texture"));
		Expect(SelectedOption(Texture, MaxSize) == 2, "edit param: the default option (8192) is selected");
		ChooseOption(Texture, MaxSize, 1);
		Expect(SelectedOption(Texture, MaxSize) == 1 && PlanOfEntry(Texture).Number("maxSize") == 4096, "edit param: another option");
		Expect(CustomKindOf(MaxSize) == ECustomKind::Number && CustomText(Texture, MaxSize) == "4096", "edit param: a number parameter offers a custom number, seeded with the current value");

		ChooseCustom(Texture, MaxSize, {});
		Expect(SetCustomText(Texture, MaxSize, " 6000 "), "edit param: a custom number is accepted");
		Expect(SelectedOption(Texture, MaxSize) == -1 && PlanOfEntry(Texture).Number("maxSize") == 6000, "edit param: custom number applies");
		Expect(CustomText(Texture, MaxSize) == "6000", "edit param: custom number text is trimmed");
		for (const char* Bad : { "", "0", "-5", "12.5", "abc", "99999999999999999999" })
		{
			FEntry Copy = Texture;
			Expect(!SetCustomText(Copy, MaxSize, Bad) && CustomText(Copy, MaxSize) == "6000", std::string("edit param: custom number '") + Bad + "' is refused and the entry stays as it was");
		}
		Expect(SetCustomText(Texture, MaxSize, "4096") && SelectedOption(Texture, MaxSize) == 1, "edit param: a custom number equal to an option is that option");
		Expect(RoundTrip(Texture).Params == Texture.Params, "edit param: number survives write and read");

		// Text
		const FParam& Maps = ParamOf("Location", "mapsFolder");
		FEntry Location = DefaultEntry(*FindStandard("Location"));
		Expect(CustomKindOf(Maps) == ECustomKind::Text && SetCustomText(Location, Maps, "Levels") && CustomText(Location, Maps) == "Levels", "edit param: custom text");
		Expect(!SetCustomText(Location, Maps, "   ") && CustomText(Location, Maps) == "Levels", "edit param: empty text is refused");
		const FEntry LocationBack = RoundTrip(Location);
		Expect(PlanOfEntry(LocationBack).Text("mapsFolder") == "Levels", "edit param: text survives write and read");

		// List
		const FParam& Suffixes = ParamOf("Texture", "suffixes");
		FEntry Tex2 = DefaultEntry(*FindStandard("Texture"));
		Expect(CustomKindOf(Suffixes) == ECustomKind::List, "edit param: list kind");
		ChooseCustom(Tex2, Suffixes, {});
		Expect(SelectedOption(Tex2, Suffixes) == -1, "edit param: custom list is selected even while its items equal an option");
		Expect(CustomText(Tex2, Suffixes) == "_D, _N, _ORM, _R, _M, _AO, _E, _H, _Mask", "edit param: custom list is seeded with the option it came from");
		Expect(RoundTrip(Tex2).Params == DefaultEntry(*FindStandard("Texture")).Params && RoundTrip(Tex2).Lists.empty(), "edit param: a custom list equal to an option reads back as the option, so switching to Custom alone changes nothing in the file");
		Expect(SetCustomText(Tex2, Suffixes, "_Col,  _Nrm ,_Rgh,"), "edit param: custom list accepted");
		Expect(PlanOfEntry(Tex2).List("suffixes") == std::vector<std::string>({ "_Col", "_Nrm", "_Rgh" }), "edit param: items split at commas, trimmed, empty ones dropped");
		Expect(CustomText(Tex2, Suffixes) == "_Col, _Nrm, _Rgh", "edit param: list text is shown with comma and space");
		Expect(!SetCustomText(Tex2, Suffixes, " , ,") && CustomText(Tex2, Suffixes) == "_Col, _Nrm, _Rgh", "edit param: a list without items is refused");
		Expect(SetCustomText(Tex2, Suffixes, "\xEF\xBC\x8C" "_A\xEF\xBC\x8C _B"), "edit param: a full-width comma separates too");
		Expect(PlanOfEntry(Tex2).List("suffixes") == std::vector<std::string>({ "_A", "_B" }), "edit param: full-width comma items");
		const FEntry Tex2Back = RoundTrip(Tex2);
		Expect(PlanOfEntry(Tex2Back).List("suffixes") == std::vector<std::string>({ "_A", "_B" }), "edit param: custom list survives write and read");
		ChooseOption(Tex2, Suffixes, 0);
		Expect(Tex2.Lists.empty() && SelectedOption(Tex2, Suffixes) == 0, "edit param: choosing an option again drops the custom list");

		// Numeric list (sample rates)
		const FParam& Rates = ParamOf("Sound", "sampleRates");
		FEntry Sound = DefaultEntry(*FindStandard("Sound"));
		Expect(CustomKindOf(Rates) == ECustomKind::NumberList, "edit param: sample rates are a list of numbers");
		ChooseCustom(Sound, Rates, {});
		Expect(!SetCustomText(Sound, Rates, "44100, abc") && !SetCustomText(Sound, Rates, "44100, 0"), "edit param: a numeric list refuses text and zero");
		Expect(SetCustomText(Sound, Rates, "32000, 44100") && PlanOfEntry(Sound).List("sampleRates") == std::vector<std::string>({ "32000", "44100" }), "edit param: numeric list");
		const FEntry SoundBack = RoundTrip(Sound);
		Expect(PlanOfEntry(SoundBack).List("sampleRates") == std::vector<std::string>({ "32000", "44100" }), "edit param: numeric list survives write and read");

		// A choice without a custom list: the naming scheme is a table.
		Expect(CustomKindOf(ParamOf("Naming", "scheme")) == ECustomKind::Table, "edit param: the naming scheme's custom value is a table");
		Expect(CustomKindOf(ParamOf("Naming", "legacyPrefixes")) == ECustomKind::List, "edit param: list kind of the old prefixes");
	}

	// The custom naming table.
	{
		const FParam& Scheme = ParamOf("Naming", "scheme");
		FEntry Naming = DefaultEntry(*FindStandard("Naming"));
		Expect(SelectedOption(Naming, Scheme) == 0, "edit table: Epic + Allar is the default scheme");
		ChooseCustom(Naming, Scheme, { { "/Script/Engine.StaticMesh", "", "SM_", "" }, { "/Script/Engine.Texture2D", "", "T_", "" } });
		Expect(SelectedOption(Naming, Scheme) == -1 && Naming.NameTable.size() == 2, "edit table: custom scheme seeded with the given table");
		Expect(!AddNameRow(Naming, "/Script/Engine.Material", "", ""), "edit table: a row needs a prefix or a suffix");
		Expect(!AddNameRow(Naming, "", "M_", ""), "edit table: a row needs a class");
		Expect(AddNameRow(Naming, "/Script/Engine.Material", "M_", "") && Naming.NameTable.size() == 3, "edit table: add a row");
		Expect(AddNameRow(Naming, "/Script/Engine.Material", "MAT_", "") && Naming.NameTable.size() == 3 && Naming.NameTable[2].Prefix == "MAT_", "edit table: adding a class again replaces its row");
		Expect(SetNameRow(Naming, 0, "SM2_", "_x") && Naming.NameTable[0].Prefix == "SM2_" && Naming.NameTable[0].Suffix == "_x", "edit table: change prefix and suffix");
		Expect(!SetNameRow(Naming, 0, "", "") && Naming.NameTable[0].Prefix == "SM2_", "edit table: a row cannot lose both");
		Expect(!SetNameRow(Naming, 9, "A_", ""), "edit table: no such row");
		RemoveNameRow(Naming, 1);
		Expect(Naming.NameTable.size() == 2 && Naming.NameTable[1].AssetClass == "/Script/Engine.Material", "edit table: remove a row");
		const FEntry Back = RoundTrip(Naming);
		Expect(Back.NameTable.size() == 2 && Back.NameTable[0].Prefix == "SM2_" && Back.NameTable[0].Suffix == "_x" && SelectedOption(Back, Scheme) == -1, "edit table: survives write and read");
		ChooseOption(Naming, Scheme, 1);
		Expect(Naming.NameTable.empty() && SelectedOption(Naming, Scheme) == 1, "edit table: a ready-made scheme drops the table");
	}

	// How a parameter reads in the overview.
	{
		FEntry Texture = DefaultEntry(*FindStandard("Texture"));
		Expect(ParamLabel(Texture, ParamOf("Texture", "maxSize"), false) == "8192", "label: option");
		const FEntry Mesh = DefaultEntry(*FindStandard("StaticMesh"));
		Expect(ParamLabel(Mesh, ParamOf("StaticMesh", "maxTrianglesWithoutLODs"), true) == "5 \xE4\xB8\x87", "label: option in Chinese");
		Expect(ParamLabel(Mesh, ParamOf("StaticMesh", "maxTrianglesWithoutLODs"), false) == "50,000", "label: option in English");
		ChooseCustom(Texture, ParamOf("Texture", "maxSize"), {});
		SetCustomText(Texture, ParamOf("Texture", "maxSize"), "6000");
		Expect(ParamLabel(Texture, ParamOf("Texture", "maxSize"), false) == "6000", "label: custom number");
		ChooseCustom(Texture, ParamOf("Texture", "suffixes"), {});
		SetCustomText(Texture, ParamOf("Texture", "suffixes"), "_A, _B");
		Expect(ParamLabel(Texture, ParamOf("Texture", "suffixes"), false) == "_A, _B", "label: custom list");
		FEntry Naming = DefaultEntry(*FindStandard("Naming"));
		Expect(ParamLabel(Naming, ParamOf("Naming", "scheme"), false) == "Epic official", "label: scheme option");
		ChooseCustom(Naming, ParamOf("Naming", "scheme"), { { "/Script/Engine.StaticMesh", "", "SM_", "" } });
		Expect(ParamLabel(Naming, ParamOf("Naming", "scheme"), false) == "1 prefix" && ParamLabel(Naming, ParamOf("Naming", "scheme"), true) == "1 \xE6\x9D\xA1\xE5\x89\x8D\xE7\xBC\x80", "label: custom table");
		AddNameRow(Naming, "/Script/Engine.Material", "M_", "");
		Expect(ParamLabel(Naming, ParamOf("Naming", "scheme"), false) == "2 prefixes", "label: custom table, plural");
	}

	// Rows of the profile.
	{
		FProfile Profile = DefaultProfile();
		const std::size_t Before = Profile.Entries.size();
		const std::size_t Index = AddEntry(Profile, "Texture", { "/Game/UI" }, { "/Script/Engine.Texture2D" });
		Expect(Index == Before && Profile.Entries.size() == Before + 1 && Profile.Entries[Index].Standard == "Texture" && Profile.Entries[Index].Folders.size() == 1, "rows: a new row goes last and starts at the standard's defaults");
		Expect(Profile.Entries[Index].Params == DefaultEntry(*FindStandard("Texture")).Params, "rows: a new row has the default parameters");
		Expect(AddEntry(Profile, "NoSuchStandard", {}, {}) == std::size_t(-1) && Profile.Entries.size() == Before + 1, "rows: an unknown standard adds nothing");

		// The new, later and more specific row wins for UI textures.
		SetRuleOn(Profile.Entries[Index], RuleOf("Texture.PowerOfTwo"), false);
		const FResolver Resolver(Profile);
		const std::vector<std::string> Tex = { "/Script/Engine.Texture2D", "/Script/Engine.Texture", "/Script/CoreUObject.Object" };
		ExpectLevel(Resolver.Resolve("Texture", "/Game/UI", Tex), "Texture.PowerOfTwo", L::Off, "rows: the new row rules the UI folder");
		ExpectLevel(Resolver.Resolve("Texture", "/Game/Env", Tex), "Texture.PowerOfTwo", L::Info, "rows: the default row rules the rest");

		// Switching the standard of a row keeps where it applies and whether it is on, and starts the rest from the new defaults.
		FEntry Row = Profile.Entries[Index];
		Row.bEnabled = false;
		ChangeStandard(Row, "StaticMesh");
		Expect(Row.Standard == "StaticMesh" && Row.Folders == std::vector<std::string>({ "/Game/UI" }) && Row.AssetClasses.size() == 1 && !Row.bEnabled, "rows: changing the standard keeps the selector and the switch");
		Expect(Row.Rules.empty() && Row.Params == DefaultEntry(*FindStandard("StaticMesh")).Params, "rows: changing the standard resets parameters and rule overrides");

		RemoveEntry(Profile, Index);
		Expect(Profile.Entries.size() == Before, "rows: remove a row");
		RemoveEntry(Profile, 99);
		Expect(Profile.Entries.size() == Before, "rows: removing a row that is not there does nothing");
	}

	// Selector lists: folders and types, no duplicates, no trailing slash, any letter case counts as the same.
	{
		std::vector<std::string> Folders;
		Expect(AddSelectorItem(Folders, "/Game/UI/", true) && Folders == std::vector<std::string>({ "/Game/UI" }), "selector: a trailing slash is dropped");
		Expect(!AddSelectorItem(Folders, "/game/ui", true) && Folders.size() == 1, "selector: the same folder in other letter case is not added twice");
		Expect(AddSelectorItem(Folders, "/Game/Env", true) && Folders.size() == 2, "selector: another folder");
		Expect(!AddSelectorItem(Folders, "", true) && !AddSelectorItem(Folders, "Game/UI", true), "selector: a folder must start with a slash");
		RemoveSelectorItem(Folders, "/game/ui");
		Expect(Folders == std::vector<std::string>({ "/Game/Env" }), "selector: remove ignores letter case");
		std::vector<std::string> Types;
		Expect(AddSelectorItem(Types, "/Script/Engine.StaticMesh", false) && !AddSelectorItem(Types, "/Script/Engine.StaticMesh", false), "selector: a type once");
		Expect(SelectorLabel("/Script/Engine.StaticMesh") == "StaticMesh" && SelectorLabel("/Game/UI") == "/Game/UI" && SelectorLabel("StaticMesh") == "StaticMesh", "selector: a class is shown by its short name, a folder as it is");
	}

	// Saving one edit changes only the lines of that edit: a profile in the writer's own format is the same text but for the edit.
	{
		FProfile Profile = DefaultProfile();
		const std::string Before = WriteText(Profile);
		auto Lines = [](const std::string& Text)
		{
			std::vector<std::string> Out;
			std::size_t Start = 0;
			while (Start < Text.size())
			{
				const std::size_t End = Text.find('\n', Start);
				Out.push_back(Text.substr(Start, End - Start));
				Start = End == std::string::npos ? Text.size() : End + 1;
			}
			return Out;
		};
		// The old text is a subsequence of the new one and the new one has at most the lines of the edit more.
		auto OnlyInsertions = [&](const std::string& Old, const std::string& New, std::size_t MaxExtra)
		{
			const std::vector<std::string> A = Lines(Old);
			const std::vector<std::string> B = Lines(New);
			std::size_t Next = 0;
			for (const std::string& Line : B)
			{
				if (Next < A.size() && A[Next] == Line)
				{
					++Next;
				}
			}
			return Next == A.size() && B.size() - A.size() <= MaxExtra;
		};
		FEntry& Texture = *std::find_if(Profile.Entries.begin(), Profile.Entries.end(), [](const FEntry& E) { return E.Standard == "Texture"; });
		SetRuleOn(Texture, RuleOf("Texture.PowerOfTwo"), false);
		const std::string AfterRule = WriteText(Profile);
		Expect(OnlyInsertions(Before, AfterRule, 4), "diff: one rule switched off adds only its own lines:\n" + AfterRule);
		SetRuleOn(Texture, RuleOf("Texture.PowerOfTwo"), true);
		Expect(WriteText(Profile) == Before, "diff: switching it back gives the original text again");

		ChooseOption(Texture, ParamOf("Texture", "maxSize"), 1);
		const std::string AfterParam = WriteText(Profile);
		const std::vector<std::string> A = Lines(Before);
		const std::vector<std::string> B = Lines(AfterParam);
		int Different = 0;
		for (std::size_t Index = 0; Index < A.size() && Index < B.size(); ++Index)
		{
			Different += A[Index] != B[Index] ? 1 : 0;
		}
		Expect(A.size() == B.size() && Different == 1, "diff: one parameter changed is one line changed");

		const FProfile Read = ReadText(AfterParam).Profile;
		Expect(WriteText(Read) == AfterParam, "diff: what the page saved reads back and writes the same text");
	}

	// Saving into a file the page did not write: unknown members of the root stay where they are.
	{
		FJsonNode Root = ParseText("{ \"$schema\": \"x\", \"version\": 1, \"note\": [1, 2], \"entries\": [], \"ignoredAssets\": [\"/Game/A\"] }");
		FProfile Profile = DefaultProfile();
		Profile.IgnoredAssets = { "/Game/A" };
		Expect(ApplyProfile(Root, Profile), "apply: a file with an object root takes the profile");
		Expect(Root.Keys.size() >= 6 && Root.Keys[0] == "$schema" && Root.Keys[1] == "version" && Root.Keys[2] == "note" && Root.Keys[3] == "entries" && Root.Keys[4] == "ignoredAssets", "apply: members keep their place");
		const FProfileRead Read = ReadProfile(Root);
		Expect(Read.Profile.Entries.size() == GetStandards().size() && Read.Profile.IgnoredAssets == std::vector<std::string>({ "/Game/A" }), "apply: the known members hold the profile");
		Expect(Read.Profile.ExcludedFolders == DefaultProfile().ExcludedFolders, "apply: members the file lacked are added");
		bool bNote = false;
		for (std::size_t Index = 0; Index < Root.Keys.size(); ++Index)
		{
			bNote = bNote || (Root.Keys[Index] == "note" && Root.Items[Index].Items.size() == 2);
		}
		Expect(bNote, "apply: an unknown member is kept untouched");
		FJsonNode NotObject = ParseText("[1]");
		Expect(!ApplyProfile(NotObject, Profile), "apply: a root that is not an object is refused");
		FJsonNode Newer = ParseText("{ \"version\": 7 }");
		ApplyProfile(Newer, Profile);
		Expect(Newer.Keys[0] == "version" && Newer.Items[0].Num == 7, "apply: the version of a newer file is not lowered");
	}

	// Saving from the rules page into a file with things the plugin cannot read: what the user did not edit stays as it is written.
	{
		const std::string File = R"({ "version": 1, "entries": [
			{ "standard": "Naming", "flavour": 3, "rules": { "Naming.Affix": "fatal" } },
			{ "standard": "Texture", "folders": "/Game/UI" },
			{ "standard": "Folder", "note": "keep me", "params": { "colour": 1 }, "rules": { "Folder.Bogus": "off" } },
			{ "standard": "Usage" } ] })";
		FJsonNode Root = ParseText(File);
		const FProfileRead Before = ReadProfile(Root);
		FProfile Profile = Before.Profile;
		Expect(Profile.Entries.size() == 3, "apply: the reader keeps Naming, Folder and Usage, not the Texture entry with a wrong scope");
		SetRule(Profile.Entries[1], "Folder.Casing", L::Off); // the user edits the Folder row
		Profile.Entries.pop_back();                           // and removes the Usage row
		AddEntry(Profile, "Sound", {}, {});                  // and adds a row
		Expect(ApplyProfile(Root, Profile), "apply: a file with unreadable parts takes the profile");
		const std::string Text = ToProfileText(Root);
		Expect(Contains(Text, "\"flavour\": 3") && Contains(Text, "\"Naming.Affix\": \"fatal\""), "apply: an entry the user did not edit stays exactly as written, invalid value included:\n" + Text);
		Expect(Contains(Text, "\"folders\": \"/Game/UI\""), "apply: an entry the reader could not use stays in the file:\n" + Text);
		Expect(Contains(Text, "\"note\": \"keep me\"") && Contains(Text, "\"colour\": 1") && Contains(Text, "\"Folder.Bogus\": \"off\""),
			"apply: an edited entry keeps its unknown fields, parameters and rules:\n" + Text);
		Expect(Contains(Text, "\"Folder.Casing\": \"off\""), "apply: the edit is in the file");
		Expect(!Contains(Text, "\"Usage\"") && Contains(Text, "\"Sound\""), "apply: a removed row is gone, an added row is there");
		Expect(Text.find("\"Naming\"") < Text.find("\"Texture\"") && Text.find("\"Texture\"") < Text.find("\"Folder\"") && Text.find("\"Folder\"") < Text.find("\"Sound\""),
			"apply: rows keep their order, the unusable one where it stood:\n" + Text);
		const FProfileRead After = ReadText(Text);
		Expect(After.Problems.size() == Before.Problems.size(), "apply: the same problems are still reported after the save (" + std::to_string(After.Problems.size()) + " vs " + std::to_string(Before.Problems.size()) + ")");

		// Editing the entry that holds an invalid value: the value the user sees (the default) is what gets written.
		FJsonNode Again = ParseText(File);
		FProfile Edited = ReadProfile(Again).Profile;
		SetRule(Edited.Entries[0], "Naming.Casing", L::Off);
		ApplyProfile(Again, Edited);
		const std::string EditedText = ToProfileText(Again);
		Expect(!Contains(EditedText, "fatal") && Contains(EditedText, "\"flavour\": 3") && Contains(EditedText, "\"Naming.Casing\": \"off\""),
			"apply: an edited entry drops its invalid value, keeps its unknown field:\n" + EditedText);
	}

	// Saving one edit into a file the plugin wrote changes one line.
	{
		FJsonNode Root = ParseText(WriteText(DefaultProfile()));
		const std::string Before = ToProfileText(Root);
		FProfile Profile = ReadProfile(Root).Profile;
		FEntry& Texture = *std::find_if(Profile.Entries.begin(), Profile.Entries.end(), [](const FEntry& E) { return E.Standard == "Texture"; });
		ChooseOption(Texture, ParamOf("Texture", "maxSize"), 1);
		ApplyProfile(Root, Profile);
		const std::string After = ToProfileText(Root);
		std::size_t Different = 0;
		std::size_t Lines = 0;
		for (std::size_t A = 0, B = 0; A < Before.size() && B < After.size(); ++Lines)
		{
			const std::size_t EndA = Before.find('\n', A);
			const std::size_t EndB = After.find('\n', B);
			Different += Before.compare(A, EndA - A, After, B, EndB - B) != 0 ? 1 : 0;
			A = EndA + 1;
			B = EndB + 1;
		}
		Expect(Different == 1 && std::count(Before.begin(), Before.end(), '\n') == std::count(After.begin(), After.end(), '\n'), "apply: one parameter changed in the file is one line changed:\n" + After);
	}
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
	UnknownIdCases();
	ProfileCases();
	LegacySettingsCases();
	LegacyIniCases();
	ProfileReadCases();
	JsonTextCases();
	CatalogCases();
	CatalogRoundTripCases();
	EntryToNodeCases();
	ProfileCheckCases();
	SkillCases();
	ProfileWriteCases();
	ProfileEditCases();
	std::printf(Failures == 0 ? "All core tests passed\n" : "%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
