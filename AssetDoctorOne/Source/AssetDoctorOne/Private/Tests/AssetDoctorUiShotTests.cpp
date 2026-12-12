// Copyright Bullet.S. MIT License.
// Screenshots of the rules page, Chinese then English, drawn offscreen while its real handlers are driven step by step.
// .\Dev.ps1 shot, or: UnrealEditor-Cmd P.uproject -ExecCmds="Automation RunTests AssetDoctorOne.UiShot; Quit" -RenderOffscreen [-UiShotDir=D:\out]
// PNGs go to Saved/UiShot (or -UiShotDir), each with a .txt listing every text on it and its size. Skipped under -nullrhi.

#include "CoreMinimal.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorText.h"
#include "Core/ProfileEdit.h"
#include "SAssetDoctorRulesPage.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/HittestGrid.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/AppStyle.h"
#include "TextureResource.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/Text/STextBlock.h"

#if WITH_DEV_AUTOMATION_TESTS

// The folder and class pickers are popups (path tree, class viewer) that cannot be clicked from here: this does what their
// OnPicked lambdas in MakeAddStrip do with the path they hand over. A friend of the page, so its public interface stays as it is.
struct FRulesPageShotAccess
{
	static void PickFolder(SAssetDoctorRulesPage& Page, const FString& Path)
	{
		std::vector<std::string> List;
		for (const FString& Folder : Page.AddFolders)
		{
			List.push_back(AssetDoctor::ToUtf8(Folder));
		}
		if (AssetDoctor::AddSelectorItem(List, AssetDoctor::ToUtf8(Path), true))
		{
			Page.AddFolders.Add(AssetDoctor::FromUtf8(List.back()));
		}
		Page.RequestRebuild();
	}
	static void PickType(SAssetDoctorRulesPage& Page, const FString& ClassPath)
	{
		Page.AddTypes.AddUnique(ClassPath);
		Page.RequestRebuild();
	}
};

namespace UiShotLocal
{
	// Reach protected members of engine widgets without changing them.
	struct FAnchorPeek : SMenuAnchor
	{
		static FOnGetContent Get(SMenuAnchor& Anchor) { return Anchor.*(&FAnchorPeek::OnGetMenuContent); }
	};
	struct FTextBoxPeek : SEditableTextBox
	{
		/** What typing does: the box's OnTextChanged (an SSearchBox passes it on to its own). */
		static void Change(SEditableTextBox& Box, const FText& Text) { (Box.*(&FTextBoxPeek::OnEditableTextChanged))(Text); }
		static void Commit(SEditableTextBox& Box, const FText& Text) { (Box.*(&FTextBoxPeek::OnEditableTextCommitted))(Text, ETextCommit::OnEnter); }
	};

	/** The labels the flow clicks, in one language. */
	struct FLabels
	{
		const TCHAR* Culture;
		const TCHAR* Tag;
		const TCHAR* AddOverride;
		const TCHAR* Add;
		const TCHAR* RestoreButton;
		const TCHAR* RestoreConfirm;
		const TCHAR* MaxSize;
		const TCHAR* Scheme;
		const TCHAR* Custom;
		const TCHAR* Error;
		const TCHAR* PowerOfTwo;
		const TCHAR* TooBig;
		const TCHAR* EditTable;
	};

	const FLabels Chinese = { TEXT("zh-Hans"), TEXT("zh"), TEXT("+ 单独设置"), TEXT("添加"), TEXT("恢复默认"), TEXT("恢复默认"), TEXT("最大尺寸"), TEXT("方案"), TEXT("自定义…"), TEXT("错误"),
		TEXT("尺寸不是 2 的幂"), TEXT("尺寸过大"), TEXT("展开编辑") };
	const FLabels English = { TEXT("en"), TEXT("en"), TEXT("+ Add override"), TEXT("Add"), TEXT("Restore defaults"), TEXT("Restore"), TEXT("Largest size"), TEXT("Scheme"), TEXT("Custom..."), TEXT("Error"),
		TEXT("Size is not a power of two"), TEXT("Too large"), TEXT("Edit table") };

	/** Every widget under Root that is drawn (not collapsed or hidden). */
	void Collect(const TSharedRef<SWidget>& Widget, TArray<TSharedRef<SWidget>>& Out)
	{
		Out.Add(Widget);
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const TSharedRef<SWidget> Child = Children->GetChildAt(Index);
			if (Child->GetVisibility().IsVisible())
			{
				Collect(Child, Out);
			}
		}
	}

	TArray<TSharedRef<SWidget>> FindTexts(const TSharedRef<SWidget>& Root, const FString& Text)
	{
		TArray<TSharedRef<SWidget>> All;
		Collect(Root, All);
		TArray<TSharedRef<SWidget>> Found;
		for (const TSharedRef<SWidget>& Each : All)
		{
			if (Each->GetType() == FName(TEXT("STextBlock")) && StaticCastSharedRef<STextBlock>(Each)->GetText().ToString() == Text)
			{
				Found.Add(Each);
			}
		}
		return Found;
	}

	TSharedPtr<SWidget> Ancestor(const TSharedRef<SWidget>& Widget, const TArray<FName>& Types)
	{
		for (TSharedPtr<SWidget> Parent = Widget->GetParentWidget(); Parent.IsValid(); Parent = Parent->GetParentWidget())
		{
			if (Types.Contains(Parent->GetType()))
			{
				return Parent;
			}
		}
		return nullptr;
	}

	TSharedPtr<SWidget> FirstOfType(const TSharedRef<SWidget>& Root, FName Type)
	{
		TArray<TSharedRef<SWidget>> All;
		Collect(Root, All);
		for (const TSharedRef<SWidget>& Each : All)
		{
			if (Each->GetType() == Type)
			{
				return Each;
			}
		}
		return nullptr;
	}

	/** Every text on screen with its drawn size, to look for empty, cut or untranslated labels. */
	void ListTexts(const TSharedRef<SWidget>& Root, const FString& File)
	{
		TArray<TSharedRef<SWidget>> All;
		Collect(Root, All);
		TArray<FString> Lines;
		for (const TSharedRef<SWidget>& Each : All)
		{
			if (Each->GetType() == FName(TEXT("STextBlock")))
			{
				const FVector2D Size = FVector2D(Each->GetPaintSpaceGeometry().GetLocalSize());
				Lines.Add(FString::Printf(TEXT("%5.0fx%-4.0f|%s"), Size.X, Size.Y, *StaticCastSharedRef<STextBlock>(Each)->GetText().ToString().Replace(TEXT("\n"), TEXT("\\n"))));
			}
		}
		FFileHelper::SaveStringArrayToFile(Lines, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	/** The rules page in a window of its own, drawn into a render target, with clicks that go through the page's own handlers. */
	class FShooter
	{
	public:
		FShooter(FAutomationTestBase& InTest, const FString& InDir, const FLabels& InLabels)
			// Gamma applied once, by the renderer; the target is linear (CreateTargetFor(..., false)), or the colours come out washed.
			: Test(InTest), Dir(InDir), L(InLabels), Renderer(MakeUnique<FWidgetRenderer>(true, true)), Grid(MakeShared<FHittestGrid>())
		{
			Page = SNew(SAssetDoctorRulesPage);
			Window = SNew(SVirtualWindow).Size(FVector2D(1000, 700));
			// The editor's panel colour behind the page; without it the background is transparent.
			Window->SetContent(SNew(SBorder).Padding(0.f).BorderImage(FAppStyle::GetBrush("Brushes.Panel"))[ Page.ToSharedRef() ]);
		}

		/** Draws a window into a new target; returns its pixels, empty when they could not be read. */
		TArray<FColor> Draw(const TSharedRef<SWindow>& InWindow, FHittestGrid& InGrid, FVector2D Size)
		{
			UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, false);
			Target->AddToRoot();
			// A few passes: the first lays out, the next draw with the sizes it found. The page's own rebuild timer is not relied on:
			// every step calls RebuildNow.
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				Renderer->DrawWindow(Target, InGrid, InWindow, 1.f, Size, 1.f / 60.f, false);
			}
			FlushRenderingCommands();
			TArray<FColor> Pixels;
			const bool bRead = Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
			Target->RemoveFromRoot();
			if (!bRead || Pixels.Num() != int32(Size.X) * int32(Size.Y))
			{
				Pixels.Reset();
			}
			return Pixels;
		}

		bool Save(const TArray<FColor>& Drawn, FVector2D Size, const FString& Name)
		{
			if (Drawn.Num() == 0)
			{
				Test.AddError(FString::Printf(TEXT("[uishot] could not read the pixels of %s"), *Name));
				return false;
			}
			TArray<FColor> Pixels = Drawn;
			for (FColor& Pixel : Pixels)
			{
				Pixel.A = 255;
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(int32(Size.X), int32(Size.Y), TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
			const FString Path = Dir / FString::Printf(TEXT("%s_%s.png"), L.Tag, *Name);
			FFileHelper::SaveArrayToFile(Png, *Path);
			Test.AddInfo(FString::Printf(TEXT("[uishot] wrote %s"), *Path));
			return true;
		}

		/**
		 * The page as it is now, at Size; the hit-test grid then matches this picture. bRebuild = false keeps the widgets as they are,
		 * for a state the page does not keep (text typed into a box and not committed).
		 */
		bool Shot(const FString& Name, FVector2D Size, bool bRebuild = true)
		{
			if (bRebuild)
			{
				Page->RebuildNow();
			}
			LastSize = Size;
			const TArray<FColor> Pixels = Draw(Window.ToSharedRef(), *Grid, Size);
			if (Name == TEXT("01_texture") && Pixels.Num() > 0)
			{
				// The bottom of the first picture is empty panel: it should be the editor's panel grey, not black or washed out.
				const FColor Probe = Pixels[int32(Size.X) * (int32(Size.Y) - 10) + int32(Size.X) / 2];
				Test.AddInfo(FString::Printf(TEXT("[uishot] background %02X%02X%02X (the editor panel is 242424)"), Probe.R, Probe.G, Probe.B));
				Test.TestTrue(TEXT("[uishot] the background is the editor's panel colour"), FMath::Abs(int32(Probe.R) - 0x24) <= 4 && Probe.R == Probe.G && Probe.G == Probe.B);
			}
			ListTexts(Page.ToSharedRef(), Dir / FString::Printf(TEXT("%s_%s.txt"), L.Tag, *Name));
			return Save(Pixels, Size, Name);
		}

		/** A menu as it opens from a dropdown, drawn on its own. */
		void ShotMenu(const TSharedRef<SWidget>& Menu, const FString& Name)
		{
			const TSharedRef<SVirtualWindow> MenuWindow = SNew(SVirtualWindow).Size(FVector2D(400, 400));
			MenuWindow->SetContent(Menu);
			Menu->SlatePrepass(1.f);
			const FVector2D Desired = Menu->GetDesiredSize();
			const FVector2D Size(FMath::Max(160.0, FMath::CeilToDouble(Desired.X) + 8), FMath::Max(40.0, FMath::CeilToDouble(Desired.Y) + 8));
			FHittestGrid MenuGrid;
			Save(Draw(MenuWindow, MenuGrid, Size), Size, Name);
			ListTexts(Menu, Dir / FString::Printf(TEXT("%s_%s.txt"), L.Tag, *Name));
			MenuWindow->SetContent(SNullWidget::NullWidget);
		}

		/** Whether a click at the middle of the widget lands on it (nothing on top, inside the window). */
		bool Hittable(const TSharedRef<SWidget>& Target)
		{
			// Draw first: the last step rebuilt the page, so the grid of the last picture holds widgets that are gone. Only draw:
			// rebuilding here would replace Target too.
			Draw(Window.ToSharedRef(), *Grid, LastSize);
			const FGeometry Geometry = Target->GetPaintSpaceGeometry();
			const FVector2D Center = FVector2D(Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5f));
			for (const FWidgetAndPointer& Each : Grid->GetBubblePath(Center, 0.f, false))
			{
				if (Each.Widget == Target)
				{
					return true;
				}
			}
			return false;
		}

		/** Checks a control can be clicked as drawn, and reports it as a test error when not. */
		bool CanClick(const TSharedRef<SWidget>& Target, const FString& What)
		{
			const bool bEnabled = Target->IsEnabled();
			const bool bHit = Hittable(Target);
			Test.AddInfo(FString::Printf(TEXT("[uishot] %s: enabled %d, hittable %d"), *What, bEnabled ? 1 : 0, bHit ? 1 : 0));
			if (!bEnabled || !bHit)
			{
				Test.AddError(FString::Printf(TEXT("[uishot] %s cannot be clicked (%s)"), *What, bEnabled ? TEXT("covered or outside the window") : TEXT("disabled")));
				return false;
			}
			return true;
		}

		TSharedPtr<SWidget> Text(const FString& Label, bool bLast = false)
		{
			const TArray<TSharedRef<SWidget>> Found = FindTexts(Page.ToSharedRef(), Label);
			if (Found.Num() == 0)
			{
				Test.AddError(FString::Printf(TEXT("[uishot] no text \"%s\" on the page"), *Label));
				return nullptr;
			}
			return bLast ? Found.Last() : Found[0];
		}

		/** Clicks the button that holds the text Label (the last one when bLast), as a user would. */
		bool ClickText(const FString& Label, bool bLast = false)
		{
			const TSharedPtr<SWidget> Found = Text(Label, bLast);
			const TSharedPtr<SWidget> Button = Found.IsValid() ? Ancestor(Found.ToSharedRef(), { FName(TEXT("SButton")) }) : nullptr;
			if (!Button.IsValid())
			{
				Test.AddError(FString::Printf(TEXT("[uishot] no button for \"%s\""), *Label));
				return false;
			}
			if (!CanClick(Button.ToSharedRef(), FString::Printf(TEXT("click \"%s\""), *Label)))
			{
				return false;
			}
			StaticCastSharedPtr<SButton>(Button)->SimulateClick();
			Page->RebuildNow();
			return true;
		}

		/** Opens the first dropdown inside Scope the way its button does, draws the menu, and picks Label in it. */
		bool Pick(const TSharedPtr<SWidget>& Scope, const FString& Label, const FString& MenuShot)
		{
			const TSharedPtr<SWidget> Combo = Scope.IsValid() ? FirstOfType(Scope.ToSharedRef(), FName(TEXT("SComboButton"))) : nullptr;
			if (!Combo.IsValid())
			{
				Test.AddError(FString::Printf(TEXT("[uishot] no dropdown to pick \"%s\""), *Label));
				return false;
			}
			if (!CanClick(Combo.ToSharedRef(), FString::Printf(TEXT("dropdown for \"%s\""), *Label)))
			{
				return false;
			}
			const FOnGetContent GetMenu = FAnchorPeek::Get(*StaticCastSharedPtr<SComboButton>(Combo));
			if (!GetMenu.IsBound())
			{
				Test.AddError(TEXT("[uishot] the dropdown has no menu"));
				return false;
			}
			const TSharedRef<SWidget> Menu = GetMenu.Execute();
			ShotMenu(Menu, MenuShot);
			const TArray<TSharedRef<SWidget>> Found = FindTexts(Menu, Label);
			const TSharedPtr<SWidget> Entry = Found.Num() > 0 ? Ancestor(Found[0], { FName(TEXT("SMenuEntryButton")), FName(TEXT("SButton")) }) : nullptr;
			if (!Entry.IsValid())
			{
				Test.AddError(FString::Printf(TEXT("[uishot] the menu has no button \"%s\""), *Label));
				return false;
			}
			StaticCastSharedPtr<SButton>(Entry)->SimulateClick();
			Page->RebuildNow();
			return true;
		}

		/** The nearest widget around a label that holds a control of Type: a parameter line or a rule line. */
		TSharedPtr<SWidget> LineOf(const FString& Label, FName Type = FName(TEXT("SComboButton")))
		{
			const TSharedPtr<SWidget> Found = Text(Label);
			for (TSharedPtr<SWidget> Parent = Found.IsValid() ? Found->GetParentWidget() : nullptr; Parent.IsValid(); Parent = Parent->GetParentWidget())
			{
				if (FirstOfType(Parent.ToSharedRef(), Type).IsValid())
				{
					return Parent;
				}
			}
			return nullptr;
		}

		/** Types into the first text box of Scope (a parameter's custom value, the table filter), without committing. */
		TSharedPtr<SEditableTextBox> TypeInto(const TSharedPtr<SWidget>& Scope, FName Type, const FString& Typed)
		{
			const TSharedPtr<SWidget> Box = Scope.IsValid() ? FirstOfType(Scope.ToSharedRef(), Type) : nullptr;
			if (!Box.IsValid())
			{
				Test.AddError(FString::Printf(TEXT("[uishot] no box to type \"%s\" into"), *Typed));
				return nullptr;
			}
			const TSharedPtr<SEditableTextBox> TextBox = StaticCastSharedPtr<SEditableTextBox>(Box);
			TextBox->SetText(FText::FromString(Typed));
			FTextBoxPeek::Change(*TextBox, FText::FromString(Typed));
			return TextBox;
		}

		void Log(const FString& Step)
		{
			Test.AddInfo(FString::Printf(TEXT("[uishot] %s: file %s, notice \"%s\""), *Step,
				IFileManager::Get().FileExists(*FAssetDoctorProfileStore::GetProfilePath()) ? TEXT("present") : TEXT("absent"), *Page->GetNotice().ToString()));
		}

		FAutomationTestBase& Test;
		FString Dir;
		const FLabels& L;
		TUniquePtr<FWidgetRenderer> Renderer;
		TSharedRef<FHittestGrid> Grid;
		TSharedPtr<SAssetDoctorRulesPage> Page;
		TSharedPtr<SVirtualWindow> Window;
		FVector2D LastSize = FVector2D(1000, 700);
	};

	void RunFlow(FAutomationTestBase& Test, const FString& Dir, const FLabels& L)
	{
		const FString File = FAssetDoctorProfileStore::GetProfilePath();
		IFileManager::Get().Delete(*File, false, true, true);
		FInternationalization::Get().SetCurrentLanguage(L.Culture);
		Test.AddInfo(FString::Printf(TEXT("[uishot] language %s"), *FInternationalization::Get().GetCurrentLanguage()->GetName()));

		FShooter S(Test, Dir, L);
		S.Page->SelectStandard(TEXT("Texture"));
		S.Shot(TEXT("01_texture"), FVector2D(1000, 700));
		S.Shot(TEXT("01b_narrow"), FVector2D(640, 800));

		// A rule switched off with its tick: the level says "off".
		if (const TSharedPtr<SWidget> Title = S.Text(L.PowerOfTwo))
		{
			const TSharedPtr<SWidget> Box = Ancestor(Title.ToSharedRef(), { FName(TEXT("SCheckBox")) });
			if (Box.IsValid() && S.CanClick(Box.ToSharedRef(), TEXT("tick of the power-of-two rule")))
			{
				StaticCastSharedPtr<SCheckBox>(Box)->ToggleCheckedState();
				S.Page->RebuildNow();
			}
		}
		S.Shot(TEXT("02_rule_off"), FVector2D(1000, 700));
		S.Log(TEXT("rule off"));

		// A severity, then a parameter set to a custom value: a wrong value turns the box red and is not saved.
		S.Pick(S.LineOf(L.TooBig), L.Error, TEXT("02m_severity_menu"));
		S.Pick(S.LineOf(L.MaxSize), L.Custom, TEXT("03m_maxsize_menu"));
		S.Shot(TEXT("03_custom"), FVector2D(1000, 700));
		if (const TSharedPtr<SEditableTextBox> Box = S.TypeInto(S.LineOf(L.MaxSize, FName(TEXT("SEditableTextBox"))), FName(TEXT("SEditableTextBox")), TEXT("12x")))
		{
			S.Shot(TEXT("03b_custom_wrong"), FVector2D(1000, 700), false);
			Test.TestFalse(TEXT("[uishot] a wrong custom value turns the box red"), Box->HasError());
			FString Before;
			FFileHelper::LoadFileToString(Before, *File);
			FTextBoxPeek::Commit(*Box, FText::FromString(TEXT("12x")));
			FString After;
			FFileHelper::LoadFileToString(After, *File);
			Test.TestEqual(TEXT("[uishot] a wrong custom value is not saved"), After, Before);
		}
		S.Log(TEXT("custom"));

		// An override for UI textures.
		S.ClickText(L.AddOverride);
		FRulesPageShotAccess::PickFolder(*S.Page, TEXT("/Game/UI"));
		FRulesPageShotAccess::PickType(*S.Page, TEXT("/Script/Engine.Texture2D"));
		S.Shot(TEXT("04_add_strip"), FVector2D(1000, 700));
		S.ClickText(L.Add);
		S.Shot(TEXT("05_override_tab"), FVector2D(1000, 760));
		S.Log(TEXT("override added"));

		// Naming with a custom table: folded into one line, then opened, filtered, and seen in a narrow window.
		S.Page->SelectStandard(TEXT("Naming"));
		S.Shot(TEXT("06_naming"), FVector2D(1000, 700));
		S.Pick(S.LineOf(L.Scheme), L.Custom, TEXT("06m_scheme_menu"));
		S.Shot(TEXT("07_naming_custom"), FVector2D(1000, 700));
		S.ClickText(L.EditTable);
		S.Shot(TEXT("07b_table_open"), FVector2D(1000, 2200));
		S.TypeInto(S.Page, FName(TEXT("SSearchBox")), TEXT("texture"));
		S.Shot(TEXT("07c_table_filtered"), FVector2D(1000, 700));
		S.Shot(TEXT("07d_table_narrow"), FVector2D(640, 700));

		// A standard with no "everything" row, the excluded folders, more.
		S.Page->Edit([](AssetDoctor::FProfile& Profile)
		{
			for (std::size_t Index = 0; Index < Profile.Entries.size(); ++Index)
			{
				if (Profile.Entries[Index].Standard == "Location" && Profile.Entries[Index].Folders.empty() && Profile.Entries[Index].AssetClasses.empty())
				{
					AssetDoctor::RemoveEntry(Profile, Index);
					break;
				}
			}
		});
		S.Page->SelectStandard(TEXT("Location"));
		S.Shot(TEXT("08_no_entry"), FVector2D(1000, 500));
		S.Page->SelectExcludedFolders();
		S.Shot(TEXT("09_excluded"), FVector2D(1000, 500));
		S.Page->SelectMore();
		S.Shot(TEXT("10_more"), FVector2D(1000, 500));

		S.ClickText(L.RestoreButton);
		S.Shot(TEXT("11_restore_ask"), FVector2D(1000, 500));
		S.ClickText(L.RestoreConfirm, true);
		S.Log(TEXT("restored"));
		Test.TestFalse(TEXT("[uishot] restore removes the file"), IFileManager::Get().FileExists(*File));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAssetDoctorUiShotTest, "AssetDoctorOne.UiShot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAssetDoctorUiShotTest::RunTest(const FString& Parameters)
{
	using namespace UiShotLocal;
	if (!FSlateApplication::IsInitialized() || GUsingNullRHI)
	{
		// `Dev.ps1 test` runs every test of the plugin with -nullrhi, where nothing can be drawn.
		AddInfo(TEXT("[uishot] skipped: needs a renderer (run with -RenderOffscreen, or .\\Dev.ps1 shot)"));
		return true;
	}
	FString Dir;
	if (!FParse::Value(FCommandLine::Get(), TEXT("UiShotDir="), Dir))
	{
		Dir = FPaths::ProjectSavedDir() / TEXT("UiShot");
	}
	IFileManager::Get().MakeDirectory(*Dir, true);

	// The flow edits and deletes the project's profile: it gets it back afterwards.
	const FString File = FAssetDoctorProfileStore::GetProfilePath();
	FString Saved;
	const bool bHadFile = FFileHelper::LoadFileToString(Saved, *File);
	const FString Language = FInternationalization::Get().GetCurrentLanguage()->GetName();

	RunFlow(*this, Dir, Chinese);
	RunFlow(*this, Dir, English);

	FInternationalization::Get().SetCurrentLanguage(Language);
	IFileManager::Get().Delete(*File, false, true, true);
	if (bHadFile)
	{
		FFileHelper::SaveStringToFile(Saved, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	AddInfo(FString::Printf(TEXT("[uishot] done: %s"), *Dir));
	return true;
}

#endif
