// Copyright Bullet.S. MIT License.

#include "SAssetDoctorRulesPage.h"

#include "AssetDoctorStyle.h"
#include "AssetDoctorText.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "ClassViewerModule.h"
#include "ContentBrowserModule.h"
#include "Core/NamingTable.h"
#include "Core/ProfileWriter.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IContentBrowserSingleton.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "UObject/Class.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using AssetDoctor::FromUtf8;
using AssetDoctor::ToUtf8;
using AssetDoctor::Tr;

// A named namespace: a unity build merges this file with the panel, which has its own helpers and colors.
namespace RulesPageLocal
{
	// Flat, ChipBrush, Line, Nothing and the accents are shared with the panel.
	using namespace AssetDoctorStyle;

	const FLinearColor PageWarning = AssetDoctorStyle::Orange();
	const FLinearColor PageError = AssetDoctorStyle::Red();
	const FLinearColor PageInfo = AssetDoctorStyle::Info();
	const FLinearColor PageGood = AssetDoctorStyle::Green();

	const TCHAR* const ProfileName = TEXT("Config/AssetDoctorOne/Profile.json");

	AssetDoctor::FEntry* MutableEntryAt(AssetDoctor::FProfile& Profile, int32 Index)
	{
		return Index >= 0 && std::size_t(Index) < Profile.Entries.size() ? &Profile.Entries[std::size_t(Index)] : nullptr;
	}

	bool IsBaseEntry(const AssetDoctor::FEntry& Entry)
	{
		return Entry.Folders.empty() && Entry.AssetClasses.empty();
	}

	/** A standard whose rules all need the asset loaded runs in a deep scan only. */
	bool IsDeepStandard(const AssetDoctor::FStandard& Standard)
	{
		for (const AssetDoctor::FRule& Rule : Standard.Rules)
		{
			if (!Rule.bDeep)
			{
				return false;
			}
		}
		return !Standard.Rules.empty();
	}

	FText LevelTitle(AssetDoctor::ERuleLevel Level)
	{
		switch (Level)
		{
		case AssetDoctor::ERuleLevel::Error: return Tr(TEXT("Error"), TEXT("错误"));
		case AssetDoctor::ERuleLevel::Warning: return Tr(TEXT("Warning"), TEXT("警告"));
		default: return Tr(TEXT("Info"), TEXT("提示"));
		}
	}

	FSlateColor LevelColor(AssetDoctor::ERuleLevel Level)
	{
		switch (Level)
		{
		case AssetDoctor::ERuleLevel::Error: return PageError;
		case AssetDoctor::ERuleLevel::Warning: return PageWarning;
		case AssetDoctor::ERuleLevel::Info: return PageInfo;
		default: return FSlateColor::UseSubduedForeground();
		}
	}

	FText WithDefaultMark(const FText& Title, bool bDefault)
	{
		return bDefault ? FText::Format(Tr(TEXT("{0} (default)"), TEXT("{0}（默认）")), Title) : Title;
	}

	/** What a custom value must look like, by the kind of parameter. */
	FText CustomHint(AssetDoctor::ECustomKind Kind)
	{
		switch (Kind)
		{
		case AssetDoctor::ECustomKind::Number: return Tr(TEXT("A whole number of 1 or more"), TEXT("不小于 1 的整数"));
		case AssetDoctor::ECustomKind::Text: return Tr(TEXT("A text that is not empty"), TEXT("非空文本"));
		case AssetDoctor::ECustomKind::NumberList: return Tr(TEXT("Whole numbers separated by commas"), TEXT("整数，用逗号分隔"));
		default: return Tr(TEXT("Items separated by commas"), TEXT("用逗号分隔"));
		}
	}

	// The greys of the prototype (docs/design/ui-v2.html), so the list, the strips and the pane read apart from the panel.
	const FColor ColorNav(0x1f, 0x1f, 0x1f);
	const FColor ColorNavHover(0x26, 0x26, 0x26);
	const FColor ColorNavSelected(0x2f, 0x3b, 0x4a);
	const FColor ColorStrip(0x20, 0x20, 0x20);
	const FColor ColorLine(0x2e, 0x2e, 0x2e);
	const FColor ColorTabLine(0x38, 0x38, 0x38);
	const FColor ColorAccent(0x00, 0x70, 0xe0);

	// Spacing comes from 4 / 8 / 12 / 16 only. Rule rows are 28 high and the list's rows 30.
	constexpr float NavWidth = 200.f;
	constexpr float NavRowHeight = 30.f;
	constexpr float RuleRowHeight = 28.f;
	// A severity dropdown keeps one width whatever it says, so a column of them lines up.
	constexpr float LevelWidth = 140.f;
	constexpr float DropdownMinWidth = 160.f;

	TSharedRef<SWidget> Subdued(const FText& Text)
	{
		return SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).AutoWrapText(true).Text(Text);
	}

	/** The small bold subdued heading of a section ("Parameters", "Rules"). */
	TSharedRef<SWidget> SectionTitle(const FText& Text)
	{
		return SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Font(FAppStyle::GetFontStyle("BoldFont")).Text(Text);
	}

	/** The heading of a pane. */
	TSharedRef<SWidget> PaneTitle(const FText& Text)
	{
		return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).Text(Text);
	}

	/** A rule's title for the list under its standard's heading: Standards.h writes "Texture · Size is not a power of two", the heading already says which standard. */
	FText RuleTitle(const AssetDoctor::FRule& Rule)
	{
		const FString Full = Tr(Rule.Title).ToString();
		int32 Cut = INDEX_NONE;
		return Full.FindChar(TEXT('·'), Cut) && Cut > 0 && Cut + 2 < Full.Len() && Full[Cut - 1] == TEXT(' ') && Full[Cut + 1] == TEXT(' ') ? FText::FromString(Full.Mid(Cut + 2)) : FText::FromString(Full);
	}

	/** A short word after a title ("auto fix", "deep"): small, coloured, no frame. */
	TSharedRef<SWidget> MakeTag(const FText& Text, const FSlateColor& Color)
	{
		return SNew(STextBlock).Text(Text).ColorAndOpacity(Color).Font(FAppStyle::GetFontStyle("SmallFont"));
	}
}

using namespace RulesPageLocal;

// ---------------------------------------------------------------- state

void SAssetDoctorRulesPage::Construct(const FArguments& InArgs)
{
	OnProfileChanged = InArgs._OnProfileChanged;
	ChildSlot
	[
		SAssignNew(Host, SBox)
	];
	Reload();
	if (AssetDoctor::GetStandards().size() > 0)
	{
		SelectedStandard = FromUtf8(AssetDoctor::GetStandards().front().Id);
		SelectedEntry = FindBaseEntry(SelectedStandard);
	}
	Rebuild();
}

void SAssetDoctorRulesPage::Reload()
{
	Loaded = FAssetDoctorProfileStore::LoadWithInfo();
	Model = Loaded.Profile;
	FixSelection();
}

void SAssetDoctorRulesPage::FixSelection()
{
	const AssetDoctor::FEntry* Selected = EntryAt(SelectedEntry);
	if (Selected && FromUtf8(Selected->Standard) == SelectedStandard)
	{
		return;
	}
	SelectedEntry = FindBaseEntry(SelectedStandard);
}

const AssetDoctor::FEntry* SAssetDoctorRulesPage::EntryAt(int32 Index) const
{
	return Index >= 0 && std::size_t(Index) < Model.Entries.size() ? &Model.Entries[std::size_t(Index)] : nullptr;
}

int32 SAssetDoctorRulesPage::FindBaseEntry(const FString& StandardId) const
{
	const std::string Id = ToUtf8(StandardId);
	for (std::size_t Index = 0; Index < Model.Entries.size(); ++Index)
	{
		if (Model.Entries[Index].Standard == Id && IsBaseEntry(Model.Entries[Index]))
		{
			return int32(Index);
		}
	}
	return INDEX_NONE;
}

void SAssetDoctorRulesPage::SelectEntry(int32 Index)
{
	if (const AssetDoctor::FEntry* Entry = EntryAt(Index))
	{
		Shown = EPane::Standard;
		SelectedStandard = FromUtf8(Entry->Standard);
		SelectedEntry = Index;
		CancelAdd();
		RequestRebuild();
	}
}

void SAssetDoctorRulesPage::SelectStandard(const FString& StandardId)
{
	Shown = EPane::Standard;
	SelectedStandard = StandardId;
	SelectedEntry = FindBaseEntry(StandardId);
	CancelAdd();
	RequestRebuild();
}

void SAssetDoctorRulesPage::SelectExcludedFolders()
{
	Shown = EPane::ExcludedFolders;
	CancelAdd();
	RequestRebuild();
}

void SAssetDoctorRulesPage::SelectMore()
{
	Shown = EPane::More;
	CancelAdd();
	RequestRebuild();
}

void SAssetDoctorRulesPage::Edit(TFunctionRef<void(AssetDoctor::FProfile&)> Change)
{
	if (IsReadOnly())
	{
		return;
	}
	// What the file would say after a read: a custom list equal to one of the options reads back as that option, so choosing
	// "Custom..." alone is no change to save.
	auto Canonical = [](const AssetDoctor::FProfile& Profile)
	{
		return AssetDoctor::ToProfileText(AssetDoctor::WriteProfile(AssetDoctor::ReadProfile(AssetDoctor::WriteProfile(Profile)).Profile));
	};
	const std::string Before = Canonical(Model);
	Change(Model);
	if (Canonical(Model) == Before)
	{
		Reload(); // what is shown for "Custom..." is kept by CustomChosen, not by the profile
		RequestRebuild();
		return;
	}
	const FAssetDoctorProfileStore::FWriteResult Result = FAssetDoctorProfileStore::SaveProfile(Model);
	Notice = Result.Notice;
	Reload(); // what the file says now, which is the old state when the save did not happen
	RequestRebuild();
	if (Result.bSaved)
	{
		OnProfileChanged.ExecuteIfBound();
	}
}

void SAssetDoctorRulesPage::RequestRebuild()
{
	if (!bRebuildQueued)
	{
		bRebuildQueued = true;
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SAssetDoctorRulesPage::OnRebuildTimer));
	}
}

EActiveTimerReturnType SAssetDoctorRulesPage::OnRebuildTimer(double CurrentTime, float DeltaTime)
{
	bRebuildQueued = false;
	Rebuild();
	return EActiveTimerReturnType::Stop;
}

void SAssetDoctorRulesPage::CancelAdd()
{
	bAdding = false;
	AddFolders.Reset();
	AddTypes.Reset();
}

FString SAssetDoctorRulesPage::ParamKey(int32 Index, const AssetDoctor::FParam& Param)
{
	return FString::Printf(TEXT("%d|%s"), Index, *FromUtf8(Param.Id));
}

bool SAssetDoctorRulesPage::IsCustomShown(int32 Index, const AssetDoctor::FParam& Param) const
{
	const AssetDoctor::FEntry* Entry = EntryAt(Index);
	return Entry && (AssetDoctor::SelectedOption(*Entry, Param) < 0 || CustomChosen.Contains(ParamKey(Index, Param)));
}

FText SAssetDoctorRulesPage::ScopeText(const AssetDoctor::FEntry& Entry) const
{
	if (IsBaseEntry(Entry))
	{
		return Tr(TEXT("Everything"), TEXT("全部资产"));
	}
	TArray<FString> Folders;
	for (const std::string& Folder : Entry.Folders)
	{
		Folders.Add(FromUtf8(Folder));
	}
	TArray<FString> Types;
	for (const std::string& Type : Entry.AssetClasses)
	{
		Types.Add(FromUtf8(AssetDoctor::SelectorLabel(Type)));
	}
	const FString FolderText = Folders.Num() > 0 ? FString::Join(Folders, TEXT(", ")) : Tr(TEXT("All folders"), TEXT("全部文件夹")).ToString();
	return FText::FromString(Types.Num() > 0 ? FolderText + TEXT(" · ") + FString::Join(Types, TEXT(", ")) : FolderText);
}

FString SAssetDoctorRulesPage::ProfileText() const
{
	return FromUtf8(AssetDoctor::ToProfileText(AssetDoctor::WriteProfile(Model)));
}

// ---------------------------------------------------------------- small widgets

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeMenu(const TArray<FChoice>& Choices)
{
	FMenuBuilder Menu(true, nullptr);
	for (const FChoice& Choice : Choices)
	{
		const bool bChecked = Choice.bChecked;
		const TFunction<void()> OnPick = Choice.OnPick;
		Menu.AddMenuEntry(
			Choice.Label, FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([OnPick] { OnPick(); }), FCanExecuteAction(), FIsActionChecked::CreateLambda([bChecked] { return bChecked; })),
			NAME_None, EUserInterfaceActionType::RadioButton);
	}
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeDropdown(const FText& Current, TArray<FChoice> Choices, bool bEnabled)
{
	return SNew(SBox)
		.MinDesiredWidth(DropdownMinWidth)
		[
			SNew(SComboButton)
			.IsEnabled(bEnabled)
			.ButtonContent()
			[
				SNew(STextBlock).Text(Current)
			]
			.OnGetMenuContent_Lambda([Choices]() { return MakeMenu(Choices); })
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeLevelDropdown(const FText& Current, const FSlateColor& Color, TArray<FChoice> Choices, bool bEnabled)
{
	return SNew(SBox)
		.WidthOverride(LevelWidth)
		[
			SNew(SComboButton)
			.IsEnabled(bEnabled)
			.ButtonStyle(FAppStyle::Get(), "NoBorder")
			.HAlign(HAlign_Right)
			.ButtonContent()
			[
				SNew(STextBlock).Text(Current).ColorAndOpacity(Color)
			]
			.OnGetMenuContent_Lambda([Choices]() { return MakeMenu(Choices); })
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeValueBox(const FString& Text, const FText& Hint, int32 Width, TFunction<FText(const FString&)> Validate, TFunction<void(const FString&)> Apply)
{
	// The box needs to reach itself to show its error, and it cannot hold a reference to itself.
	const TSharedRef<TWeakPtr<SEditableTextBox>> Self = MakeShared<TWeakPtr<SEditableTextBox>>();
	const TSharedRef<SEditableTextBox> Box = SNew(SEditableTextBox)
		.Text(FText::FromString(Text))
		.HintText(Hint)
		.ToolTipText(Hint)
		.OnTextChanged_Lambda([Self, Validate](const FText& NewText)
		{
			if (const TSharedPtr<SEditableTextBox> Pinned = Self->Pin())
			{
				Pinned->SetError(Validate(NewText.ToString()));
			}
		})
		.OnTextCommitted_Lambda([Validate, Apply](const FText& NewText, ETextCommit::Type Reason)
		{
			const FString Typed = NewText.ToString();
			if (Reason != ETextCommit::OnCleared && Validate(Typed).IsEmpty())
			{
				Apply(Typed);
			}
		});
	*Self = Box;
	return SNew(SBox).WidthOverride(float(Width))[ Box ];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeChips(const FText& Label, const TArray<FChip>& Chips, const FText& WhenEmpty, const TArray<TSharedRef<SWidget>>& Buttons)
{
	// The buttons flow right after the chips, next to what they add to, instead of at the far edge.
	const TSharedRef<SWrapBox> Line = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 4.f));
	if (!Label.IsEmpty())
	{
		Line->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(Label)
		];
	}
	if (Chips.Num() == 0)
	{
		Line->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(WhenEmpty)
		];
	}
	for (const FChip& Chip : Chips)
	{
		const TFunction<void()> OnRemove = Chip.OnRemove;
		Line->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(ChipBrush())
			.Padding(FMargin(8.f, 3.f, 0.f, 3.f))
			.ToolTipText(FText::FromString(Chip.Item))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(FromUtf8(AssetDoctor::SelectorLabel(ToUtf8(Chip.Item)))))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "NoBorder")
					.ContentPadding(FMargin(4.f, 0.f))
					.ToolTipText(Tr(TEXT("Remove"), TEXT("移除")))
					.OnClicked_Lambda([OnRemove]() { OnRemove(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("×"))).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					]
				]
			]
		];
	}
	for (const TSharedRef<SWidget>& Button : Buttons)
	{
		Line->AddSlot().VAlign(VAlign_Center)[ Button ];
	}
	return Line;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeFolderButton(TFunction<void(const FString&)> OnPicked)
{
	return SNew(SComboButton)
		.ButtonContent()
		[
			SNew(STextBlock).Text(Tr(TEXT("Add folder..."), TEXT("添加文件夹…")))
		]
		.OnGetMenuContent_Lambda([OnPicked]() -> TSharedRef<SWidget>
		{
			FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
			FPathPickerConfig Config;
			Config.bAllowContextMenu = false;
			Config.bAllowClassesFolder = false;
			Config.OnPathSelected = FOnPathSelected::CreateLambda([OnPicked](const FString& Path)
			{
				FSlateApplication::Get().DismissAllMenus();
				OnPicked(Path);
			});
			return SNew(SBox).WidthOverride(320.f).HeightOverride(360.f)[ ContentBrowser.Get().CreatePathPicker(Config) ];
		});
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeClassButton(const FText& Label, TFunction<void(const FString&)> OnPicked)
{
	return SNew(SComboButton)
		.ButtonContent()
		[
			SNew(STextBlock).Text(Label)
		]
		.OnGetMenuContent_Lambda([OnPicked]() -> TSharedRef<SWidget>
		{
			FClassViewerModule& ClassViewer = FModuleManager::LoadModuleChecked<FClassViewerModule>("ClassViewer");
			FClassViewerInitializationOptions Options;
			Options.Mode = EClassViewerMode::ClassPicker;
			Options.DisplayMode = EClassViewerDisplayMode::ListView;
			Options.bShowObjectRootClass = true;
			Options.NameTypeToDisplay = EClassViewerNameTypeToDisplay::ClassName;
			return SNew(SBox).WidthOverride(360.f).HeightOverride(420.f)
			[
				ClassViewer.CreateClassViewer(Options, FOnClassPicked::CreateLambda([OnPicked](UClass* Class)
				{
					FSlateApplication::Get().DismissAllMenus();
					if (Class)
					{
						OnPicked(Class->GetPathName());
					}
				}))
			];
		});
}

// ---------------------------------------------------------------- the page

void SAssetDoctorRulesPage::Rebuild()
{
	const FString Key = FString::Printf(TEXT("%d|%s|%d"), int32(Shown), *SelectedStandard, SelectedEntry);
	const float Offset = PaneScroll.IsValid() && Key == BuiltKey ? PaneScroll->GetScrollOffset() : 0.f;
	if (Key != BuiltKey)
	{
		bNameTableOpen = false;
		NameFilter.Reset();
	}
	BuiltKey = Key;
	const TSharedRef<SWidget> Content = Shown == EPane::ExcludedFolders ? MakeExcludedPane() : Shown == EPane::More ? MakeMorePane() : MakeStandardPane();
	Host->SetContent(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MakeToolbar() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeNotices() ]
		+ SVerticalBox::Slot().AutoHeight()[ Line(ColorLine) ]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(NavWidth)[ MakeNav() ]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(1.f)[ SNew(SBorder).BorderImage(Flat(ColorLine)) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SAssignNew(PaneScroll, SScrollBox)
				+ SScrollBox::Slot().Padding(FMargin(16.f, 12.f, 16.f, 16.f))
				[
					Content
				]
			]
		]);
	// Rebuild runs from an active timer, inside Paint and after this frame's prepass: measure the new content now, or it is drawn unlaid out for a frame.
	Host->SlatePrepass(GetPrepassLayoutScaleMultiplier());
	if (Offset > 0.f)
	{
		PaneScroll->SetScrollOffset(Offset);
	}
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeToolbar()
{
	// Without a file the profile is the built-in one, unless the project still carries changes in its old settings.
	const bool bFromSettings = !HasFile() && ProfileText() != FromUtf8(AssetDoctor::ToProfileText(AssetDoctor::WriteProfile(AssetDoctor::DefaultProfile())));
	const FText State = HasFile()
		? FText::Format(Tr(TEXT("{0} · changes are saved here at once (checked out / marked for add)"), TEXT("{0} · 改动立即保存到这里（自动签出 / 标记添加）")), FText::FromString(ProfileName))
		: bFromSettings
			? Tr(TEXT("No file · the project settings are in force and shown here. The first change writes them all to Config/AssetDoctorOne/Profile.json."),
				TEXT("没有配置文件 · 现在生效的是项目设置，下面照它显示。第一次改动会把它们全部写进 Config/AssetDoctorOne/Profile.json。"))
			: Tr(TEXT("No file · using the built-in defaults. The first change creates Config/AssetDoctorOne/Profile.json."),
				TEXT("没有配置文件 · 使用插件内置默认。第一次改动会创建 Config/AssetDoctorOne/Profile.json。"));
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).Padding(FMargin(12.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Font(FAppStyle::GetFontStyle("SmallFont")).Text(State)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.IsEnabled(HasFile())
					.Text(Tr(TEXT("Restore defaults"), TEXT("恢复默认")))
					.ToolTipText(Tr(TEXT("Delete Profile.json and go back to the built-in defaults."), TEXT("删除 Profile.json，回到插件内置默认。")))
					.OnClicked_Lambda([this]() { bRestoreAsk = true; RequestRebuild(); return FReply::Handled(); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(Flat(ColorStrip))
			.Padding(FMargin(12.f, 8.f))
			.Visibility(bRestoreAsk ? EVisibility::Visible : EVisibility::Collapsed)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).AutoWrapText(true)
					.Text(Tr(TEXT("Delete Config/AssetDoctorOne/Profile.json and go back to the built-in defaults?"), TEXT("删除 Config/AssetDoctorOne/Profile.json，回到插件内置默认？")))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Restore"), TEXT("恢复默认")))
					.OnClicked_Lambda([this]()
					{
						const FAssetDoctorProfileStore::FWriteResult Result = FAssetDoctorProfileStore::RestoreDefault();
						bRestoreAsk = false;
						Notice = Result.Notice;
						CustomChosen.Reset();
						CancelAdd();
						Reload();
						RequestRebuild();
						OnProfileChanged.ExecuteIfBound();
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Cancel"), TEXT("取消")))
					.OnClicked_Lambda([this]() { bRestoreAsk = false; RequestRebuild(); return FReply::Handled(); })
				]
			]
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeNotices()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto AddNotice = [&Box](const FText& Text, const FLinearColor& Color)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(Color).Text(Text)
		];
	};
	if (!Notice.IsEmpty())
	{
		AddNotice(Notice, PageInfo);
	}
	if (Loaded.bUnreadable && !Loaded.File.IsEmpty())
	{
		AddNotice(FText::Format(Tr(TEXT("{0} is not valid JSON, so it is not in force (scans use the built-in defaults) and it cannot be edited here: {1}\nFix it by hand, or restore the defaults."),
			TEXT("{0} 不是合法的 JSON，没有生效（检查按插件内置默认），也不能在这里编辑：{1}\n请手动改好，或恢复默认。")),
			FText::FromString(ProfileName), FText::FromString(Loaded.Problems.Num() > 0 ? Loaded.Problems[0] : FString())), PageError);
	}
	else if (Loaded.Problems.Num() > 0)
	{
		constexpr int32 MaxListed = 6;
		TArray<FText> Lines;
		Lines.Add(FText::Format(Tr(TEXT("{0} has {1} thing(s) the plugin cannot read. The rest applies. Saving from this page keeps them, except invalid values in a row you edit:"),
			TEXT("{0} 里有 {1} 处读不懂，其余部分照常生效。从这页保存会保留它们，只有你改动的那一行里的无效值会换成页面上显示的值：")), FText::FromString(ProfileName), Loaded.Problems.Num()));
		for (int32 Index = 0; Index < Loaded.Problems.Num() && Index < MaxListed; ++Index)
		{
			Lines.Add(FText::FromString(TEXT("  ") + Loaded.Problems[Index]));
		}
		if (Loaded.Problems.Num() > MaxListed)
		{
			Lines.Add(FText::Format(Tr(TEXT("  ... and {0} more"), TEXT("  ……另有 {0} 处")), Loaded.Problems.Num() - MaxListed));
		}
		AddNotice(FText::Join(FText::FromString(TEXT("\n")), Lines), PageWarning);
	}
	if (Box->NumSlots() == 0)
	{
		return SNullWidget::NullWidget;
	}
	return SNew(SBox).Padding(FMargin(12.f, 0.f))[ Box ];
}

// ---------------------------------------------------------------- the list

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeNav()
{
	const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const AssetDoctor::FStandard& Standard : AssetDoctor::GetStandards())
	{
		const FString Id = FromUtf8(Standard.Id);
		// What the standard does everywhere: its "everything" entry, or the built-in default when the profile has none.
		const int32 Base = FindBaseEntry(Id);
		const AssetDoctor::FEntry Fallback = Base == INDEX_NONE ? AssetDoctor::DefaultEntry(Standard) : AssetDoctor::FEntry();
		const AssetDoctor::FEntry& Entry = Base == INDEX_NONE ? Fallback : Model.Entries[std::size_t(Base)];
		const bool bOff = !Entry.bEnabled;
		const FText Count = bOff ? Tr(TEXT("off"), TEXT("关")) : FText::FromString(FString::Printf(TEXT("%d/%d"), AssetDoctor::CountRulesOn(Entry), int32(Standard.Rules.size())));
		List->AddSlot().AutoHeight()
		[
			MakeNavRow(Tr(Standard.Title), Count, Shown == EPane::Standard && SelectedStandard == Id, bOff, IsDeepStandard(Standard), [this, Id] { SelectStandard(Id); })
		];
	}
	List->AddSlot().AutoHeight().Padding(0.f, 4.f)[ Line(ColorLine) ];
	List->AddSlot().AutoHeight()
	[
		MakeNavRow(Tr(TEXT("Excluded folders"), TEXT("不检查的文件夹")), Model.ExcludedFolders.empty() ? FText::GetEmpty() : FText::AsNumber(int32(Model.ExcludedFolders.size())),
			Shown == EPane::ExcludedFolders, true, false, [this] { SelectExcludedFolders(); })
	];
	List->AddSlot().AutoHeight()
	[
		MakeNavRow(Tr(TEXT("More"), TEXT("更多")), FText::GetEmpty(), Shown == EPane::More, true, false, [this] { SelectMore(); })
	];
	return SNew(SBorder).BorderImage(Flat(ColorNav)).Padding(FMargin(0.f, 4.f))[ List ];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeNavRow(const FText& Title, const FText& Count, bool bSelected, bool bDim, bool bDeep, TFunction<void()> OnPick)
{
	const FSlateColor TextColor = bDim && !bSelected ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground();
	const TSharedRef<SHorizontalBox> Label = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Title).ColorAndOpacity(TextColor)
		];
	if (bDeep)
	{
		Label->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)[ MakeTag(Tr(TEXT("deep"), TEXT("深度")), FSlateColor::UseSubduedForeground()) ];
	}
	Label->AddSlot().FillWidth(1.f)[ SNullWidget::NullWidget ];
	Label->AddSlot().AutoWidth().VAlign(VAlign_Center)[ SNew(STextBlock).Text(Count).ColorAndOpacity(FSlateColor::UseSubduedForeground()) ];

	TSharedPtr<SBorder> Fill;
	const TSharedRef<SButton> Button = SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f))
		.OnClicked_Lambda([OnPick]() { OnPick(); return FReply::Handled(); })
		[
			SNew(SBox).HeightOverride(NavRowHeight)
			[
				SAssignNew(Fill, SBorder)
				.Padding(FMargin(0.f))
				[
					SNew(SHorizontalBox)
					// The 2 px bar of the selected row; the other rows keep the room so the names line up.
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(2.f)[ SNew(SBorder).BorderImage(bSelected ? Flat(ColorAccent) : Nothing()) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 12.f, 0.f))
					[
						Label
					]
				]
			]
		];
	const TWeakPtr<SButton> Weak = Button;
	Fill->SetBorderImage(TAttribute<const FSlateBrush*>::CreateLambda([Weak, bSelected]() -> const FSlateBrush*
	{
		const TSharedPtr<SButton> Pinned = Weak.Pin();
		return bSelected ? Flat(ColorNavSelected) : Pinned.IsValid() && Pinned->IsHovered() ? Flat(ColorNavHover) : Nothing();
	}));
	return Button;
}

// ---------------------------------------------------------------- a standard

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeStandardPane()
{
	const AssetDoctor::FStandard* Standard = AssetDoctor::FindStandard(ToUtf8(SelectedStandard));
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (!Standard)
	{
		return Box;
	}
	const int32 Index = SelectedEntry;
	const AssetDoctor::FEntry* Entry = EntryAt(Index);

	// The title, and whether the selected entry is on.
	const TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			PaneTitle(Tr(Standard->Title))
		];
	if (Entry)
	{
		Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
		[
			SNew(SCheckBox)
			.Padding(FMargin(6.f, 0.f, 0.f, 0.f))
			.IsChecked(Entry->bEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
			.OnCheckStateChanged_Lambda([this, Index](ECheckBoxState State)
			{
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { Target->bEnabled = State == ECheckBoxState::Checked; } });
			})
			[
				SNew(STextBlock).Text(Tr(TEXT("On"), TEXT("启用")))
			]
		];
	}
	Box->AddSlot().AutoHeight()[ Header ];
	Box->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[ MakeTabs(*Standard) ];
	if (bAdding)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ MakeAddStrip(*Standard) ];
	}

	if (!Entry)
	{
		const std::string Id = Standard->Id;
		Box->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
		[
			Subdued(Tr(TEXT("This standard has no row for everything, so it uses the built-in defaults."), TEXT("这个规范没有“全部资产”这一条，使用内置默认。")))
		];
		Box->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SButton)
			.IsEnabled(!IsReadOnly())
			.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
			.Text(Tr(TEXT("Add a row to change it"), TEXT("加上这一条，开始修改")))
			.OnClicked_Lambda([this, Id]()
			{
				int32 NewIndex = INDEX_NONE;
				Edit([&](AssetDoctor::FProfile& Profile)
				{
					const std::size_t Added = AssetDoctor::AddEntry(Profile, Id, {}, {});
					NewIndex = Added == std::size_t(-1) ? INDEX_NONE : int32(Added);
				});
				const AssetDoctor::FEntry* Added = EntryAt(NewIndex);
				if (Added && Added->Standard == Id)
				{
					SelectedEntry = NewIndex;
				}
				RequestRebuild();
				return FReply::Handled();
			})
		];
		return SNew(SBox).IsEnabled(!IsReadOnly())[ Box ];
	}

	if (!IsBaseEntry(*Entry))
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ MakeScopeLine(Index) ];
	}
	Box->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
	[
		// Params and rules stay in view when the entry is off, only they cannot be changed.
		SNew(SBox).IsEnabled(Entry->bEnabled)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ MakeParams(Index, *Standard) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Standard->Params.empty() ? 0.f : 16.f, 0.f, 0.f)[ MakeRules(Index, *Standard) ]
		]
	];
	if (!IsBaseEntry(*Entry))
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 16.f, 0.f, 0.f)
		[
			SNew(SButton)
			.Text(Tr(TEXT("Remove this override"), TEXT("删除这个单独设置")))
			.OnClicked_Lambda([this, Index]()
			{
				CustomChosen.Reset();
				Edit([&](AssetDoctor::FProfile& Profile) { AssetDoctor::RemoveEntry(Profile, std::size_t(Index)); });
				SelectedEntry = FindBaseEntry(SelectedStandard);
				RequestRebuild();
				return FReply::Handled();
			})
		];
	}
	return SNew(SBox).IsEnabled(!IsReadOnly())[ Box ];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeTabs(const AssetDoctor::FStandard& Standard)
{
	// One tab per entry of the standard, in the order of the file; the last slot opens the strip that makes another.
	const TSharedRef<SWrapBox> Tabs = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 0.f));
	auto MakeTab = [](const FText& Label, bool bSelected, TFunction<void()> OnPick) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "NoBorder")
			.ContentPadding(FMargin(0.f))
			.ToolTipText(Label)
			.OnClicked_Lambda([OnPick]() { OnPick(); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(12.f, 4.f))
				[
					SNew(STextBlock).Text(Label).ColorAndOpacity(bSelected ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(2.f)[ SNew(SBorder).BorderImage(bSelected ? Flat(ColorAccent) : Nothing()) ]
				]
			];
	};

	const std::string Id = Standard.Id;
	if (FindBaseEntry(FromUtf8(Id)) == INDEX_NONE)
	{
		Tabs->AddSlot()[ MakeTab(ScopeText(AssetDoctor::FEntry()), SelectedEntry == INDEX_NONE, [this] { SelectedEntry = INDEX_NONE; CancelAdd(); RequestRebuild(); }) ];
	}
	for (int32 Index = 0; Index < int32(Model.Entries.size()); ++Index)
	{
		const AssetDoctor::FEntry& Each = Model.Entries[std::size_t(Index)];
		if (Each.Standard == Id)
		{
			Tabs->AddSlot()[ MakeTab(ScopeText(Each), Index == SelectedEntry, [this, Index] { SelectedEntry = Index; CancelAdd(); RequestRebuild(); }) ];
		}
	}
	Tabs->AddSlot().VAlign(VAlign_Top)
	[
		SNew(SButton)
		.IsEnabled(!IsReadOnly())
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(12.f, 4.f, 12.f, 6.f))
		.ToolTipText(Tr(TEXT("Give a folder or asset type its own settings."), TEXT("给某个文件夹或资产类型单独设置。")))
		.OnClicked_Lambda([this]() { const bool bOpen = !bAdding; CancelAdd(); bAdding = bOpen; RequestRebuild(); return FReply::Handled(); })
		[
			SNew(STextBlock).Text(Tr(TEXT("+ Add override"), TEXT("+ 单独设置"))).ColorAndOpacity(PageInfo)
		]
	];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Tabs ]
		+ SVerticalBox::Slot().AutoHeight()[ Line(ColorTabLine) ];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeAddStrip(const AssetDoctor::FStandard& Standard)
{
	TArray<FChip> Chips;
	for (const FString& Folder : AddFolders)
	{
		Chips.Add({ Folder, [this, Folder] { AddFolders.Remove(Folder); RequestRebuild(); } });
	}
	for (const FString& Type : AddTypes)
	{
		Chips.Add({ Type, [this, Type] { AddTypes.Remove(Type); RequestRebuild(); } });
	}
	const bool bAny = Chips.Num() > 0;
	const std::string Id = Standard.Id;
	return SNew(SBorder)
		.BorderImage(Flat(ColorStrip))
		.Padding(FMargin(12.f, 8.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeChips(Tr(TEXT("Applies to"), TEXT("范围")), Chips, Tr(TEXT("Everything (pick folders or types to narrow it down)"), TEXT("全部资产（选文件夹或类型来缩小范围）")),
				{
					MakeFolderButton([this](const FString& Path)
					{
						std::vector<std::string> List;
						for (const FString& Folder : AddFolders)
						{
							List.push_back(ToUtf8(Folder));
						}
						if (AssetDoctor::AddSelectorItem(List, ToUtf8(Path), true))
						{
							AddFolders.Add(FromUtf8(List.back()));
						}
						RequestRebuild();
					}),
					MakeClassButton(Tr(TEXT("Add type..."), TEXT("添加类型…")), [this](const FString& ClassPath)
					{
						AddTypes.AddUnique(ClassPath);
						RequestRebuild();
					})
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.IsEnabled(bAny)
				.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
				.Text(Tr(TEXT("Add"), TEXT("添加")))
				.OnClicked_Lambda([this, Id]()
				{
					std::vector<std::string> Folders;
					for (const FString& Folder : AddFolders)
					{
						Folders.push_back(ToUtf8(Folder));
					}
					std::vector<std::string> Types;
					for (const FString& Type : AddTypes)
					{
						Types.push_back(ToUtf8(Type));
					}
					int32 NewIndex = INDEX_NONE;
					Edit([&](AssetDoctor::FProfile& Profile)
					{
						const std::size_t Index = AssetDoctor::AddEntry(Profile, Id, Folders, Types);
						NewIndex = Index == std::size_t(-1) ? INDEX_NONE : int32(Index);
					});
					const AssetDoctor::FEntry* Added = EntryAt(NewIndex);
					if (Added && Added->Standard == Id)
					{
						SelectedEntry = NewIndex; // its tab opens, so its parameters can be set at once
					}
					CancelAdd();
					RequestRebuild();
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.Text(Tr(TEXT("Cancel"), TEXT("取消")))
				.OnClicked_Lambda([this]() { CancelAdd(); RequestRebuild(); return FReply::Handled(); })
			]
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeScopeLine(int32 Index)
{
	const AssetDoctor::FEntry* Entry = EntryAt(Index);
	TArray<FChip> Chips;
	if (Entry)
	{
		for (const std::string& Folder : Entry->Folders)
		{
			Chips.Add({ FromUtf8(Folder), [this, Index, Folder]
			{
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::RemoveSelectorItem(Target->Folders, Folder); } });
			} });
		}
		for (const std::string& Type : Entry->AssetClasses)
		{
			Chips.Add({ FromUtf8(Type), [this, Index, Type]
			{
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::RemoveSelectorItem(Target->AssetClasses, Type); } });
			} });
		}
	}
	return MakeChips(Tr(TEXT("Applies to"), TEXT("范围")), Chips, FText::GetEmpty(),
	{
		MakeFolderButton([this, Index](const FString& Path)
		{
			const std::string Utf8 = ToUtf8(Path);
			Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::AddSelectorItem(Target->Folders, Utf8, true); } });
		}),
		MakeClassButton(Tr(TEXT("Add type..."), TEXT("添加类型…")), [this, Index](const FString& ClassPath)
		{
			const std::string Utf8 = ToUtf8(ClassPath);
			Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::AddSelectorItem(Target->AssetClasses, Utf8, false); } });
		})
	});
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeParams(int32 Index, const AssetDoctor::FStandard& Standard)
{
	if (Standard.Params.empty())
	{
		return SNullWidget::NullWidget;
	}
	// A label column that takes the width of its longest label, then the controls: every row of the grid lines up.
	const TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	int32 Row = 0;
	for (const AssetDoctor::FParam& Param : Standard.Params)
	{
		AddParamRows(Index, Param, *Grid, Row);
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[ SectionTitle(Tr(TEXT("Parameters"), TEXT("参数"))) ]
		+ SVerticalBox::Slot().AutoHeight()[ Grid ];
}

void SAssetDoctorRulesPage::AddParamRows(int32 Index, const AssetDoctor::FParam& Param, SGridPanel& Grid, int32& Row)
{
	const AssetDoctor::FEntry& Entry = Model.Entries[std::size_t(Index)];
	const AssetDoctor::FParam* ParamPtr = &Param; // the descriptions are static
	const AssetDoctor::ECustomKind Kind = AssetDoctor::CustomKindOf(Param);
	const bool bCustom = IsCustomShown(Index, Param);
	const FString Key = ParamKey(Index, Param);

	TArray<FChoice> Choices;
	for (int32 Option = 0; Option < int32(Param.Options.size()); ++Option)
	{
		const AssetDoctor::FParamOption& Each = Param.Options[std::size_t(Option)];
		Choices.Add({ WithDefaultMark(Tr(Each.Title), std::string(Each.Value) == Param.Default), !bCustom && AssetDoctor::SelectedOption(Entry, Param) == Option,
			[this, Index, ParamPtr, Option, Key]
			{
				CustomChosen.Remove(Key);
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::ChooseOption(*Target, *ParamPtr, Option); } });
			} });
	}
	if (Kind != AssetDoctor::ECustomKind::None)
	{
		Choices.Add({ Tr(TEXT("Custom..."), TEXT("自定义…")), bCustom, [this, Index, ParamPtr, Key]
		{
			CustomChosen.Add(Key);
			Edit([&](AssetDoctor::FProfile& Profile)
			{
				if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index))
				{
					// A custom naming table starts from the table of the scheme the row had.
					const bool bScheme = std::string(ParamPtr->Id) == "scheme";
					AssetDoctor::ChooseCustom(*Target, *ParamPtr, bScheme ? AssetDoctor::SchemeNameRows(AssetDoctor::ProfileEditDetail::PlanOf(*Target).Text("scheme")) : std::vector<AssetDoctor::FNameRow>());
				}
			});
		} });
	}

	const AssetDoctor::FParamOption* Selected = bCustom ? nullptr : &Param.Options[std::size_t(AssetDoctor::SelectedOption(Entry, Param))];
	const FText Current = Selected ? WithDefaultMark(Tr(Selected->Title), std::string(Selected->Value) == Param.Default) : Tr(TEXT("Custom..."), TEXT("自定义…"));
	const TSharedRef<SHorizontalBox> Controls = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ MakeDropdown(Current, MoveTemp(Choices)) ];
	if (bCustom && Kind != AssetDoctor::ECustomKind::Table)
	{
		Controls->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
		[
			MakeValueBox(FromUtf8(AssetDoctor::CustomText(Entry, Param)), CustomHint(Kind), 220,
				[ParamPtr, Kind](const FString& Text) { return AssetDoctor::IsValidCustomText(*ParamPtr, ToUtf8(Text)) ? FText::GetEmpty() : CustomHint(Kind); },
				[this, Index, ParamPtr](const FString& Text)
				{
					const std::string Utf8 = ToUtf8(Text);
					Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::SetCustomText(*Target, *ParamPtr, Utf8); } });
				})
		];
	}
	Grid.AddSlot(0, Row).VAlign(VAlign_Center).Padding(0.f, 2.f, 12.f, 2.f)
	[
		SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(Tr(Param.Title))
	];
	Grid.AddSlot(1, Row).VAlign(VAlign_Center).Padding(0.f, 2.f)[ Controls ];
	++Row;
	if (bCustom && Kind == AssetDoctor::ECustomKind::Table)
	{
		// The table goes under the row of its parameter, in the column of the controls.
		Grid.AddSlot(1, Row).Padding(0.f, 2.f)[ MakeNameTable(Index) ];
		++Row;
	}
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeNameTable(int32 Index)
{
	const AssetDoctor::FEntry& Entry = Model.Entries[std::size_t(Index)];
	const int32 Total = int32(Entry.NameTable.size());
	// About ninety rows, one per asset type: folded into one line until asked for, so the parameters and rules below stay in view.
	// One line that wraps: in a narrow window the filter box goes under the summary instead of past the edge.
	const TSharedRef<SWrapBox> Summary = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 4.f));
	Summary->AddSlot().VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		.Text(FText::Format(Tr(TEXT("Custom prefix table · {0} types"), TEXT("自定义前缀表 · {0} 个类型")), FText::AsNumber(Total)))
	];
	Summary->AddSlot().VAlign(VAlign_Center)
	[
		SNew(SButton)
		.Text(bNameTableOpen ? Tr(TEXT("Hide table"), TEXT("收起")) : Tr(TEXT("Edit table"), TEXT("展开编辑")))
		.OnClicked_Lambda([this]() { bNameTableOpen = !bNameTableOpen; RequestRebuild(); return FReply::Handled(); })
	];
	if (!bNameTableOpen)
	{
		return Summary;
	}

	// What the filter looks in, per row: the type, its parent, the prefix and the suffix.
	const TSharedRef<TArray<FString>> Haystacks = MakeShared<TArray<FString>>();
	for (const AssetDoctor::FNameRow& Each : Entry.NameTable)
	{
		Haystacks->Add(FromUtf8(AssetDoctor::SelectorLabel(Each.AssetClass) + " " + AssetDoctor::SelectorLabel(Each.ParentClass) + " " + Each.Prefix + " " + Each.Suffix));
	}
	const TFunction<bool(int32)> Matches = [this, Haystacks](int32 Row)
	{
		const FString Query = NameFilter.TrimStartAndEnd();
		return Query.IsEmpty() || (*Haystacks)[Row].Contains(Query);
	};
	const TFunction<int32()> CountShown = [Matches, Total]()
	{
		int32 Shown = 0;
		for (int32 Row = 0; Row < Total; ++Row)
		{
			Shown += Matches(Row) ? 1 : 0;
		}
		return Shown;
	};
	Summary->AddSlot().VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(220.f)
		[
			SNew(SSearchBox)
			.InitialText(FText::FromString(NameFilter))
			.HintText(Tr(TEXT("Filter by type or prefix"), TEXT("按类型或前缀筛选")))
			// Typing only hides rows, without rebuilding the page, so the box keeps its focus.
			.OnTextChanged_Lambda([this](const FText& Text) { NameFilter = Text.ToString(); })
		]
	];
	Summary->AddSlot().VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		.Text_Lambda([this, CountShown, Total]()
		{
			return NameFilter.TrimStartAndEnd().IsEmpty() ? FText::GetEmpty()
				: FText::Format(Tr(TEXT("{0} of {1}"), TEXT("显示 {0} / {1}")), FText::AsNumber(CountShown()), FText::AsNumber(Total));
		})
	];

	// The label column takes the width of the longest label, then the prefix and suffix boxes and the "x".
	// A row the filter leaves out is collapsed cell by cell; the grid gives a collapsed cell no room.
	const TSharedRef<SGridPanel> Rows = SNew(SGridPanel);
	const auto Cell = [Matches](int32 Row, const TSharedRef<SWidget>& Content) -> TSharedRef<SWidget>
	{
		return SNew(SBox).Visibility_Lambda([Matches, Row]() { return Matches(Row) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[ Content ];
	};
	for (int32 Row = 0; Row < Total; ++Row)
	{

		const AssetDoctor::FNameRow& Each = Entry.NameTable[std::size_t(Row)];
		const FString Class = FromUtf8(Each.AssetClass);
		// Several Blueprint rows differ only by their parent class, so the label names it.
		const FText Label = Each.ParentClass.empty() ? FText::FromString(FromUtf8(AssetDoctor::SelectorLabel(Each.AssetClass)))
			: FText::Format(Tr(TEXT("{0}, parent {1}"), TEXT("{0}，父类 {1}")), FText::FromString(FromUtf8(AssetDoctor::SelectorLabel(Each.AssetClass))), FText::FromString(FromUtf8(AssetDoctor::SelectorLabel(Each.ParentClass))));
		const FString Tip = Each.ParentClass.empty() ? Class : Class + TEXT("\n") + FromUtf8(Each.ParentClass);
		const FText Hint = Tr(TEXT("A prefix or a suffix is needed"), TEXT("前缀和后缀至少要有一个"));
		// The prefix and the suffix may not both be empty: each box checks against what the other holds.
		const std::string Suffix = Each.Suffix;
		const std::string Prefix = Each.Prefix;
		Rows->AddSlot(0, Row).VAlign(VAlign_Center).Padding(0.f, 2.f, 12.f, 2.f)
		[
			Cell(Row, SNew(STextBlock).Text(Label).ToolTipText(FText::FromString(Tip)))
		];
		Rows->AddSlot(1, Row).VAlign(VAlign_Center).Padding(0.f, 2.f, 8.f, 2.f)
		[
			Cell(Row, MakeValueBox(FromUtf8(Each.Prefix), Tr(TEXT("prefix"), TEXT("前缀")), 100,
				[Suffix, Hint](const FString& Text) { return Text.IsEmpty() && Suffix.empty() ? Hint : FText::GetEmpty(); },
				[this, Index, Row](const FString& Text)
				{
					const std::string Utf8 = ToUtf8(Text);
					Edit([&](AssetDoctor::FProfile& Profile)
					{
						if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index))
						{
							if (std::size_t(Row) < Target->NameTable.size())
							{
								AssetDoctor::SetNameRow(*Target, std::size_t(Row), Utf8, Target->NameTable[std::size_t(Row)].Suffix);
							}
						}
					});
				}))
		];
		Rows->AddSlot(2, Row).VAlign(VAlign_Center).Padding(0.f, 2.f, 8.f, 2.f)
		[
			Cell(Row, MakeValueBox(FromUtf8(Each.Suffix), Tr(TEXT("suffix"), TEXT("后缀")), 100,
				[Prefix, Hint](const FString& Text) { return Text.IsEmpty() && Prefix.empty() ? Hint : FText::GetEmpty(); },
				[this, Index, Row](const FString& Text)
				{
					const std::string Utf8 = ToUtf8(Text);
					Edit([&](AssetDoctor::FProfile& Profile)
					{
						if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index))
						{
							if (std::size_t(Row) < Target->NameTable.size())
							{
								AssetDoctor::SetNameRow(*Target, std::size_t(Row), Target->NameTable[std::size_t(Row)].Prefix, Utf8);
							}
						}
					});
				}))
		];
		Rows->AddSlot(3, Row).VAlign(VAlign_Center).Padding(0.f, 2.f)
		[
			Cell(Row, SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "NoBorder")
			.ContentPadding(FMargin(4.f, 0.f))
			.ToolTipText(Tr(TEXT("Remove"), TEXT("移除")))
			.OnClicked_Lambda([this, Index, Row]()
			{
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::RemoveNameRow(*Target, std::size_t(Row)); } });
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("×"))).ColorAndOpacity(FSlateColor::UseSubduedForeground())
			])
		];
	}
	// A new row: the prefix first, then the type that gets it.
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[ Summary ]
		+ SVerticalBox::Slot().AutoHeight()[ Rows ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Visibility_Lambda([CountShown]() { return CountShown() == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text(Tr(TEXT("No type matches."), TEXT("没有匹配的类型。")))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				MakeValueBox(NewPrefix, Tr(TEXT("prefix for the new type"), TEXT("新类型的前缀")), 180, [](const FString&) { return FText::GetEmpty(); }, [this](const FString& Text) { NewPrefix = Text; })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeClassButton(Tr(TEXT("Add type..."), TEXT("添加类型…")), [this, Index](const FString& ClassPath)
				{
					if (NewPrefix.IsEmpty())
					{
						Notice = Tr(TEXT("Type the prefix first, then pick the type."), TEXT("先填前缀，再选类型。"));
						RequestRebuild();
						return;
					}
					const std::string Class = ToUtf8(ClassPath);
					const std::string Prefix = ToUtf8(NewPrefix);
					NewPrefix.Reset();
					Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::AddNameRow(*Target, Class, Prefix, std::string()); } });
				})
			]
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeRules(int32 Index, const AssetDoctor::FStandard& Standard)
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[ SectionTitle(Tr(TEXT("Rules"), TEXT("规则"))) ];
	for (const AssetDoctor::FRule& Rule : Standard.Rules)
	{
		Box->AddSlot().AutoHeight()[ MakeRuleRow(Index, Rule) ];
	}
	return Box;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeRuleRow(int32 Index, const AssetDoctor::FRule& Rule)
{
	const AssetDoctor::FEntry& Entry = Model.Entries[std::size_t(Index)];
	const AssetDoctor::FRule* RulePtr = &Rule; // the descriptions are static
	const AssetDoctor::ERuleLevel Level = AssetDoctor::RuleLevelOf(Entry, Rule);
	const bool bOn = Level != AssetDoctor::ERuleLevel::Off;

	TArray<FChoice> Levels;
	for (const AssetDoctor::ERuleLevel Each : { AssetDoctor::ERuleLevel::Error, AssetDoctor::ERuleLevel::Warning, AssetDoctor::ERuleLevel::Info })
	{
		Levels.Add({ WithDefaultMark(LevelTitle(Each), Each == AssetDoctor::LevelOf(Rule.Severity)), Each == Level, [this, Index, RulePtr, Each]
		{
			Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::SetRuleSeverity(*Target, *RulePtr, Each); } });
		} });
	}

	// The title carries the tags; the tick and the title are one control, so the whole title toggles the rule.
	const TSharedRef<SHorizontalBox> Title = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(RuleTitle(Rule)).ColorAndOpacity(bOn ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground())
		];
	if (Rule.bAutoFix)
	{
		Title->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[ MakeTag(Tr(TEXT("auto fix"), TEXT("可自动修复")), PageGood) ];
	}
	if (Rule.bDeep)
	{
		Title->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[ MakeTag(Tr(TEXT("deep"), TEXT("深度")), FSlateColor::UseSubduedForeground()) ];
	}

	return SNew(SBox).HeightOverride(RuleRowHeight)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.Padding(FMargin(8.f, 0.f, 0.f, 0.f))
			.IsChecked(bOn ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
			.ToolTipText(FText::Format(INVTEXT("{0}\n{1}"), FText::FromString(FromUtf8(Rule.Id)), Tr(Rule.Why)))
			.OnCheckStateChanged_Lambda([this, Index, RulePtr](ECheckBoxState State)
			{
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = MutableEntryAt(Profile, Index)) { AssetDoctor::SetRuleOn(*Target, *RulePtr, State == ECheckBoxState::Checked); } });
			})
			[
				Title
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			// Off says "Off" in the subdued colour and cannot be opened; on says its level, coloured, with the default marked.
			MakeLevelDropdown(bOn ? WithDefaultMark(LevelTitle(Level), Level == AssetDoctor::LevelOf(Rule.Severity)) : Tr(TEXT("Off"), TEXT("关")), LevelColor(Level), MoveTemp(Levels), bOn)
		]
	];
}

// ---------------------------------------------------------------- the other two panes

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeExcludedPane()
{
	TArray<FChip> Chips;
	for (const std::string& Folder : Model.ExcludedFolders)
	{
		Chips.Add({ FromUtf8(Folder), [this, Folder]
		{
			Edit([&](AssetDoctor::FProfile& Profile) { AssetDoctor::RemoveSelectorItem(Profile.ExcludedFolders, Folder); });
		} });
	}
	return SNew(SVerticalBox)
		.IsEnabled(!IsReadOnly())
		+ SVerticalBox::Slot().AutoHeight()[ PaneTitle(Tr(TEXT("Excluded folders"), TEXT("不检查的文件夹"))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			Subdued(Tr(TEXT("Nothing in these folders, or below them, is checked."), TEXT("这些文件夹和里面的所有资产都不检查。")))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
		[
			MakeChips(FText::GetEmpty(), Chips, Tr(TEXT("none"), TEXT("没有")),
			{
				MakeFolderButton([this](const FString& Path)
				{
					const std::string Utf8 = ToUtf8(Path);
					Edit([&](AssetDoctor::FProfile& Profile) { AssetDoctor::AddSelectorItem(Profile.ExcludedFolders, Utf8, true); });
				})
			})
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeMorePane()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ PaneTitle(Tr(TEXT("More"), TEXT("更多"))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ SectionTitle(Tr(TEXT("Ignored"), TEXT("忽略"))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			Subdued(FText::Format(Tr(TEXT("Ignored assets {0} · ignored single issues {1}. The \"Ignore\" button on the results page writes here."),
				TEXT("忽略的资产 {0} · 忽略的单条问题 {1}。结果页的“忽略”写进这里。")), int32(Model.IgnoredAssets.size()), int32(Model.IgnoredIssues.size())))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ SectionTitle(Tr(TEXT("Priority"), TEXT("优先级"))) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			Subdued(Tr(TEXT("The most specific row wins and replaces the others: a deeper folder first, then a row that names asset types, then the one further down. A standard with no row uses its built-in default."),
				TEXT("更具体的条目自动优先、整条替换：文件夹限定越深越优先；同深时限定了资产类型的优先；仍相同时排在后面的优先。没出现的规范用内置默认。")))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
		[
			SNew(SExpandableArea)
			.InitiallyCollapsed(true)
			.AreaTitle(HasFile() ? Tr(TEXT("Profile.json (what is saved)"), TEXT("Profile.json（保存的内容）"))
				: Tr(TEXT("Profile.json (not written yet: this is what the defaults amount to)"), TEXT("Profile.json（还没写出，下面是内置默认等价的内容）")))
			.BodyContent()
			[
				SNew(SMultiLineEditableTextBox).IsReadOnly(true).Text(FText::FromString(ProfileText()))
			]
		];
}
