// Copyright Bullet.S. MIT License.

#include "SAssetDoctorRulesPage.h"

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
#include "UObject/Class.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using AssetDoctor::FromUtf8;
using AssetDoctor::ToUtf8;
using AssetDoctor::Tr;

// A named namespace: a unity build merges this file with the panel, which has its own helpers and colors.
namespace RulesPageLocal
{
	const FLinearColor PageWarning(1.f, 0.6f, 0.3f);
	const FLinearColor PageError(1.f, 0.37f, 0.37f);
	const FLinearColor PageInfo(0.44f, 0.7f, 1.f);

	// The columns of the overview table and of its header, so they line up.
	constexpr float ColumnScope = 0.30f;
	constexpr float ColumnStandard = 0.20f;
	constexpr float ColumnParams = 0.38f;
	constexpr float ColumnRules = 0.12f;

	const TCHAR* const ProfileName = TEXT("Config/AssetDoctorOne/Profile.json");

	AssetDoctor::FEntry* EntryAt(AssetDoctor::FProfile& Profile, int32 Index)
	{
		return Index >= 0 && std::size_t(Index) < Profile.Entries.size() ? &Profile.Entries[std::size_t(Index)] : nullptr;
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

	TSharedRef<SWidget> Subdued(const FText& Text)
	{
		return SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).AutoWrapText(true).Text(Text);
	}

	const FLinearColor PageGood(0.37f, 0.85f, 0.48f);

	// The greys of the prototype (docs/design/ui-v2.html), so rows, the open row and its editor read apart from the panel.
	constexpr uint8 ShadeHeader = 0x2f;
	constexpr uint8 ShadeRow = 0x1f;
	constexpr uint8 ShadeRowHover = 0x26;
	constexpr uint8 ShadeRowOpen = 0x2a;
	constexpr uint8 ShadeEditor = 0x1b;
	constexpr uint8 ShadeStrip = 0x20;

	// Labels in front of the editor's fields share one width, so the controls after them line up in a column.
	constexpr float LabelWidth = 140.f;
	// A severity dropdown keeps one width whatever it says, so a column of them lines up.
	constexpr float LevelWidth = 150.f;
	// Wide enough for the longest built-in label, "Blueprint, parent GameplayCueNotify_Actor".
	constexpr float NameLabelWidth = 300.f;

	const FSlateBrush* Shade(uint8 Grey)
	{
		static TMap<uint8, TUniquePtr<FSlateColorBrush>> Brushes;
		TUniquePtr<FSlateColorBrush>& Brush = Brushes.FindOrAdd(Grey);
		if (!Brush)
		{
			Brush = MakeUnique<FSlateColorBrush>(FLinearColor::FromSRGBColor(FColor(Grey, Grey, Grey)));
		}
		return Brush.Get();
	}

	/** A pill behind a chip: darker than the editor, with a thin outline. */
	const FSlateBrush* ChipBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::FromSRGBColor(FColor(0x0f, 0x0f, 0x0f)), 10.f, FLinearColor::FromSRGBColor(FColor(0x3a, 0x3a, 0x3a)), 1.f);
		return &Brush;
	}

	/** A tag's background: its text color, faint. */
	const FSlateBrush* TagBrush(const FLinearColor& Color)
	{
		static TArray<TPair<FLinearColor, TUniquePtr<FSlateRoundedBoxBrush>>> Brushes;
		for (const TPair<FLinearColor, TUniquePtr<FSlateRoundedBoxBrush>>& Each : Brushes)
		{
			if (Each.Key == Color)
			{
				return Each.Value.Get();
			}
		}
		Brushes.Emplace(Color, MakeUnique<FSlateRoundedBoxBrush>(FLinearColor(Color.R, Color.G, Color.B, 0.15f), 3.f));
		return Brushes.Last().Value.Get();
	}

	TSharedRef<SWidget> FieldLabel(const FText& Text)
	{
		return SNew(SBox).WidthOverride(LabelWidth)[ SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(Text) ];
	}

	TSharedRef<SWidget> SectionTitle(const FText& Text)
	{
		return SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Font(FAppStyle::GetFontStyle("BoldFont")).Text(Text);
	}

	TSharedRef<SWidget> MakeTag(const FText& Text, const FLinearColor& Color)
	{
		return SNew(SBorder)
			.BorderImage(TagBrush(Color))
			.Padding(FMargin(6.f, 1.f))
			[
				SNew(STextBlock).Text(Text).ColorAndOpacity(Color).Font(FAppStyle::GetFontStyle("SmallFont"))
			];
	}
}

using namespace RulesPageLocal;

// ---------------------------------------------------------------- state

void SAssetDoctorRulesPage::Construct(const FArguments& InArgs)
{
	OnProfileChanged = InArgs._OnProfileChanged;
	ChildSlot
	[
		SAssignNew(Scroll, SScrollBox)
	];
	Reload();
	Rebuild();
}

void SAssetDoctorRulesPage::Reload()
{
	Loaded = FAssetDoctorProfileStore::LoadWithInfo();
	Model = Loaded.Profile;
	if (Expanded >= int32(Model.Entries.size()))
	{
		Expanded = INDEX_NONE;
	}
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
	AddStep = 0;
	AddStandard.Reset();
	AddFolders.Reset();
	AddTypes.Reset();
}

FString SAssetDoctorRulesPage::ParamKey(int32 Index, const AssetDoctor::FParam& Param)
{
	return FString::Printf(TEXT("%d|%s"), Index, *FromUtf8(Param.Id));
}

bool SAssetDoctorRulesPage::IsCustomShown(int32 Index, const AssetDoctor::FParam& Param) const
{
	return Index >= 0 && std::size_t(Index) < Model.Entries.size()
		&& (AssetDoctor::SelectedOption(Model.Entries[std::size_t(Index)], Param) < 0 || CustomChosen.Contains(ParamKey(Index, Param)));
}

FText SAssetDoctorRulesPage::StandardTitle(const AssetDoctor::FStandard& Standard) const
{
	const FText Title = Tr(Standard.Title);
	return IsDeepStandard(Standard) ? FText::Format(Tr(TEXT("{0} (deep scan)"), TEXT("{0}（深度检查）")), Title) : Title;
}

FText SAssetDoctorRulesPage::ScopeText(const AssetDoctor::FEntry& Entry) const
{
	if (Entry.Folders.empty() && Entry.AssetClasses.empty())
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

FText SAssetDoctorRulesPage::SummaryText(const AssetDoctor::FEntry& Entry) const
{
	const AssetDoctor::FStandard* Standard = AssetDoctor::FindStandard(Entry.Standard);
	if (!Standard || Standard->Params.empty())
	{
		return FText::FromString(TEXT("—"));
	}
	TArray<FString> Parts;
	for (const AssetDoctor::FParam& Param : Standard->Params)
	{
		Parts.Add(Tr(Param.Title).ToString() + TEXT(": ") + FromUtf8(AssetDoctor::ParamLabel(Entry, Param, AssetDoctor::IsChinese())));
	}
	return FText::FromString(FString::Join(Parts, TEXT(" · ")));
}

FString SAssetDoctorRulesPage::ProfileText() const
{
	return FromUtf8(AssetDoctor::ToProfileText(AssetDoctor::WriteProfile(Model)));
}

// ---------------------------------------------------------------- small widgets

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeDropdown(const FText& Current, TArray<FChoice> Choices, bool bEnabled, float Width)
{
	return SNew(SBox)
		.MinDesiredWidth(120.f)
		.WidthOverride(Width > 0.f ? FOptionalSize(Width) : FOptionalSize())
		[
			SNew(SComboButton)
			.IsEnabled(bEnabled)
			.ButtonContent()
			[
				SNew(STextBlock).Text(Current)
			]
			.OnGetMenuContent_Lambda([Choices]() -> TSharedRef<SWidget>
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
			})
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

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeChips(const TArray<FString>& Items, TFunction<void(const FString&)> OnRemove, const FText& WhenEmpty, const TSharedRef<SWidget>& Button) const
{
	// The button flows right after the chips, next to what it adds to, instead of at the far edge.
	const TSharedRef<SWrapBox> Chips = SNew(SWrapBox).UseAllottedSize(true);
	if (Items.Num() == 0)
	{
		Chips->AddSlot().Padding(FMargin(0.f, 0.f, 10.f, 4.f)).VAlign(VAlign_Center)
		[
			SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(WhenEmpty)
		];
	}
	for (const FString& Item : Items)
	{
		Chips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 4.f))
		[
			SNew(SBorder)
			.BorderImage(ChipBrush())
			.Padding(FMargin(10.f, 1.f, 4.f, 1.f))
			.ToolTipText(FText::FromString(Item))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(FromUtf8(AssetDoctor::SelectorLabel(ToUtf8(Item)))))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "NoBorder")
					.ContentPadding(FMargin(4.f, 0.f))
					.ToolTipText(Tr(TEXT("Remove"), TEXT("移除")))
					.OnClicked_Lambda([OnRemove, Item]() { OnRemove(Item); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("×")))
					]
				]
			]
		];
	}
	Chips->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 4.f)).VAlign(VAlign_Center)[ Button ];
	return Chips;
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
	const float Offset = Scroll->GetScrollOffset();
	Scroll->ClearChildren();
	Scroll->AddSlot().Padding(8.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MakeToolbar() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeNotices() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeAddPanel() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[ MakeTable() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[ MakeFooter() ]
	];
	Scroll->SetScrollOffset(Offset);
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeToolbar()
{
	// Without a file the profile is the built-in one, unless the project still carries changes in its old settings.
	const bool bFromSettings = !HasFile() && ProfileText() != FromUtf8(AssetDoctor::ToProfileText(AssetDoctor::WriteProfile(AssetDoctor::DefaultProfile())));
	const FText State = HasFile()
		? FText::Format(Tr(TEXT("{0} · changes are saved here at once (checked out / marked for add)"), TEXT("{0} · 改动立即保存到这里（自动签出 / 标记添加）")), FText::FromString(ProfileName))
		: bFromSettings
			? Tr(TEXT("No file · the project settings are in force and shown here as rows. The first change writes them all to Config/AssetDoctorOne/Profile.json."),
				TEXT("没有配置文件 · 现在生效的是项目设置，下面按行显示。第一次改动会把它们全部写进 Config/AssetDoctorOne/Profile.json。"))
			: Tr(TEXT("No file · using the built-in defaults. The first change creates Config/AssetDoctorOne/Profile.json."),
				TEXT("没有配置文件 · 使用插件内置默认。第一次改动会创建 Config/AssetDoctorOne/Profile.json。"));
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(State)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.IsEnabled(!IsReadOnly())
				.Text(Tr(TEXT("+ Add row"), TEXT("＋ 加一行")))
				.ToolTipText(Tr(TEXT("Add a row: pick a standard, then where it applies."), TEXT("加一行：先选规范，再选管哪些资产。")))
				.OnClicked_Lambda([this]()
				{
					AddStep = AddStep == 0 ? 1 : 0;
					AddStandard.Reset();
					AddFolders.Reset();
					AddTypes.Reset();
					RequestRebuild();
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.IsEnabled(HasFile())
				.Text(Tr(TEXT("Restore defaults"), TEXT("恢复默认")))
				.ToolTipText(Tr(TEXT("Delete Profile.json and go back to the built-in defaults."), TEXT("删除 Profile.json，回到插件内置默认。")))
				.OnClicked_Lambda([this]() { bRestoreAsk = true; RequestRebuild(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(Shade(ShadeStrip))
			.Padding(FMargin(8.f, 6.f))
			.Visibility(bRestoreAsk ? EVisibility::Visible : EVisibility::Collapsed)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).AutoWrapText(true)
					.Text(Tr(TEXT("Delete Config/AssetDoctorOne/Profile.json and go back to the built-in defaults?"), TEXT("删除 Config/AssetDoctorOne/Profile.json，回到插件内置默认？")))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Restore"), TEXT("恢复默认")))
					.OnClicked_Lambda([this]()
					{
						const FAssetDoctorProfileStore::FWriteResult Result = FAssetDoctorProfileStore::RestoreDefault();
						bRestoreAsk = false;
						Notice = Result.Notice;
						Expanded = INDEX_NONE;
						CustomChosen.Reset();
						CancelAdd();
						Reload();
						RequestRebuild();
						OnProfileChanged.ExecuteIfBound();
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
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
		Box->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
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
	return Box;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeAddPanel()
{
	if (AddStep == 0)
	{
		return SNullWidget::NullWidget;
	}
	const AssetDoctor::FStandard* Standard = AssetDoctor::FindStandard(ToUtf8(AddStandard));
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	if (AddStep == 1 || !Standard)
	{
		TArray<FChoice> Choices;
		for (const AssetDoctor::FStandard& Each : AssetDoctor::GetStandards())
		{
			const FString Id = FromUtf8(Each.Id);
			Choices.Add({ StandardTitle(Each), Id == AddStandard, [this, Id] { AddStandard = Id; RequestRebuild(); } });
		}
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[ SNew(STextBlock).Text(Tr(TEXT("1 / 2  Pick a standard"), TEXT("1 / 2  先选规范"))) ];
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
		[
			MakeDropdown(Standard ? StandardTitle(*Standard) : Tr(TEXT("Choose..."), TEXT("请选择…")), MoveTemp(Choices))
		];
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SButton)
			.IsEnabled(Standard != nullptr)
			.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
			.Text(Tr(TEXT("Next"), TEXT("下一步")))
			.OnClicked_Lambda([this]() { AddStep = 2; RequestRebuild(); return FReply::Handled(); })
		];
		Row->AddSlot().AutoWidth()
		[
			SNew(SButton).Text(Tr(TEXT("Cancel"), TEXT("取消"))).OnClicked_Lambda([this]() { CancelAdd(); RequestRebuild(); return FReply::Handled(); })
		];
	}
	else
	{
		TArray<FString> Scope = AddFolders;
		for (const FString& Type : AddTypes)
		{
			Scope.Add(Type);
		}
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(STextBlock).Text(FText::Format(Tr(TEXT("2 / 2  {0} applies to"), TEXT("2 / 2  {0} 管哪些")), StandardTitle(*Standard)))
		];
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeChips(Scope, [this](const FString& Item)
			{
				AddFolders.Remove(Item);
				AddTypes.Remove(Item);
				RequestRebuild();
			}, Tr(TEXT("Everything (pick folders or types to narrow it down)"), TEXT("全部资产（选文件夹或类型来缩小范围）")),
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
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
			})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
			[
			MakeClassButton(Tr(TEXT("Add type..."), TEXT("添加类型…")), [this](const FString& ClassPath)
			{
				AddTypes.AddUnique(ClassPath);
				RequestRebuild();
			})
			])
		];
		Row->AddSlot().AutoWidth().Padding(12.f, 0.f, 6.f, 0.f)
		[
			SNew(SButton).Text(Tr(TEXT("Back"), TEXT("上一步"))).OnClicked_Lambda([this]() { AddStep = 1; RequestRebuild(); return FReply::Handled(); })
		];
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
			.Text(Tr(TEXT("Add"), TEXT("添加")))
			.OnClicked_Lambda([this]()
			{
				const std::string StandardId = ToUtf8(AddStandard);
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
					const std::size_t Index = AssetDoctor::AddEntry(Profile, StandardId, Folders, Types);
					NewIndex = Index == std::size_t(-1) ? INDEX_NONE : int32(Index);
				});
				if (NewIndex != INDEX_NONE)
				{
					Expanded = NewIndex; // the new row opens, so its parameters can be set at once
				}
				CancelAdd();
				RequestRebuild();
				return FReply::Handled();
			})
		];
		Row->AddSlot().AutoWidth()
		[
			SNew(SButton).Text(Tr(TEXT("Cancel"), TEXT("取消"))).OnClicked_Lambda([this]() { CancelAdd(); RequestRebuild(); return FReply::Handled(); })
		];
	}
	return SNew(SBorder)
		.BorderImage(Shade(ShadeStrip))
		.Padding(FMargin(8.f, 6.f))
		[
			Row
		];
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeTable()
{
	const TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
	Table->AddSlot().AutoHeight()
	[
		SNew(SBorder)
		.BorderImage(Shade(ShadeHeader))
		.Padding(FMargin(8.f, 4.f))
		[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(ColumnScope)[ Subdued(Tr(TEXT("Applies to"), TEXT("管哪些"))) ]
		+ SHorizontalBox::Slot().FillWidth(ColumnStandard)[ Subdued(Tr(TEXT("Standard"), TEXT("规范"))) ]
		+ SHorizontalBox::Slot().FillWidth(ColumnParams)[ Subdued(Tr(TEXT("Scheme / key parameters"), TEXT("方案 / 关键参数"))) ]
		+ SHorizontalBox::Slot().FillWidth(ColumnRules)[ Subdued(Tr(TEXT("Rules on"), TEXT("开着的规则"))) ]
		]
	];
	for (int32 Index = 0; Index < int32(Model.Entries.size()); ++Index)
	{
		// The 1 px gap shows the panel between rows as a separator line.
		Table->AddSlot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)[ MakeEntryRow(Index) ];
		if (Index == Expanded)
		{
			Table->AddSlot().AutoHeight()[ MakeEditor(Index) ];
		}
	}
	return Table;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeEntryRow(int32 Index)
{
	const AssetDoctor::FEntry& Entry = Model.Entries[std::size_t(Index)];
	const AssetDoctor::FStandard* Standard = AssetDoctor::FindStandard(Entry.Standard);
	const FText StandardName = Standard ? StandardTitle(*Standard) : FText::FromString(FromUtf8(Entry.Standard));
	const FText Count = !Entry.bEnabled ? Tr(TEXT("off"), TEXT("关"))
		: FText::FromString(FString::Printf(TEXT("%d / %d"), AssetDoctor::CountRulesOn(Entry), Standard ? int32(Standard->Rules.size()) : 0));
	const FSlateColor Color = Entry.bEnabled ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground();
	const bool bOpen = Index == Expanded;
	TSharedPtr<SBorder> Fill;
	const TSharedRef<SButton> Button = SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f))
		.OnClicked_Lambda([this, Index]()
		{
			Expanded = Expanded == Index ? INDEX_NONE : Index;
			RequestRebuild();
			return FReply::Handled();
		})
		[
			SAssignNew(Fill, SBorder)
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(ColumnScope).VAlign(VAlign_Center)
				[
					SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(Color).Text(ScopeText(Entry))
				]
				+ SHorizontalBox::Slot().FillWidth(ColumnStandard).VAlign(VAlign_Center)
				[
					// An image: the editor font has no arrow glyph (▸ / ▾) and would draw a box.
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SImage).ColorAndOpacity(Color).Image(FAppStyle::GetBrush(Index == Expanded ? "TreeArrow_Expanded" : "TreeArrow_Collapsed"))
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(Color).Text(StandardName)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(ColumnParams).VAlign(VAlign_Center)
				[
					SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(Entry.bEnabled ? SummaryText(Entry) : Tr(TEXT("This standard is switched off here"), TEXT("这一条把整套规范关了")))
				]
				+ SHorizontalBox::Slot().FillWidth(ColumnRules).VAlign(VAlign_Center)
				[
					SNew(STextBlock).ColorAndOpacity(Color).Text(Count)
				]
			]
		];
	const TWeakPtr<SButton> Weak = Button;
	Fill->SetBorderImage(TAttribute<const FSlateBrush*>::CreateLambda([Weak, bOpen]()
	{
		const TSharedPtr<SButton> Pinned = Weak.Pin();
		return Shade(bOpen ? ShadeRowOpen : Pinned.IsValid() && Pinned->IsHovered() ? ShadeRowHover : ShadeRow);
	}));
	return Button;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeEditor(int32 Index)
{
	const AssetDoctor::FEntry& Entry = Model.Entries[std::size_t(Index)];
	const AssetDoctor::FStandard* Standard = AssetDoctor::FindStandard(Entry.Standard);
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (!Standard)
	{
		return Box;
	}

	// Standard and on / off
	TArray<FChoice> Standards;
	for (const AssetDoctor::FStandard& Each : AssetDoctor::GetStandards())
	{
		const std::string Id = Each.Id;
		Standards.Add({ StandardTitle(Each), Id == Entry.Standard, [this, Index, Id]
		{
			CustomChosen.Reset();
			Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::ChangeStandard(*Target, Id); } });
		} });
	}
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ FieldLabel(Tr(TEXT("Standard"), TEXT("规范"))) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 16.f, 0.f)[ MakeDropdown(StandardTitle(*Standard), MoveTemp(Standards)) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.IsChecked(Entry.bEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
			.OnCheckStateChanged_Lambda([this, Index](ECheckBoxState State)
			{
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { Target->bEnabled = State == ECheckBoxState::Checked; } });
			})
			[
				SNew(STextBlock).Text(Tr(TEXT("On"), TEXT("启用这一条")))
			]
		]
	];

	// Where it applies
	TArray<FString> Folders;
	for (const std::string& Folder : Entry.Folders)
	{
		Folders.Add(FromUtf8(Folder));
	}
	TArray<FString> Types;
	for (const std::string& Type : Entry.AssetClasses)
	{
		Types.Add(FromUtf8(Type));
	}
	Box->AddSlot().AutoHeight().Padding(0.f, 2.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ FieldLabel(Tr(TEXT("Folders"), TEXT("文件夹"))) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeChips(Folders, [this, Index](const FString& Item)
			{
				const std::string Utf8 = ToUtf8(Item);
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::RemoveSelectorItem(Target->Folders, Utf8); } });
			}, Tr(TEXT("All folders"), TEXT("全部文件夹")), MakeFolderButton([this, Index](const FString& Path)
			{
				const std::string Utf8 = ToUtf8(Path);
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::AddSelectorItem(Target->Folders, Utf8, true); } });
			}))
		]
	];
	Box->AddSlot().AutoHeight().Padding(0.f, 2.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ FieldLabel(Tr(TEXT("Asset types"), TEXT("资产类型"))) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeChips(Types, [this, Index](const FString& Item)
			{
				const std::string Utf8 = ToUtf8(Item);
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::RemoveSelectorItem(Target->AssetClasses, Utf8); } });
			}, Tr(TEXT("All types"), TEXT("全部类型")), MakeClassButton(Tr(TEXT("Add type..."), TEXT("添加类型…")), [this, Index](const FString& ClassPath)
			{
				const std::string Utf8 = ToUtf8(ClassPath);
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::AddSelectorItem(Target->AssetClasses, Utf8, false); } });
			}))
		]
	];

	// Parameters
	if (!Standard->Params.empty())
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[ SectionTitle(Tr(TEXT("Parameters"), TEXT("参数"))) ];
		for (const AssetDoctor::FParam& Param : Standard->Params)
		{
			Box->AddSlot().AutoHeight().Padding(0.f, 2.f)[ MakeParamEditor(Index, Param) ];
		}
	}

	// Rules
	Box->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[ SectionTitle(Tr(TEXT("Rules"), TEXT("规则"))) ];
	for (const AssetDoctor::FRule& Rule : Standard->Rules)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[ MakeRuleRow(Index, Rule) ];
	}

	Box->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton).Text(Tr(TEXT("Collapse"), TEXT("收起"))).OnClicked_Lambda([this]() { Expanded = INDEX_NONE; RequestRebuild(); return FReply::Handled(); })
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ SNullWidget::NullWidget ]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton)
			.Text(Tr(TEXT("Remove this row"), TEXT("删除这一行")))
			.OnClicked_Lambda([this, Index]()
			{
				Expanded = INDEX_NONE;
				CustomChosen.Reset();
				Edit([&](AssetDoctor::FProfile& Profile) { AssetDoctor::RemoveEntry(Profile, std::size_t(Index)); });
				return FReply::Handled();
			})
		]
	];

	return SNew(SBorder)
		.BorderImage(Shade(ShadeEditor))
		.Padding(FMargin(28.f, 10.f, 14.f, 14.f))
		.IsEnabled(!IsReadOnly())
		[
			Box
		];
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
			Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::SetRuleSeverity(*Target, *RulePtr, Each); } });
		} });
	}

	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		SNew(SCheckBox)
		.IsChecked(bOn ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
		.OnCheckStateChanged_Lambda([this, Index, RulePtr](ECheckBoxState State)
		{
			Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::SetRuleOn(*Target, *RulePtr, State == ECheckBoxState::Checked); } });
		})
	];
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 8.f, 0.f)
	[
		SNew(STextBlock).Text(FText::FromString(FromUtf8(Rule.Id))).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Font(FAppStyle::GetFontStyle("SmallFont"))
	];
	Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
	[
		SNew(STextBlock).Text(Tr(Rule.Title)).ToolTipText(Tr(Rule.Why)).AutoWrapText(true)
	];
	if (Rule.bDeep)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[ MakeTag(Tr(TEXT("deep scan"), TEXT("深度检查")), PageInfo) ];
	}
	if (Rule.bAutoFix)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[ MakeTag(Tr(TEXT("auto fix"), TEXT("可自动修复")), PageGood) ];
	}
	Row->AddSlot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
	[
		MakeDropdown(WithDefaultMark(LevelTitle(bOn ? Level : AssetDoctor::LevelOf(Rule.Severity)), bOn && Level == AssetDoctor::LevelOf(Rule.Severity)), MoveTemp(Levels), bOn, LevelWidth)
	];
	return Row;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeParamEditor(int32 Index, const AssetDoctor::FParam& Param)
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
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::ChooseOption(*Target, *ParamPtr, Option); } });
			} });
	}
	if (Kind != AssetDoctor::ECustomKind::None)
	{
		Choices.Add({ Tr(TEXT("Custom..."), TEXT("自定义…")), bCustom, [this, Index, ParamPtr, Key]
		{
			CustomChosen.Add(Key);
			Edit([&](AssetDoctor::FProfile& Profile)
			{
				if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index))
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
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[ FieldLabel(Tr(Param.Title)) ];
	Line->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[ MakeDropdown(Current, MoveTemp(Choices)) ];
	if (bCustom && Kind != AssetDoctor::ECustomKind::Table)
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeValueBox(FromUtf8(AssetDoctor::CustomText(Entry, Param)), CustomHint(Kind), 220,
				[ParamPtr, Kind](const FString& Text) { return AssetDoctor::IsValidCustomText(*ParamPtr, ToUtf8(Text)) ? FText::GetEmpty() : CustomHint(Kind); },
				[this, Index, ParamPtr](const FString& Text)
				{
					const std::string Utf8 = ToUtf8(Text);
					Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::SetCustomText(*Target, *ParamPtr, Utf8); } });
				})
		];
	}
	Box->AddSlot().AutoHeight()[ Line ];
	if (bCustom && Kind == AssetDoctor::ECustomKind::Table)
	{
		Box->AddSlot().AutoHeight().Padding(LabelWidth, 4.f, 0.f, 4.f)[ MakeNameTable(Index, Param) ];
	}
	return Box;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeNameTable(int32 Index, const AssetDoctor::FParam& Param)
{
	const AssetDoctor::FEntry& Entry = Model.Entries[std::size_t(Index)];
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 Row = 0; Row < int32(Entry.NameTable.size()); ++Row)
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
		Box->AddSlot().AutoHeight().Padding(0.f, 1.f)
		[
			// A fixed label column keeps each type next to its boxes instead of across the whole width.
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(NameLabelWidth)[ SNew(STextBlock).Text(Label).ToolTipText(FText::FromString(Tip)) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				MakeValueBox(FromUtf8(Each.Prefix), Tr(TEXT("prefix"), TEXT("前缀")), 100,
					[Suffix, Hint](const FString& Text) { return Text.IsEmpty() && Suffix.empty() ? Hint : FText::GetEmpty(); },
					[this, Index, Row](const FString& Text)
					{
						const std::string Utf8 = ToUtf8(Text);
						Edit([&](AssetDoctor::FProfile& Profile)
						{
							if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index))
							{
								if (std::size_t(Row) < Target->NameTable.size())
								{
									AssetDoctor::SetNameRow(*Target, std::size_t(Row), Utf8, Target->NameTable[std::size_t(Row)].Suffix);
								}
							}
						});
					})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				MakeValueBox(FromUtf8(Each.Suffix), Tr(TEXT("suffix"), TEXT("后缀")), 100,
					[Prefix, Hint](const FString& Text) { return Text.IsEmpty() && Prefix.empty() ? Hint : FText::GetEmpty(); },
					[this, Index, Row](const FString& Text)
					{
						const std::string Utf8 = ToUtf8(Text);
						Edit([&](AssetDoctor::FProfile& Profile)
						{
							if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index))
							{
								if (std::size_t(Row) < Target->NameTable.size())
								{
									AssetDoctor::SetNameRow(*Target, std::size_t(Row), Target->NameTable[std::size_t(Row)].Prefix, Utf8);
								}
							}
						});
					})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.ToolTipText(Tr(TEXT("Remove"), TEXT("移除")))
				.OnClicked_Lambda([this, Index, Row]()
				{
					Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::RemoveNameRow(*Target, std::size_t(Row)); } });
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("×")))
				]
			]
		];
	}
	// A new row: the prefix first, then the type that gets it.
	Box->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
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
				Edit([&](AssetDoctor::FProfile& Profile) { if (AssetDoctor::FEntry* Target = EntryAt(Profile, Index)) { AssetDoctor::AddNameRow(*Target, Class, Prefix, std::string()); } });
			})
		]
	];
	return Box;
}

TSharedRef<SWidget> SAssetDoctorRulesPage::MakeFooter()
{
	TArray<FString> Excluded;
	for (const std::string& Folder : Model.ExcludedFolders)
	{
		Excluded.Add(FromUtf8(Folder));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			Subdued(Tr(TEXT("The most specific row wins and replaces the others: a deeper folder first, then a row that names asset types, then the one further down. A standard with no row uses its built-in default."),
				TEXT("更具体的条目自动优先、整条替换：文件夹限定越深越优先；同深时限定了资产类型的优先；仍相同时排在后面的优先。没出现的规范用内置默认。")))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 2.f)
		[
			SNew(STextBlock).Text(Tr(TEXT("Excluded folders"), TEXT("排除的文件夹"))).Font(FAppStyle::GetFontStyle("BoldFont"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			.IsEnabled(!IsReadOnly())
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeChips(Excluded, [this](const FString& Item)
				{
					const std::string Utf8 = ToUtf8(Item);
					Edit([&](AssetDoctor::FProfile& Profile) { AssetDoctor::RemoveSelectorItem(Profile.ExcludedFolders, Utf8); });
				}, Tr(TEXT("none"), TEXT("没有")), MakeFolderButton([this](const FString& Path)
				{
					const std::string Utf8 = ToUtf8(Path);
					Edit([&](AssetDoctor::FProfile& Profile) { AssetDoctor::AddSelectorItem(Profile.ExcludedFolders, Utf8, true); });
				}))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			Subdued(FText::Format(Tr(TEXT("Ignored assets {0} · ignored single issues {1}. The \"Ignore\" button on the results page writes here."),
				TEXT("忽略的资产 {0} · 忽略的单条问题 {1}。结果页的“忽略”写进这里。")), int32(Model.IgnoredAssets.size()), int32(Model.IgnoredIssues.size())))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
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
