// Copyright Bullet.S. MIT License.
// Editor: Tools > Session Frontend > Automation > AssetDoctorOne. Headless: UnrealEditor-Cmd P.uproject -ExecCmds="Automation RunTests AssetDoctorOne.Panel; Quit" -nullrhi

#include "CoreMinimal.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorText.h"
#include "Core/NamingTable.h"
#include "Core/ProfileEdit.h"
#include "Core/ProfileWriter.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "SAssetDoctorPanel.h"
#include "SAssetDoctorRulesPage.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontCache.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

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

	/** Every text block on screen under Root, skipping what is collapsed or hidden. */
	void CollectTexts(const TSharedRef<SWidget>& Root, TArray<TSharedRef<STextBlock>>& Out)
	{
		if (Root->GetType() == FName(TEXT("STextBlock")))
		{
			Out.Add(StaticCastSharedRef<STextBlock>(Root));
		}
		FChildren* Children = Root->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const TSharedRef<SWidget> Child = Children->GetChildAt(Index);
			if (Child->GetVisibility().IsVisible())
			{
				CollectTexts(Child, Out);
			}
		}
	}

	/** The button (SButton) that holds a text block with exactly this text, or null. */
	TSharedPtr<SButton> FindButtonWithText(const TSharedRef<SWidget>& Root, const FString& Text)
	{
		TArray<TSharedRef<STextBlock>> Texts;
		CollectTexts(Root, Texts);
		for (const TSharedRef<STextBlock>& Each : Texts)
		{
			if (Each->GetText().ToString() != Text)
			{
				continue;
			}
			for (TSharedPtr<SWidget> Parent = Each->GetParentWidget(); Parent.IsValid(); Parent = Parent->GetParentWidget())
			{
				if (Parent->GetType() == FName(TEXT("SButton")))
				{
					return StaticCastSharedPtr<SButton>(Parent);
				}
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

		// Every standard is selected in turn, then the two other panes: the controls of each are made from its description.
		for (int32 Index = 0; Index < int32(Page->GetProfile().Entries.size()); ++Index)
		{
			Page->SelectEntry(Index);
			TestEqual(TEXT("the selected entry is the one asked for"), Page->GetSelectedEntry(), Index);
			Page->RebuildNow();
		}
		Page->SelectEntry(1000);
		TestEqual(TEXT("an index outside the profile changes nothing"), Page->GetSelectedEntry(), int32(Page->GetProfile().Entries.size()) - 1);
		Page->SelectStandard(TEXT("Texture"));
		TestEqual(TEXT("a standard opens on its everything entry"), int32(IndexOfStandard(Page->GetProfile(), "Texture")), Page->GetSelectedEntry());
		Page->SelectExcludedFolders();
		Page->RebuildNow();
		TestEqual(TEXT("the excluded folders pane has no entry selected"), Page->GetSelectedEntry(), int32(INDEX_NONE));
		Page->SelectMore();
		Page->RebuildNow();
		TestFalse(TEXT("selecting writes nothing"), IFileManager::Get().FileExists(*File));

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
			ChooseCustom(Profile.Entries[Naming], *CatalogDetail::FindParam("Naming", "scheme"), EpicAllarNameRows());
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

		// Every entry open again with the custom values: the boxes and the table are made, and the added row has its tab.
		for (int32 Index = 0; Index < int32(Page->GetProfile().Entries.size()); ++Index)
		{
			Page->SelectEntry(Index);
			Page->RebuildNow();
		}
		const int32 UiRow = int32(Page->GetProfile().Entries.size()) - 1;
		Page->SelectEntry(UiRow);
		TestEqual(TEXT("the scoped row is selected"), Page->GetSelectedEntry(), UiRow);
		Page->Edit([&](FProfile& Profile) { Profile.Entries[std::size_t(UiRow)].bEnabled = false; });
		TestEqual(TEXT("an edit keeps the selection"), Page->GetSelectedEntry(), UiRow);
		Page->RebuildNow();
		Page->Edit([&](FProfile& Profile) { Profile.Entries[std::size_t(UiRow)].bEnabled = true; });

		// Rows go, and the file keeps what the page does not know.
		FString Text;
		FFileHelper::LoadFileToString(Text, *File);
		Text = Text.Replace(TEXT("\"version\": 1,"), TEXT("\"version\": 1,\n  \"comment\": [\"kept\"],"));
		FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		Page->Reload();
		Page->Edit([&](FProfile& Profile) { RemoveEntry(Profile, Profile.Entries.size() - 1); });
		TestEqual(TEXT("removing the selected row falls back to the standard's everything entry"), Page->GetSelectedEntry(), int32(IndexOfStandard(Page->GetProfile(), "Texture")));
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

// What the rules page shows, in both languages, with every standard and the two other panes selected in turn: no character the
// editor font cannot draw (it would show as a box), the parameter in force says when it is the default, a naming-table row
// for a Blueprint with a parent class says which parent, and the severity dropdowns of a standard keep one width.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAssetDoctorRulesPageTextTest, "AssetDoctorOne.Panel.RulesPageText", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAssetDoctorRulesPageTextTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		AddWarning(TEXT("Slate is not running, so the rules page was not built."));
		return true;
	}
	using namespace AssetDoctor;
	const FString File = FAssetDoctorProfileStore::GetProfilePath();
	const TSharedRef<FSlateFontCache> Fonts = FSlateApplication::Get().GetRenderer()->GetFontCache();
	// The page's texts all use the editor's default font family (STextBlock::GetFont is private in UE 5.1).
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 10);
	const FString Language = FInternationalization::Get().GetCurrentLanguage()->GetName();

	for (const TCHAR* Culture : { TEXT("en"), TEXT("zh-Hans") })
	{
		FInternationalization::Get().SetCurrentLanguage(Culture);
		const bool bChinese = IsChinese();
		IFileManager::Get().Delete(*File, false, true, true);
		const TSharedRef<SAssetDoctorRulesPage> Page = SNew(SAssetDoctorRulesPage);
		Page->Edit([&](FProfile& Profile)
		{
			const std::size_t Naming = IndexOfStandard(Profile, "Naming");
			ChooseCustom(Profile.Entries[Naming], *CatalogDetail::FindParam("Naming", "scheme"), SchemeNameRows("EpicAllar"));
			// A row for UI textures (its tab and its scope line), and a standard whose "everything" row is gone.
			AddEntry(Profile, "Texture", { "/Game/UI" }, { "/Script/Engine.Texture2D" });
			RemoveEntry(Profile, IndexOfStandard(Profile, "Location"));
		});

		TSet<FString> Missing;
		TSet<FString> Shown;
		auto Collect = [&]()
		{
			Page->RebuildNow();
			TArray<TSharedRef<STextBlock>> Texts;
			CollectTexts(Page, Texts);
			for (const TSharedRef<STextBlock>& Text : Texts)
			{
				const FString String = Text->GetText().ToString();
				Shown.Add(String);
				for (const TCHAR Char : String)
				{
					float Scale = 1.f;
					if (Char >= 0x20 && !Fonts->CanLoadCodepoint(Fonts->GetFontDataForCodepoint(Font, UTF32CHAR(Char), Scale), UTF32CHAR(Char)))
					{
						Missing.Add(FString::Printf(TEXT("U+%04X in \"%s\""), int32(Char), *String));
					}
				}
			}
		};
		for (const FStandard& Standard : GetStandards())
		{
			Page->SelectStandard(FString(FromUtf8(Standard.Id)));
			Collect();
		}
		for (int32 Index = 0; Index < int32(Page->GetProfile().Entries.size()); ++Index)
		{
			Page->SelectEntry(Index);
			Collect();
		}
		// The strip that adds a row, opened the way its link is clicked.
		Page->SelectStandard(TEXT("Texture"));
		Page->RebuildNow();
		const TSharedPtr<SButton> AddLink = FindButtonWithText(Page, bChinese ? TEXT("+ 单独设置") : TEXT("+ Add override"));
		TestTrue(FString::Printf(TEXT("%s: the page has a link that adds a row for a folder or type"), Culture), AddLink.IsValid());
		if (AddLink.IsValid())
		{
			AddLink->SimulateClick();
			Collect();
			TestTrue(FString::Printf(TEXT("%s: the strip asks where the row applies"), Culture), Shown.Contains(bChinese ? TEXT("全部资产（选文件夹或类型来缩小范围）") : TEXT("Everything (pick folders or types to narrow it down)")));
		}
		Page->SelectExcludedFolders();
		Collect();
		Page->SelectMore();
		Collect();
		for (const FString& Each : Missing)
		{
			AddError(FString::Printf(TEXT("%s: the editor font cannot draw %s"), Culture, *Each));
		}
		TestTrue(FString::Printf(TEXT("%s: the largest texture size in force is marked as the default"), Culture), Shown.Contains(bChinese ? TEXT("8192（默认）") : TEXT("8192 (default)")));
		TestTrue(FString::Printf(TEXT("%s: a Blueprint row of the naming table names its parent class"), Culture), Shown.Contains(bChinese ? TEXT("Blueprint，父类 ActorComponent") : TEXT("Blueprint, parent ActorComponent")));
		TestTrue(FString::Printf(TEXT("%s: the scoped row has its own tab"), Culture), Shown.Contains(TEXT("/Game/UI · Texture2D")));
		TestTrue(FString::Printf(TEXT("%s: a standard without its row says it uses the built-in defaults"), Culture),
			Shown.Contains(bChinese ? TEXT("这个规范没有“全部资产”这一条，使用内置默认。") : TEXT("This standard has no row for everything, so it uses the built-in defaults.")));

		// The severity dropdowns of a standard's rules line up: each keeps one width whatever it shows (a rule that is off says so).
		Page->SelectStandard(TEXT("Texture"));
		Page->RebuildNow();
		Page->SlatePrepass(1.f);
		const TSet<FString> LevelTexts = bChinese
			? TSet<FString>{ TEXT("错误"), TEXT("警告"), TEXT("提示"), TEXT("错误（默认）"), TEXT("警告（默认）"), TEXT("提示（默认）"), TEXT("关") }
			: TSet<FString>{ TEXT("Error"), TEXT("Warning"), TEXT("Info"), TEXT("Error (default)"), TEXT("Warning (default)"), TEXT("Info (default)"), TEXT("Off") };
		TArray<TSharedRef<STextBlock>> Texts;
		CollectTexts(Page, Texts);
		TSet<int32> Widths;
		int32 Dropdowns = 0;
		for (const TSharedRef<STextBlock>& Text : Texts)
		{
			if (!LevelTexts.Contains(Text->GetText().ToString()))
			{
				continue;
			}
			TSharedPtr<SWidget> Widget = Text->GetParentWidget();
			while (Widget.IsValid() && Widget->GetType() != FName(TEXT("SComboButton")))
			{
				Widget = Widget->GetParentWidget();
			}
			// The box around the dropdown is what takes up room in the row.
			const TSharedPtr<SWidget> Holder = Widget.IsValid() ? Widget->GetParentWidget() : nullptr;
			if (Holder.IsValid())
			{
				++Dropdowns;
				Widths.Add(FMath::RoundToInt(Holder->GetDesiredSize().X));
			}
		}
		TestEqual(FString::Printf(TEXT("%s: every rule of Texture has a severity dropdown"), Culture), Dropdowns, 5);
		TestEqual(FString::Printf(TEXT("%s: the severity dropdowns all have one width"), Culture), Widths.Num(), 1);
	}

	FInternationalization::Get().SetCurrentLanguage(Language);
	IFileManager::Get().Delete(*File, false, true, true);
	return true;
}

#endif
