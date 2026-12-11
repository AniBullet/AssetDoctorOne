// Copyright Bullet.S. MIT License.
// Editor: Tools > Session Frontend > Automation > AssetDoctorOne. Headless: UnrealEditor-Cmd P.uproject -ExecCmds="Automation RunTests AssetDoctorOne.Panel; Quit" -nullrhi

#include "CoreMinimal.h"
#include "AssetDoctorProfileStore.h"
#include "Core/ProfileEdit.h"
#include "Core/ProfileWriter.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "SAssetDoctorPanel.h"
#include "SAssetDoctorRulesPage.h"
#include "Framework/Application/SlateApplication.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PanelTestLocal
{
	std::size_t IndexOfStandard(const AssetDoctor::FProfile& Profile, const char* Standard)
	{
		for (std::size_t Index = 0; Index < Profile.Entries.size(); ++Index)
		{
			if (Profile.Entries[Index].Standard == Standard)
			{
				return Index;
			}
		}
		return std::size_t(-1);
	}

	const AssetDoctor::FRule* FindRule(const char* RuleId)
	{
		for (const AssetDoctor::FRule& Rule : AssetDoctor::FindStandard(AssetDoctor::StandardIdOfRule(RuleId))->Rules)
		{
			if (std::string(Rule.Id) == RuleId)
			{
				return &Rule;
			}
		}
		return nullptr;
	}
}

using namespace PanelTestLocal;

// The rules page builds with every row open, saves each edit to Config/AssetDoctorOne/Profile.json, keeps what it does not know,
// and goes back to "no file" on restore. The widgets are built for real, so a control that cannot be made fails here.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAssetDoctorRulesPageTest, "AssetDoctorOne.Panel.RulesPage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAssetDoctorRulesPageTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddWarning(TEXT("Slate is not running, so the rules page was not built."));
		return true;
	}
	using namespace AssetDoctor;
	const FString File = FAssetDoctorProfileStore::GetProfilePath();
	IFileManager::Get().Delete(*File, false, true, true);

	{
		const TSharedRef<SAssetDoctorRulesPage> Page = SNew(SAssetDoctorRulesPage);
		TestFalse(TEXT("no file at first"), Page->HasFile());
		TestEqual(TEXT("one row per standard"), int32(Page->GetProfile().Entries.size()), int32(GetStandards().size()));
		AddInfo(FString::Printf(TEXT("rules page built with %d rows"), int32(Page->GetProfile().Entries.size())));

		// Every row opens: the editor of each standard is made from its description.
		for (int32 Index = 0; Index < int32(Page->GetProfile().Entries.size()); ++Index)
		{
			Page->Expand(Index);
			Page->RebuildNow();
		}
		TestFalse(TEXT("opening rows writes nothing"), IFileManager::Get().FileExists(*File));

		// One rule switched off: the file appears, it reads back clean, and the rule is off there.
		const std::size_t Texture = IndexOfStandard(Page->GetProfile(), "Texture");
		Page->Edit([&](FProfile& Profile) { SetRuleOn(Profile.Entries[Texture], *FindRule("Texture.PowerOfTwo"), false); });
		TestTrue(TEXT("first edit creates the file"), IFileManager::Get().FileExists(*File) && Page->HasFile());
		FAssetDoctorProfileStore::FLoaded Loaded = FAssetDoctorProfileStore::LoadFile(File);
		TestTrue(TEXT("the file reads back clean"), FAssetDoctorProfileStore::IsClean(Loaded));
		TestEqual(TEXT("the rule is off in the file"), int32(RuleLevelOf(Loaded.Profile.Entries[IndexOfStandard(Loaded.Profile, "Texture")], *FindRule("Texture.PowerOfTwo"))), int32(ERuleLevel::Off));
		TestEqual(TEXT("the page shows what the file says"), int32(RuleLevelOf(Page->GetProfile().Entries[Texture], *FindRule("Texture.PowerOfTwo"))), int32(ERuleLevel::Off));

		// A row for UI textures, a custom value of each kind, a custom naming table, a selector.
		Page->Edit([&](FProfile& Profile)
		{
			const std::size_t Row = AddEntry(Profile, "Texture", { "/Game/UI" }, { "/Script/Engine.Texture2D" });
			SetCustomText(Profile.Entries[Row], *CatalogDetail::FindParam("Texture", "maxSize"), "6000");
			ChooseCustom(Profile.Entries[Row], *CatalogDetail::FindParam("Texture", "suffixes"), {});
			SetCustomText(Profile.Entries[Row], *CatalogDetail::FindParam("Texture", "suffixes"), "_A, _B");
			const std::size_t Naming = IndexOfStandard(Profile, "Naming");
			ChooseCustom(Profile.Entries[Naming], *CatalogDetail::FindParam("Naming", "scheme"), FAssetDoctorProfileStore::BuiltInNameRows());
			const std::size_t Sound = IndexOfStandard(Profile, "Sound");
			ChooseCustom(Profile.Entries[Sound], *CatalogDetail::FindParam("Sound", "sampleRates"), {});
			SetCustomText(Profile.Entries[Sound], *CatalogDetail::FindParam("Sound", "sampleRates"), "32000, 48000");
		});
		Loaded = FAssetDoctorProfileStore::LoadFile(File);
		TestTrue(TEXT("everything written reads back clean"), FAssetDoctorProfileStore::IsClean(Loaded));
		const FResolver Resolver(Loaded.Profile);
		const std::vector<std::string> Chain = { "/Script/Engine.Texture2D", "/Script/Engine.Texture", "/Script/CoreUObject.Object" };
		TestEqual(TEXT("the UI row decides for UI textures"), int32(Resolver.Resolve("Texture", "/Game/UI/Icons", Chain).Number("maxSize")), 6000);
		TestEqual(TEXT("the other row decides elsewhere"), int32(Resolver.Resolve("Texture", "/Game/Env", Chain).Number("maxSize")), 8192);
		TestTrue(TEXT("custom naming table is in force"), Resolver.Resolve("Naming", "/Game", Chain).IsCustom("scheme") && Resolver.Resolve("Naming", "/Game", Chain).NameTable().size() > 3);

		// Every row open again with the custom values: the boxes and the table are made.
		for (int32 Index = 0; Index < int32(Page->GetProfile().Entries.size()); ++Index)
		{
			Page->Expand(Index);
			Page->RebuildNow();
		}

		// Rows go, and the file keeps what the page does not know.
		FString Text;
		FFileHelper::LoadFileToString(Text, *File);
		Text = Text.Replace(TEXT("\"version\": 1,"), TEXT("\"version\": 1,\n  \"comment\": [\"kept\"],"));
		FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		Page->Reload();
		Page->Edit([&](FProfile& Profile) { RemoveEntry(Profile, Profile.Entries.size() - 1); });
		FFileHelper::LoadFileToString(Text, *File);
		TestTrue(TEXT("a member the plugin does not know stays in the file"), Text.Contains(TEXT("\"comment\"")) && Text.Contains(TEXT("kept")));
		TestFalse(TEXT("the removed row is gone"), Text.Contains(TEXT("\"maxSize\": 6000")));

		// A file that is not JSON is shown, not edited, and the page says so.
		FFileHelper::SaveStringToFile(TEXT("{ nope"), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		Page->Reload();
		Page->RebuildNow();
		TestTrue(TEXT("a broken file is read-only"), Page->IsReadOnly());
		Page->Edit([&](FProfile& Profile) { Profile.Entries.clear(); });
		FString After;
		FFileHelper::LoadFileToString(After, *File);
		TestEqual(TEXT("an edit does not touch a broken file"), After, FString(TEXT("{ nope")));

		// Back to the defaults.
		TestTrue(TEXT("restore deletes the file"), FAssetDoctorProfileStore::RestoreDefault().bSaved && !IFileManager::Get().FileExists(*File));
		Page->Refresh();
		Page->RebuildNow();
		TestFalse(TEXT("the page has no file again"), Page->HasFile());
		TestFalse(TEXT("and can be edited again"), Page->IsReadOnly());
	}

	// The whole tab, with its rules page, can be made.
	{
		const TSharedRef<SAssetDoctorPanel> Panel = SNew(SAssetDoctorPanel);
		TestTrue(TEXT("the panel is built"), Panel->GetType() != NAME_None);
	}
	IFileManager::Get().Delete(*File, false, true, true);
	return true;
}

#endif
