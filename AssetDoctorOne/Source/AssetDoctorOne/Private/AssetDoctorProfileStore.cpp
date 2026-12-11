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
	using AssetDoctor::FJsonNode;
	using AssetDoctor::FromUtf8;
	using AssetDoctor::ToUtf8;

	const TCHAR* const ProfileDisplayName = TEXT("Config/AssetDoctorOne/Profile.json");
	const TCHAR* const LegacyDisplayName = TEXT("Config/DefaultAssetDoctorOne.ini");

	/** The engine's JSON tree as the plain nodes the Core reader takes. */
	FJsonNode ToNode(const TSharedPtr<FJsonValue>& Value)
	{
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

	/** The text as a plain JSON tree, members in the order they stand in the text. False: not JSON, Error says why. */
	bool ParseTree(const FString& Text, FJsonNode& Out, FString& Error)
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

	/** The file is not used: the built-in default applies, and the reason is the one problem. */
	void SetUnreadable(FAssetDoctorProfileStore::FLoaded& Loaded, const FString& Shown, const std::string& English, const std::string& Chinese)
	{
		Loaded.bUnreadable = true;
		Loaded.Profile = AssetDoctor::DefaultProfile();
		Loaded.Problems.Add(Shown);
		Loaded.Details.push_back({ AssetDoctor::EProfileProblem::InvalidValue, std::string(), English, Chinese });
	}

	/** The JSON tree of an existing profile file, to edit. False: it cannot be edited, Why says so in the editor's language. */
	bool ReadTreeToEdit(const FString& File, FJsonNode& Root, FText& Why)
	{
		FString Text;
		FString Error;
		if (!FFileHelper::LoadFileToString(Text, *File))
		{
			Why = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be read."), TEXT("读不了 {0}。")), FText::FromString(ProfileDisplayName));
			return false;
		}
		if (!ParseTree(Text, Root, Error) || !Root.IsObject())
		{
			Why = FText::Format(AssetDoctor::Tr(TEXT("{0} is not a valid JSON object ({1}), so it was left as it is."), TEXT("{0} 不是合法的 JSON 对象（{1}），没有动它。")),
				FText::FromString(ProfileDisplayName), FText::FromString(Error));
			return false;
		}
		return true;
	}

	/**
	 * Writes a file the team shares (the profile, the old settings file). A file under source control is checked out first, a new file is
	 * marked for add once it exists. False: the file could not be written. SourceControlError says why the check-out or add failed, when it
	 * did; the file is written anyway.
	 */
	bool WriteTeamFile(const FString& File, const FString& Text, FString& SourceControlError)
	{
		const bool bExisted = IFileManager::Get().FileExists(*File);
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
		if (!FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return false;
		}
		if (!bExisted)
		{
			CheckOutOrAdd(); // a new file can only be added once it exists
		}
		return true;
	}

	bool WriteProfileTree(const FString& File, const FJsonNode& Root, FString& SourceControlError)
	{
		return WriteTeamFile(File, FromUtf8(AssetDoctor::ToProfileText(Root)), SourceControlError);
	}

	/** Deletes a file the team shares (marked for delete under source control). True: it is gone, or was never there. */
	bool DeleteTeamFile(const FString& File)
	{
		if (!IFileManager::Get().FileExists(*File))
		{
			return true;
		}
		if (USourceControlHelpers::IsEnabled())
		{
			// Marking for delete removes the local file too. A file that is not under source control (yet) is simply deleted below.
			USourceControlHelpers::MarkFileForDelete(File, true);
		}
		return !IFileManager::Get().FileExists(*File) || IFileManager::Get().Delete(*File, false, true, true);
	}

	/** The old project settings file, read as the migration reads it. False: there is no such file. */
	bool ReadLegacyIni(FString& Text, AssetDoctor::FMigration& Out)
	{
		const FString File = FAssetDoctorProfileStore::GetLegacyIniPath();
		if (!IFileManager::Get().FileExists(*File) || !FFileHelper::LoadFileToString(Text, *File))
		{
			return false;
		}
		Out = AssetDoctor::MigrateLegacyIni(ToUtf8(Text));
		return true;
	}

	/** The old settings would decide the checks if there were no profile file: never migrated, and not just the defaults. */
	bool LegacyIniApplies(FString& Text, AssetDoctor::FMigration& Out)
	{
		return ReadLegacyIni(Text, Out) && Out.bFound && Out.bDiffers && !Out.bAlreadyMigrated;
	}

	/**
	 * Marks the old settings file as migrated, so nothing reads it again (Core/LegacyIni.h MarkLegacyIniMigrated). False: it could not be
	 * written, Why says so. SourceControlError: it is marked, but check-out or add failed.
	 */
	bool MarkLegacyIni(const FString& Text, FText& Why, FString& SourceControlError)
	{
		const FString File = FAssetDoctorProfileStore::GetLegacyIniPath();
		if (WriteTeamFile(File, FromUtf8(AssetDoctor::MarkLegacyIniMigrated(ToUtf8(Text))), SourceControlError))
		{
			return true;
		}
		Why = IFileManager::Get().IsReadOnly(*File)
			? FText::Format(AssetDoctor::Tr(TEXT("{0} is read-only"), TEXT("{0} 是只读的")), FText::FromString(LegacyDisplayName))
			: FText::Format(AssetDoctor::Tr(TEXT("{0} could not be written"), TEXT("写不进 {0}")), FText::FromString(LegacyDisplayName));
		return false;
	}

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

FString FAssetDoctorProfileStore::GetProfilePath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir() / TEXT("AssetDoctorOne") / TEXT("Profile.json"));
}

FString FAssetDoctorProfileStore::GetLegacyIniPath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir() / TEXT("DefaultAssetDoctorOne.ini"));
}

FString FAssetDoctorProfileStore::ResolveFile(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return Path;
	}
	return FPaths::ConvertRelativePathToFull(FPaths::IsRelative(Path) ? FPaths::ProjectDir() / Path : Path);
}

FAssetDoctorProfileStore::FLoaded FAssetDoctorProfileStore::LoadFile(const FString& File)
{
	FLoaded Loaded;
	Loaded.File = File;
	FString Text;
	FJsonNode Root;
	FString Error;
	if (!IFileManager::Get().FileExists(*File))
	{
		SetUnreadable(Loaded, AssetDoctor::Tr(TEXT("The file does not exist."), TEXT("文件不存在。")).ToString(), "The file does not exist.", "文件不存在。");
	}
	else if (!FFileHelper::LoadFileToString(Text, *File))
	{
		SetUnreadable(Loaded, AssetDoctor::Tr(TEXT("The file could not be read."), TEXT("读不了这个文件。")).ToString(), "The file could not be read.", "读不了这个文件。");
	}
	else if (!ParseTree(Text, Root, Error))
	{
		SetUnreadable(Loaded, Error, ToUtf8(Error), ToUtf8(Error));
	}
	else
	{
		AssetDoctor::FProfileRead Read = AssetDoctor::ReadProfile(Root);
		Loaded.Profile = MoveTemp(Read.Profile);
		for (const AssetDoctor::FProfileProblem& Problem : Read.Problems)
		{
			Loaded.Problems.Add(ProblemText(Problem));
			Loaded.Details.push_back(Problem);
		}
		// A root that is not an object is reported by the reader and read as the default: it is as unusable as text that is not JSON.
		Loaded.bUnreadable = !Root.IsObject();
	}
	return Loaded;
}

TOptional<FAssetDoctorProfileStore::FLoaded> FAssetDoctorProfileStore::LoadForCheck(const FString& Given)
{
	const FString File = Given.IsEmpty() ? GetProfilePath() : ResolveFile(Given);
	if (Given.IsEmpty() && !IFileManager::Get().FileExists(*File))
	{
		return TOptional<FLoaded>();
	}
	return LoadFile(File);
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
	const FString File = GetProfilePath();
	if (IFileManager::Get().FileExists(*File))
	{
		// Once the project has a profile file, the old settings file is out of the picture, even when this file cannot be read.
		Loaded = LoadFile(File);
	}
	else
	{
		Loaded.Profile = AssetDoctor::DefaultProfile();
		FString Text;
		AssetDoctor::FMigration Old;
		if (LegacyIniApplies(Text, Old))
		{
			Loaded.Profile = MoveTemp(Old.Profile);
			Loaded.LegacyIni = GetLegacyIniPath();
		}
	}
	AddSessionChanges(Loaded.Profile);
	return Loaded;
}

namespace
{
	enum class EProfileList
	{
		IgnoredIssues,
		IgnoredAssets,
		ExcludedFolders,
	};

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
	 * Edits the project's own profile file, whatever file a scan was given: Edit changes the tree, false = the file cannot take it (Why
	 * says so). A project without a file starts from the whole profile it is checked with. Holds back nothing; the caller decides what a
	 * failed write means.
	 */
	template <typename FEdit>
	FAssetDoctorProfileStore::FWriteResult EditProfileFile(FText& Why, FEdit Edit)
	{
		FAssetDoctorProfileStore::FWriteResult Result;
		Result.File = FAssetDoctorProfileStore::GetProfilePath();
		const bool bExisted = IFileManager::Get().FileExists(*Result.File);
		Result.bCreated = !bExisted;

		FJsonNode Root = FJsonNode::Object({});
		if ((bExisted && !ReadTreeToEdit(Result.File, Root, Why)) || !Edit(Root, bExisted, Why))
		{
			Result.bCreated = false;
			return Result;
		}
		FString SourceControlError;
		if (!WriteProfileTree(Result.File, Root, SourceControlError))
		{
			Why = WhyNotWritten(Result.File, bExisted);
			Result.bCreated = false;
			return Result;
		}
		Result.bSaved = true;
		Result.Notice = SavedNotice(Result.bCreated, SourceControlError);
		return Result;
	}

	FAssetDoctorProfileStore::FWriteResult AddToProfile(EProfileList List, const FString& Item)
	{
		const std::string Utf8 = ToUtf8(Item);
		FText Why;
		FAssetDoctorProfileStore::FWriteResult Result = EditProfileFile(Why, [&](FJsonNode& Root, bool bExisted, FText& OutWhy)
		{
			if (!bExisted)
			{
				Root = AssetDoctor::WriteProfile(FAssetDoctorProfileStore::LoadWithInfo().Profile);
			}
			if (!AddToTree(Root, List, Utf8))
			{
				OutWhy = FText::Format(AssetDoctor::Tr(TEXT("{0} holds a field that should be a list and is not, so it was left as it is."), TEXT("{0} 里有本该是列表的字段不是列表，没有动它。")),
					FText::FromString(ProfileDisplayName));
				return false;
			}
			return true;
		});
		if (!Result.bSaved)
		{
			// Not in the file: the change holds for this session.
			AssetDoctor::FProfile& Session = SessionChanges();
			AddSessionChange(List == EProfileList::IgnoredIssues ? Session.IgnoredIssues : List == EProfileList::IgnoredAssets ? Session.IgnoredAssets : Session.ExcludedFolders, Utf8);
			Result.Notice = SessionOnly(Why);
		}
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

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::SaveProfile(const AssetDoctor::FProfile& Profile)
{
	FText Why;
	FWriteResult Result = EditProfileFile(Why, [&Profile](FJsonNode& Root, bool, FText&)
	{
		return AssetDoctor::ApplyProfile(Root, Profile); // the root is an object here, so this always takes
	});
	if (Result.bSaved)
	{
		// What "Ignore" held back for this session is part of the profile that was just written.
		SessionChanges() = AssetDoctor::FProfile();
	}
	else
	{
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("Not saved: {0}"), TEXT("没有保存：{0}")), Why);
	}
	return Result;
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::RestoreDefault()
{
	FWriteResult Result;
	Result.File = GetProfilePath();
	const FText ProfileName = FText::FromString(ProfileDisplayName);

	// Without the profile file, old settings that were never marked as migrated would decide the checks: mark them first.
	FString LegacyText;
	AssetDoctor::FMigration Old;
	FString SourceControlError;
	if (LegacyIniApplies(LegacyText, Old))
	{
		FText Why;
		if (!MarkLegacyIni(LegacyText, Why, SourceControlError))
		{
			Result.Notice = FText::Format(AssetDoctor::Tr(
				TEXT("Defaults not restored: {0}, and without {1} its old settings would apply again instead of the built-in defaults. Make it writable or delete it, then try again."),
				TEXT("没有恢复默认：{0}，删掉 {1} 后它里面的旧设置会重新生效，而不是插件内置默认。把它改成可写或删掉后再试。")), Why, ProfileName);
			return Result;
		}
	}

	SessionChanges() = AssetDoctor::FProfile();
	if (!DeleteTeamFile(Result.File))
	{
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be deleted, so the project still uses it."), TEXT("删不掉 {0}，项目仍在用它。")), ProfileName);
		return Result;
	}
	// The folder only held the profile; leave nothing behind when it is empty.
	IFileManager::Get().DeleteDirectory(*FPaths::GetPath(Result.File), false, false);
	Result.bSaved = true;
	if (!SourceControlError.IsEmpty())
	{
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} is marked as migrated so it stays unread, but source control could not check it out ({1}). Submit that change yourself."),
			TEXT("{0} 已标记为“已迁移”，不会再被读取，但版本控制没能签出它（{1}）。请自己提交这处改动。")), FText::FromString(LegacyDisplayName), FText::FromString(SourceControlError));
	}
	return Result;
}

FAssetDoctorProfileStore::FMigrationResult FAssetDoctorProfileStore::MigrateLegacySettings()
{
	FMigrationResult Result;
	Result.ProfileFile = GetProfilePath();
	FString LegacyText;
	AssetDoctor::FMigration Old;
	if (IFileManager::Get().FileExists(*Result.ProfileFile) || !LegacyIniApplies(LegacyText, Old))
	{
		return Result;
	}
	Result.LegacyFile = GetLegacyIniPath();

	const FText ProfileName = FText::FromString(ProfileDisplayName);
	const FText LegacyName = FText::FromString(LegacyDisplayName);
	FString SourceControlError;
	if (!WriteProfileTree(Result.ProfileFile, AssetDoctor::WriteProfile(Old.Profile), SourceControlError))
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

	// The old file says it was migrated, for everyone who gets it from source control: nothing reads it again, even without the profile file.
	FText MarkWhy;
	FString MarkSourceControlError;
	const bool bMarked = MarkLegacyIni(LegacyText, MarkWhy, MarkSourceControlError);

	Result.Notice = bMarked
		? FText::Format(AssetDoctor::Tr(
			TEXT("The old project settings were turned into {0}, which the checks use from now on. {1} is marked as migrated and no longer read. Commit both files to share this with the team; delete the old one when you are done with it."),
			TEXT("旧的项目设置已转成 {0}，之后检查按它来。{1} 已标记为“已迁移”，不会再被读取。两个文件都提交进版本控制，全队才共享；旧文件用完可以删除。")), ProfileName, LegacyName)
		: FText::Format(AssetDoctor::Tr(
			TEXT("The old project settings were turned into {0}, which the checks use from now on. Commit it to share it with the team. {1} could not be marked as migrated ({2}): it is not read while {0} exists, but would apply again if {0} were deleted, so delete it."),
			TEXT("旧的项目设置已转成 {0}，之后检查按它来。提交进版本控制，全队才共享。{1} 没能标记为“已迁移”（{2}）：有 {0} 时不会读它，但 {0} 被删后它会重新生效，请删掉它。")), ProfileName, LegacyName, MarkWhy);
	for (const FString& Error : { SourceControlError, MarkSourceControlError })
	{
		if (!Error.IsEmpty())
		{
			Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} Source control could not check out or add a file ({1}): do that yourself before you submit."),
				TEXT("{0} 版本控制没能签出或标记添加文件（{1}），提交前请自己处理。")), Result.Notice, FText::FromString(Error));
		}
	}
	return Result;
}

FAssetDoctorProfileStore::FWriteResult FAssetDoctorProfileStore::DeleteLegacySettings()
{
	FWriteResult Result;
	Result.File = GetLegacyIniPath();
	Result.bSaved = DeleteTeamFile(Result.File);
	if (!Result.bSaved)
	{
		Result.Notice = FText::Format(AssetDoctor::Tr(TEXT("{0} could not be deleted."), TEXT("删不掉 {0}。")), FText::FromString(FPaths::GetCleanFilename(Result.File)));
	}
	return Result;
}

std::vector<AssetDoctor::TRule<TCHAR>> FAssetDoctorProfileStore::GetNameRules(const AssetDoctor::FStandardPlan& Naming)
{
	std::vector<AssetDoctor::TRule<TCHAR>> Rules;
	for (const AssetDoctor::FNameRow& Row : AssetDoctor::NameRowsOf(Naming))
	{
		auto ToCore = [](const std::string& In) { const FString Text = FromUtf8(In); return std::basic_string<TCHAR>(*Text, Text.Len()); };
		Rules.push_back({ ToCore(Row.AssetClass), ToCore(Row.ParentClass), ToCore(Row.Prefix), ToCore(Row.Suffix) });
	}
	return Rules;
}
