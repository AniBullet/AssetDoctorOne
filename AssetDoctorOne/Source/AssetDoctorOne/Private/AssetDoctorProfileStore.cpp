// Copyright Bullet.S. MIT License.

#include "AssetDoctorProfileStore.h"

#include "AssetDoctorOneSettings.h"
#include "AssetDoctorText.h"
#include "Core/LegacyIni.h"
#include "Core/NamingTable.h"
#include "Core/ProfileWriter.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SourceControlHelpers.h"

#include <algorithm>

namespace
{
	using AssetDoctor::FromUtf8;
	using AssetDoctor::ToUtf8;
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

namespace
{
	/** The text as a plain JSON tree, members in the order they stand in the text. False: not JSON, Error says why. */
	bool ParseTree(const FString& Text, AssetDoctor::FJsonNode& Out, FString& Error)
	{
		TSharedPtr<FJsonValue> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			Error = FString::Printf(TEXT("%s (line %d)"), *Reader->GetErrorMessage(), int32(Reader->GetLineNumber()));
			return false;
		}
		Out = ToNode(Root);
		return true;
	}
}

void FAssetDoctorProfileStore::ParseText(const FString& Text, FLoaded& Out)
{
	AssetDoctor::FJsonNode Root;
	FString Error;
	if (!ParseTree(Text, Root, Error))
	{
		Out.bUnreadable = true;
		Out.Problems.Add(Error);
		Out.Details.push_back({ AssetDoctor::EProfileProblem::InvalidValue, std::string(), ToUtf8(Error), ToUtf8(Error) });
		return;
	}
	AssetDoctor::FProfileRead Read = AssetDoctor::ReadProfile(Root);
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

namespace
{
	/** What "Ignore" could not write to the profile file: it holds until the editor closes, or until the profile is restored. */
	AssetDoctor::FProfile& SessionChanges()
	{
		static AssetDoctor::FProfile Changes;
		return Changes;
	}

	void AddSessionChange(std::vector<std::string>& List, const std::string& Item)
	{
		if (std::find(List.begin(), List.end(), Item) == List.end())
		{
			List.push_back(Item);
		}
	}

	void AddSessionChanges(AssetDoctor::FProfile& Profile)
	{
		const AssetDoctor::FProfile& Changes = SessionChanges();
		Profile.IgnoredIssues.insert(Profile.IgnoredIssues.end(), Changes.IgnoredIssues.begin(), Changes.IgnoredIssues.end());
		Profile.IgnoredAssets.insert(Profile.IgnoredAssets.end(), Changes.IgnoredAssets.begin(), Changes.IgnoredAssets.end());
		Profile.ExcludedFolders.insert(Profile.ExcludedFolders.end(), Changes.ExcludedFolders.begin(), Changes.ExcludedFolders.end());
	}
}

namespace
{
	/** The old project settings file, read as the migration reads it. False: there is no such file, or it has no settings in it. */
	bool ReadLegacyIni(AssetDoctor::FMigration& Out)
	{
		FString Text;
		if (!IFileManager::Get().FileExists(*FAssetDoctorProfileStore::GetLegacyIniPath()) || !FFileHelper::LoadFileToString(Text, *FAssetDoctorProfileStore::GetLegacyIniPath()))
		{
			return false;
		}
		Out = AssetDoctor::MigrateLegacyIni(ToUtf8(Text));
		return Out.bFound;
	}
}

FString FAssetDoctorProfileStore::GetLegacyIniPath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir() / TEXT("DefaultAssetDoctorOne.ini"));
}

FAssetDoctorProfileStore::FLoaded FAssetDoctorProfileStore::LoadWithInfo()
{
	FLoaded Loaded;

	// A file asked for by name is read even when it is missing, so the problem is reported instead of quietly using the project's.
	const FString File = GetActiveFile();
	if (!OverrideFile.IsEmpty() || IFileManager::Get().FileExists(*File))
	{
		Loaded = LoadFile(File);
		if (!Loaded.bUnreadable)
		{
			AddSessionChanges(Loaded.Profile);
			return Loaded;
		}
	}

	// No profile file to go by: the old settings file of a project that was never migrated, or the built-in default.
	Loaded.Profile = AssetDoctor::DefaultProfile();
	AssetDoctor::FMigration Old;
	if (ReadLegacyIni(Old) && Old.bDiffers)
	{
		Loaded.Profile = MoveTemp(Old.Profile);
		Loaded.LegacyIni = GetLegacyIniPath();
	}
	AddSessionChanges(Loaded.Profile);
	return Loaded;
}

namespace
{
	using AssetDoctor::FJsonNode;

	enum class EProfileList
	{
		IgnoredIssues,
		IgnoredAssets,
		ExcludedFolders,
	};

	const TCHAR* const ProfileDisplayName = TEXT("Config/AssetDoctorOne/Profile.json");

	bool AddToTree(FJsonNode& Root, EProfileList List, const std::string& Item)
	{
		switch (List)
		{
		case EProfileList::IgnoredIssues: return AssetDoctor::AddIgnoredIssue(Root, Item);
		case EProfileList::IgnoredAssets: return AssetDoctor::AddIgnoredAsset(Root, Item);
		default: return AssetDoctor::AddExcludedFolder(Root, Item);
		}
	}

	FText SessionOnly(const FText& Why)
	{
		return FText::Format(AssetDoctor::Tr(TEXT("Ignored for this session only: {0} Check it, then ignore again to share it with the team."),
			TEXT("只在本次会话生效：{0}处理好之后再忽略一次，才会写进项目、全队共享。")), Why);
	}

	/** The reason a file could not be written, from the file system's point of view. */
	FText WhyNotWritten(const FString& File, bool bExisted)
	{
		if (bExisted && IFileManager::Get().IsReadOnly(*File))
		{
			return FText::Format(AssetDoctor::Tr(TEXT("{0} is read-only."), TEXT("{0} 是只读的。")), FText::FromString(ProfileDisplayName));
		}
		return FText::Format(AssetDoctor::Tr(TEXT("{0} could not be written."), TEXT("写不进 {0}。")), FText::FromString(ProfileDisplayName));
	}

	/** The change as the user is told about it once it is in the file. */
	FText SavedNotice(bool bCreated, const FString& SourceControlError)
	{
		const FText Name = FText::FromString(ProfileDisplayName);
		if (!SourceControlError.IsEmpty())
		{
			return FText::Format(AssetDoctor::Tr(TEXT("Saved to {0}, but source control could not check it out or mark it for add ({1}). Do that yourself before you submit."),
				TEXT("已写入 {0}，但版本控制没能签出或标记添加（{1}）。提交前请自己处理。")), Name, FText::FromString(SourceControlError));
		}
		if (bCreated)
		{
			return FText::Format(AssetDoctor::Tr(TEXT("Created {0} with the default rules and this change. Commit it to share the profile with the team."),
				TEXT("已创建 {0}，里面是默认规则和这一处改动。提交进版本控制，全队才共享。")), Name);
		}
		return FText::GetEmpty();
	}

	/**
	 * Writes the profile tree to the file. A file under source control is checked out first, a new file is marked for add once it exists.
	 * False: the file could not be written. SourceControlError says why the check-out or add failed, when it did; the file is written anyway.
	 */
	bool SaveProfileFile(const FString& File, const FJsonNode& Root, bool bExisted, FString& SourceControlError)
	{
		const bool bSourceControl = USourceControlHelpers::IsEnabled();
		auto CheckOutOrAdd = [&]
		{
			if (bSourceControl && !USourceControlHelpers::CheckOutOrAddFile(File, true))
			{
				SourceControlError = USourceControlHelpers::LastErrorMsg().ToString();
				if (SourceControlError.IsEmpty())
				{
					SourceControlError = AssetDoctor::Tr(TEXT("no reason given"), TEXT("没有给出原因")).ToString();
				}
			}
		};
		if (bExisted)
		{
			CheckOutOrAdd(); // a file under source control is read-only until it is checked out
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveStringToFile(FromUtf8(AssetDoctor::ToProfileText(Root)), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return false;
		}
		if (!bExisted)
		{
			CheckOutOrAdd(); // a new file can only be added once it exists
		}
		return true;
	}

	FAssetDoctorProfileStore::FWriteResult AddToProfile(EProfileList List, const FString& Item)
	{
		const std::string Utf8 = ToUtf8(Item);
		FAssetDoctorProfileStore::FWriteResult Result;
		Result.File = FAssetDoctorProfileStore::GetProfilePath();
		const bool bExisted = IFileManager::Get().FileExists(*Result.File);
		Result.bCreated = !bExisted;

		// The tree to edit: the file as it is, or the whole profile in force when there is no file yet.
		FJsonNode Root;
		FText Why;
		bool bEditable = true;
		if (bExisted)
		{
			FString Text;
			FString Error;
			if (!FFileHelper::LoadFileToString(Text, *Result.File))
			{
				bEditable = false;
				Why = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be read."), TEXT("读不了 {0}。")), FText::FromString(ProfileDisplayName));
			}
			else if (!ParseTree(Text, Root, Error))
			{
				bEditable = false;
				Why = FText::Format(AssetDoctor::Tr(TEXT("{0} is not valid JSON ({1}), so it was left as it is."), TEXT("{0} 不是合法的 JSON（{1}），没有动它。")),
					FText::FromString(ProfileDisplayName), FText::FromString(Error));
			}
		}
		else
		{
			Root = AssetDoctor::WriteProfile(FAssetDoctorProfileStore::LoadWithInfo().Profile);
		}
		if (bEditable && !AddToTree(Root, List, Utf8))
		{
			bEditable = false;
			Why = FText::Format(AssetDoctor::Tr(TEXT("{0} holds a field that should be a list and is not, so it was left as it is."), TEXT("{0} 里有本该是列表的字段不是列表，没有动它。")),
				FText::FromString(ProfileDisplayName));
		}

		if (bEditable)
		{
			FString SourceControlError;
			if (SaveProfileFile(Result.File, Root, bExisted, SourceControlError))
			{
				Result.bSaved = true;
				Result.Notice = SavedNotice(Result.bCreated, SourceControlError);
				return Result;
			}
			Why = WhyNotWritten(Result.File, bExisted);
		}

		// Not in the file: the change holds for this session.
		AssetDoctor::FProfile& Session = SessionChanges();
		AddSessionChange(List == EProfileList::IgnoredIssues ? Session.IgnoredIssues : List == EProfileList::IgnoredAssets ? Session.IgnoredAssets : Session.ExcludedFolders, Utf8);
		Result.bCreated = false;
		Result.Notice = SessionOnly(Why);
		return Result;
	}
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::IgnoreIssue(const FString& Key)
{
	return AddToProfile(EProfileList::IgnoredIssues, Key);
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::IgnoreAsset(const FString& PackageName)
{
	return AddToProfile(EProfileList::IgnoredAssets, PackageName);
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::ExcludeFolder(const FString& Folder)
{
	return AddToProfile(EProfileList::ExcludedFolders, Folder);
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::RestoreDefault()
{
	SessionChanges() = AssetDoctor::FProfile();
	FWriteResult Result;
	Result.File = GetProfilePath();
	Result.bSaved = true;
	if (!IFileManager::Get().FileExists(*Result.File))
	{
		return Result;
	}
	if (USourceControlHelpers::IsEnabled())
	{
		// Marking for delete removes the local file too. A file that is not under source control (yet) is simply deleted below.
		USourceControlHelpers::MarkFileForDelete(Result.File, true);
	}
	if (IFileManager::Get().FileExists(*Result.File) && !IFileManager::Get().Delete(*Result.File, false, true, true))
	{
		Result.bSaved = false;
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be deleted, so the project still uses it."), TEXT("删不掉 {0}，项目仍在用它。")), FText::FromString(ProfileDisplayName));
		return Result;
	}
	// The folder only held the profile; leave nothing behind when it is empty.
	IFileManager::Get().DeleteDirectory(*FPaths::GetPath(Result.File), false, false);
	return Result;
}

FAssetDoctorProfileStore::FMigrationResult FAssetDoctorProfileStore::MigrateLegacySettings()
{
	FMigrationResult Result;
	Result.ProfileFile = GetProfilePath();
	AssetDoctor::FMigration Old;
	if (IFileManager::Get().FileExists(*Result.ProfileFile) || !ReadLegacyIni(Old) || !Old.bDiffers)
	{
		return Result;
	}
	Result.LegacyFile = GetLegacyIniPath();

	const FText ProfileName = FText::FromString(ProfileDisplayName);
	FString SourceControlError;
	if (!SaveProfileFile(Result.ProfileFile, AssetDoctor::WriteProfile(Old.Profile), false, SourceControlError))
	{
		Result.bFailed = true;
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("The old project settings could not be turned into {0}: the file could not be written. They still apply for now."),
			TEXT("旧的项目设置没能转成 {0}：文件写不进去。暂时仍按旧设置检查。")), ProfileName);
		return Result;
	}
	Result.bMigrated = true;

	// What was personal in the project's file is this user's own preference from now on. Only the user who migrates gets the values.
	UAssetDoctorOneSettings* Preferences = GetMutableDefault<UAssetDoctorOneSettings>();
	if (Preferences->bNotifyOnNewAssets != Old.bNotifyOnNewAssets || Preferences->bFixRedirectorsAfterRename != Old.bFixRedirectorsAfterRename)
	{
		Preferences->bNotifyOnNewAssets = Old.bNotifyOnNewAssets;
		Preferences->bFixRedirectorsAfterRename = Old.bFixRedirectorsAfterRename;
		Preferences->SaveConfig();
	}

	Result.Notice = FText::Format(AssetDoctor::Tr(
		TEXT("The old project settings were turned into {0}, which the checks use from now on. Commit it to share it with the team. The old file is no longer read: delete it when you are done with it."),
		TEXT("旧的项目设置已转成 {0}，之后检查按它来。提交进版本控制，全队才共享。旧文件不会再被读取，用完可以删除。")), ProfileName);
	if (!SourceControlError.IsEmpty())
	{
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} Source control could not check out or add it ({1}): do that yourself before you submit."),
			TEXT("{0} 版本控制没能签出或标记添加（{1}），提交前请自己处理。")), Result.Notice, FText::FromString(SourceControlError));
	}
	return Result;
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::DeleteLegacySettings()
{
	FWriteResult Result;
	Result.File = GetLegacyIniPath();
	Result.bSaved = true;
	if (!IFileManager::Get().FileExists(*Result.File))
	{
		return Result;
	}
	if (USourceControlHelpers::IsEnabled())
	{
		USourceControlHelpers::MarkFileForDelete(Result.File, true);
	}
	if (IFileManager::Get().FileExists(*Result.File) && !IFileManager::Get().Delete(*Result.File, false, true, true))
	{
		Result.bSaved = false;
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be deleted."), TEXT("删不掉 {0}。")), FText::FromString(FPaths::GetCleanFilename(Result.File)));
	}
	return Result;
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::SaveProfile(const AssetDoctor::FProfile& Profile)
{
	FWriteResult Result;
	Result.File = GetProfilePath();
	const bool bExisted = IFileManager::Get().FileExists(*Result.File);
	Result.bCreated = !bExisted;

	FJsonNode Root;
	FText Why;
	bool bEditable = true;
	if (bExisted)
	{
		FString Text;
		FString Error;
		if (!FFileHelper::LoadFileToString(Text, *Result.File))
		{
			bEditable = false;
			Why = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be read."), TEXT("读不了 {0}。")), FText::FromString(ProfileDisplayName));
		}
		else if (!ParseTree(Text, Root, Error))
		{
			bEditable = false;
			Why = FText::Format(AssetDoctor::Tr(TEXT("{0} is not valid JSON ({1}), so it was left as it is."), TEXT("{0} 不是合法的 JSON（{1}），没有动它。")),
				FText::FromString(ProfileDisplayName), FText::FromString(Error));
		}
		else if (!AssetDoctor::ApplyProfile(Root, Profile))
		{
			bEditable = false;
			Why = FText::Format(AssetDoctor::Tr(TEXT("{0} is not a JSON object, so it was left as it is."), TEXT("{0} 不是 JSON 对象，没有动它。")), FText::FromString(ProfileDisplayName));
		}
	}
	else
	{
		Root = AssetDoctor::WriteProfile(Profile);
	}

	if (bEditable)
	{
		FString SourceControlError;
		if (SaveProfileFile(Result.File, Root, bExisted, SourceControlError))
		{
			// What "Ignore" held back for this session is part of the profile that was just written.
			SessionChanges() = AssetDoctor::FProfile();
			Result.bSaved = true;
			Result.Notice = SavedNotice(Result.bCreated, SourceControlError);
			return Result;
		}
		Why = WhyNotWritten(Result.File, bExisted);
	}
	Result.bCreated = false;
	Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("Not saved: {0}"), TEXT("没有保存：{0}")), Why);
	return Result;
}

const std::vector<AssetDoctor::FNameRow>& FAssetDoctorProfileStore::BuiltInNameRows()
{
	return AssetDoctor::DefaultNameRows();
}

AssetDoctor::FProfile FAssetDoctorProfileStore::Load()
{
	return LoadWithInfo().Profile;
}

std::vector<AssetDoctor::TRule<TCHAR>> FAssetDoctorProfileStore::GetNameRules(const AssetDoctor::FStandardPlan& Naming)
{
	// "Epic official" is not built yet: it falls back to the built-in Epic + Allar table, like the scheme it is a variant of.
	const std::vector<AssetDoctor::FNameRow>& Rows = Naming.IsCustom("scheme") ? Naming.NameTable() : AssetDoctor::DefaultNameRows();

	std::vector<AssetDoctor::TRule<TCHAR>> Rules;
	for (const AssetDoctor::FNameRow& Row : Rows)
	{
		auto ToCore = [](const std::string& In) { const FString Text = FromUtf8(In); return std::basic_string<TCHAR>(*Text, Text.Len()); };
		Rules.push_back({ ToCore(Row.AssetClass), ToCore(Row.ParentClass), ToCore(Row.Prefix), ToCore(Row.Suffix) });
	}
	return Rules;
}
