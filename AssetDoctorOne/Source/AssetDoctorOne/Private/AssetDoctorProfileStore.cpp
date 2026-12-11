// Copyright Bullet.S. MIT License.

#include "AssetDoctorProfileStore.h"

#include "AssetDoctorOneSettings.h"
#include "AssetDoctorText.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using AssetDoctor::FromUtf8;
	using AssetDoctor::ToUtf8;

	std::vector<std::string> ToUtf8List(const TArray<FString>& In)
	{
		std::vector<std::string> Out;
		for (const FString& Item : In)
		{
			Out.push_back(ToUtf8(Item));
		}
		return Out;
	}

	/** Rules without an asset class cannot match anything and are left out. */
	std::vector<AssetDoctor::FNameRow> ToRows(const TArray<FAssetDoctorNamingRule>& Rules)
	{
		std::vector<AssetDoctor::FNameRow> Rows;
		for (const FAssetDoctorNamingRule& Rule : Rules)
		{
			if (!Rule.AssetClass.IsNull())
			{
				Rows.push_back({ ToUtf8(Rule.AssetClass.ToString()), ToUtf8(Rule.ParentClass.ToString()), ToUtf8(Rule.Prefix), ToUtf8(Rule.Suffix) });
			}
		}
		return Rows;
	}

	const std::vector<AssetDoctor::FNameRow>& BuiltInRows()
	{
		static const std::vector<AssetDoctor::FNameRow> Rows = ToRows(UAssetDoctorOneSettings::MakeDefaultRules());
		return Rows;
	}

	bool SameRows(const std::vector<AssetDoctor::FNameRow>& A, const std::vector<AssetDoctor::FNameRow>& B)
	{
		if (A.size() != B.size())
		{
			return false;
		}
		for (std::size_t Index = 0; Index < A.size(); ++Index)
		{
			if (A[Index].AssetClass != B[Index].AssetClass || A[Index].ParentClass != B[Index].ParentClass
				|| A[Index].Prefix != B[Index].Prefix || A[Index].Suffix != B[Index].Suffix)
			{
				return false;
			}
		}
		return true;
	}
}

AssetDoctor::FLegacySettings FAssetDoctorProfileStore::ReadSettings(const UAssetDoctorOneSettings& Settings)
{
	AssetDoctor::FLegacySettings Out;

	std::vector<AssetDoctor::FNameRow> Table = ToRows(Settings.NamingRules);
	Out.bCustomNamingTable = !SameRows(Table, BuiltInRows());
	if (Out.bCustomNamingTable)
	{
		Out.NamingTable = MoveTemp(Table);
	}
	Out.LegacyPrefixes = ToUtf8List(Settings.LegacyPrefixes);
	Out.bEnforcePascalCase = Settings.bEnforcePascalCase;
	Out.bCleanSeparators = Settings.bCleanSeparators;
	Out.bCheckAssetNameCharacters = Settings.bCheckAssetNameCharacters;

	Out.bCheckFolderCharacters = Settings.bCheckFolderCharacters;
	Out.bCheckFolderPascalCase = Settings.bCheckFolderPascalCase;
	Out.DisallowedFolderNames = ToUtf8List(Settings.DisallowedFolderNames);
	Out.MaxPathLength = Settings.MaxPathLength;
	Out.bNoTopLevelAssets = Settings.bNoTopLevelAssets;
	Out.MapsFolderName = ToUtf8(Settings.MapsFolderName);
	Out.bCheckEmptyFolders = Settings.bCheckEmptyFolders;

	Out.bCheckTexturePowerOfTwo = Settings.bCheckTexturePowerOfTwo;
	Out.MaxTextureSize = Settings.MaxTextureSize;
	Out.AllowedTextureSuffixes = ToUtf8List(Settings.AllowedTextureSuffixes);
	Out.NormalMapSuffixes = ToUtf8List(Settings.NormalMapSuffixes);
	Out.LinearTextureSuffixes = ToUtf8List(Settings.LinearTextureSuffixes);

	Out.MaxTrianglesWithoutLODs = Settings.MaxTrianglesWithoutLODs;
	Out.bCheckUnreferenced = Settings.bCheckUnreferenced;
	Out.bCheckBrokenReferences = Settings.bCheckBrokenReferences;

	Out.bCheckBlueprintCompile = Settings.bCheckBlueprintCompile;
	Out.bCheckBlueprintLooseNodes = Settings.bCheckBlueprintLooseNodes;
	Out.MaxFunctionNodes = Settings.MaxFunctionNodes;
	Out.bCheckFunctionDescriptions = Settings.bCheckFunctionDescriptions;
	Out.bCheckVariableTooltips = Settings.bCheckVariableTooltips;
	Out.bCheckLightmapUVs = Settings.bCheckLightmapUVs;
	Out.AllowedSampleRates.clear();
	for (const int32 Rate : Settings.AllowedSampleRates)
	{
		Out.AllowedSampleRates.push_back(Rate);
	}

	Out.ExcludedFolders.clear();
	for (const FDirectoryPath& Folder : Settings.ExcludedFolders)
	{
		Out.ExcludedFolders.push_back(ToUtf8(Folder.Path));
	}
	Out.IgnoredAssets = ToUtf8List(Settings.IgnoredAssets);
	Out.IgnoredIssues = ToUtf8List(Settings.IgnoredIssues);
	return Out;
}

FString FAssetDoctorProfileStore::GetProfilePath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir() / TEXT("AssetDoctorOne") / TEXT("Profile.json"));
}

namespace
{
	/** The engine's JSON tree as the plain nodes the Core reader takes. */
	AssetDoctor::FJsonNode ToNode(const TSharedPtr<FJsonValue>& Value)
	{
		using AssetDoctor::FJsonNode;
		if (!Value.IsValid())
		{
			return FJsonNode();
		}
		switch (Value->Type)
		{
		case EJson::String:
			return FJsonNode::String(ToUtf8(Value->AsString()));
		case EJson::Number:
			return FJsonNode::Number(Value->AsNumber());
		case EJson::Boolean:
			return FJsonNode::Bool(Value->AsBool());
		case EJson::Array:
		{
			std::vector<FJsonNode> Items;
			for (const TSharedPtr<FJsonValue>& Item : Value->AsArray())
			{
				Items.push_back(ToNode(Item));
			}
			return FJsonNode::Array(std::move(Items));
		}
		case EJson::Object:
		{
			std::vector<std::pair<std::string, FJsonNode>> Members;
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			if (Object.IsValid())
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Member : Object->Values)
				{
					Members.emplace_back(ToUtf8(Member.Key), ToNode(Member.Value));
				}
			}
			return FJsonNode::Object(std::move(Members));
		}
		default:
			return FJsonNode();
		}
	}

	FString ProblemText(const AssetDoctor::FProfileProblem& Problem)
	{
		const FString English = FromUtf8(Problem.MessageEn);
		const FString Chinese = FromUtf8(Problem.MessageZh);
		const FString Message = AssetDoctor::Tr(*English, *Chinese).ToString();
		return Problem.Path.empty() ? Message : FromUtf8(Problem.Path) + TEXT(": ") + Message;
	}
}

void FAssetDoctorProfileStore::ParseText(const FString& Text, FLoaded& Out)
{
	TSharedPtr<FJsonValue> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		Out.bUnreadable = true;
		const FString Message = FString::Printf(TEXT("%s (line %d)"), *Reader->GetErrorMessage(), int32(Reader->GetLineNumber()));
		Out.Problems.Add(Message);
		Out.Details.push_back({ AssetDoctor::EProfileProblem::InvalidValue, std::string(), ToUtf8(Message), ToUtf8(Message) });
		return;
	}
	AssetDoctor::FProfileRead Read = AssetDoctor::ReadProfile(ToNode(Root));
	Out.Profile = MoveTemp(Read.Profile);
	for (const AssetDoctor::FProfileProblem& Problem : Read.Problems)
	{
		Out.Problems.Add(ProblemText(Problem));
		Out.Details.push_back(Problem);
	}
}

FString FAssetDoctorProfileStore::OverrideFile;

FAssetDoctorProfileStore::FScopedFile::FScopedFile(const FString& File)
	: Previous(OverrideFile)
{
	OverrideFile = File;
}

FAssetDoctorProfileStore::FScopedFile::~FScopedFile()
{
	OverrideFile = Previous;
}

FString FAssetDoctorProfileStore::ResolveFile(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return Path;
	}
	return FPaths::ConvertRelativePathToFull(FPaths::IsRelative(Path) ? FPaths::ProjectDir() / Path : Path);
}

FString FAssetDoctorProfileStore::GetActiveFile()
{
	return OverrideFile.IsEmpty() ? GetProfilePath() : OverrideFile;
}

FAssetDoctorProfileStore::FLoaded FAssetDoctorProfileStore::LoadFile(const FString& File)
{
	FLoaded Loaded;
	Loaded.File = File;
	FString Text;
	if (!IFileManager::Get().FileExists(*File))
	{
		Loaded.bUnreadable = true;
		Loaded.Problems.Add(AssetDoctor::Tr(TEXT("The file does not exist."), TEXT("文件不存在。")).ToString());
		Loaded.Details.push_back({ AssetDoctor::EProfileProblem::InvalidValue, std::string(), "The file does not exist.", "文件不存在。" });
	}
	else if (!FFileHelper::LoadFileToString(Text, *File))
	{
		Loaded.bUnreadable = true;
		Loaded.Problems.Add(AssetDoctor::Tr(TEXT("The file could not be read."), TEXT("读不了这个文件。")).ToString());
		Loaded.Details.push_back({ AssetDoctor::EProfileProblem::InvalidValue, std::string(), "The file could not be read.", "读不了这个文件。" });
	}
	else
	{
		ParseText(Text, Loaded);
	}
	return Loaded;
}

bool FAssetDoctorProfileStore::IsClean(const FLoaded& Loaded)
{
	return !Loaded.bUnreadable && Loaded.Details.empty();
}

AssetDoctor::FJsonNode FAssetDoctorProfileStore::CheckNode(const FLoaded& Loaded)
{
	return AssetDoctor::ProfileCheckToNode(ToUtf8(Loaded.File), Loaded.bUnreadable, Loaded.Details, Loaded.Profile.Entries.size());
}

FString FAssetDoctorProfileStore::StandardsJson()
{
	return FromUtf8(AssetDoctor::ToJsonText(AssetDoctor::BuildCatalog()));
}

FAssetDoctorProfileStore::FLoaded FAssetDoctorProfileStore::LoadWithInfo()
{
	FLoaded Loaded;
	const UAssetDoctorOneSettings& Settings = *GetDefault<UAssetDoctorOneSettings>();
	AssetDoctor::FLegacySettings Legacy = ReadSettings(Settings);

	// A file asked for by name is read even when it is missing, so the problem is reported instead of quietly using the project's.
	const FString File = GetActiveFile();
	if (!OverrideFile.IsEmpty() || IFileManager::Get().FileExists(*File))
	{
		Loaded = LoadFile(File);
		if (!Loaded.bUnreadable)
		{
			// Until "Ignore" writes the profile file, the panel still adds to the project settings: those ignore lists keep working.
			// The settings' excluded folders are not merged: their default would bring back what the file left out.
			for (const std::string& Asset : Legacy.IgnoredAssets)
			{
				Loaded.Profile.IgnoredAssets.push_back(Asset);
			}
			for (const std::string& Issue : Legacy.IgnoredIssues)
			{
				Loaded.Profile.IgnoredIssues.push_back(Issue);
			}
			return Loaded;
		}
	}
	Loaded.Profile = AssetDoctor::ProfileFromLegacySettings(Legacy);
	return Loaded;
}

AssetDoctor::FProfile FAssetDoctorProfileStore::Load()
{
	return LoadWithInfo().Profile;
}

std::vector<AssetDoctor::TRule<TCHAR>> FAssetDoctorProfileStore::GetNameRules(const AssetDoctor::FStandardPlan& Naming)
{
	// "Epic official" is not built yet: it falls back to the built-in Epic + Allar table, like the scheme it is a variant of.
	const std::vector<AssetDoctor::FNameRow>& Rows = Naming.IsCustom("scheme") ? Naming.NameTable() : BuiltInRows();

	std::vector<AssetDoctor::TRule<TCHAR>> Rules;
	for (const AssetDoctor::FNameRow& Row : Rows)
	{
		auto ToCore = [](const std::string& In) { const FString Text = FromUtf8(In); return std::basic_string<TCHAR>(*Text, Text.Len()); };
		Rules.push_back({ ToCore(Row.AssetClass), ToCore(Row.ParentClass), ToCore(Row.Prefix), ToCore(Row.Suffix) });
	}
	return Rules;
}
