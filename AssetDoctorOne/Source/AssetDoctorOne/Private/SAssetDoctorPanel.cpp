// Copyright Bullet.S. MIT License.

#include "SAssetDoctorPanel.h"

#include "AssetDoctorOneSettings.h"
#include "AssetDoctorPlanner.h"
#include "AssetDoctorScanner.h"
#include "AssetDoctorStyle.h"
#include "AssetDoctorText.h"
#include "SAssetDoctorRulesPage.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Core/NameDiff.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "InputCoreTypes.h"
#include "IContentBrowserSingleton.h"
#include "ISettingsModule.h"
#include "Interfaces/IPluginManager.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Misc/EngineVersion.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Images/SImage.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"

using AssetDoctor::Tr;

namespace
{
	using namespace AssetDoctorStyle;

	const FLinearColor ColorGood = AssetDoctorStyle::Green();
	const FLinearColor ColorWarning = AssetDoctorStyle::Orange();
	const FLinearColor ColorError = AssetDoctorStyle::Red();
	const FLinearColor ColorInfo = AssetDoctorStyle::Info();

	FLinearColor SeverityColor(EAssetDoctorSeverity Severity)
	{
		return Severity == EAssetDoctorSeverity::Error ? ColorError : Severity == EAssetDoctorSeverity::Warning ? ColorWarning : ColorInfo;
	}

	FLinearColor BannerColor(EAssetDoctorBannerKind Kind)
	{
		switch (Kind)
		{
		case EAssetDoctorBannerKind::Error: return ColorError;
		case EAssetDoctorBannerKind::Warning: return ColorWarning;
		case EAssetDoctorBannerKind::Info: return ColorInfo;
		default: return ColorGood;
		}
	}

	/** The prototype's sizes in points: 15 px titles = 11, 12 px small text = 9, 11 px tags = 8. */
	FSlateFontInfo PanelFont(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	/** Item rows: the list's grey, a lighter grey under the pointer, a muted selection (selection only feeds the context menu). */
	const FTableRowStyle& ItemRowStyle()
	{
		static const FTableRowStyle Style = []
		{
			FTableRowStyle Row = FAppStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");
			Row.SetEvenRowBackgroundBrush(*Flat(GreyRow)).SetOddRowBackgroundBrush(*Flat(GreyRow))
				.SetEvenRowBackgroundHoveredBrush(*Flat(GreyRowHover)).SetOddRowBackgroundHoveredBrush(*Flat(GreyRowHover))
				.SetActiveBrush(*Flat(GreySelected)).SetActiveHoveredBrush(*Flat(GreySelected))
				.SetInactiveBrush(*Flat(GreySelected)).SetInactiveHoveredBrush(*Flat(GreySelected))
				.SetActiveHighlightedBrush(*Flat(GreySelected)).SetInactiveHighlightedBrush(*Flat(GreySelected));
			return Row;
		}();
		return Style;
	}

	/** Group headers and their "how to fix" band: one flat grey, whatever the pointer or the selection does. */
	const FTableRowStyle& GroupRowStyle()
	{
		static const FTableRowStyle Style = []
		{
			const FSlateBrush& Header = *Flat(GreyHeader);
			FTableRowStyle Row = FAppStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");
			Row.SetEvenRowBackgroundBrush(Header).SetOddRowBackgroundBrush(Header)
				.SetEvenRowBackgroundHoveredBrush(Header).SetOddRowBackgroundHoveredBrush(Header)
				.SetActiveBrush(Header).SetActiveHoveredBrush(Header).SetInactiveBrush(Header).SetInactiveHoveredBrush(Header)
				.SetActiveHighlightedBrush(Header).SetInactiveHighlightedBrush(Header);
			return Row;
		}();
		return Style;
	}

	/** The health score as a ring (docs/design/ui-v2.html): a grey track with a coloured arc from twelve o'clock, clockwise. */
	class SHealthRing : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHealthRing) {}
			SLATE_ATTRIBUTE(float, Percent)
			SLATE_ATTRIBUTE(FSlateColor, Color)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Percent = InArgs._Percent;
			Color = InArgs._Color;
		}

		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(46.f, 46.f);
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements,
			int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const FVector2D Size = AllottedGeometry.GetLocalSize();
			const float Thickness = 5.f;
			const float Radius = float(FMath::Min(Size.X, Size.Y)) * 0.5f - Thickness * 0.5f;
			const FVector2f Center(float(Size.X) * 0.5f, float(Size.Y) * 0.5f);
			const ESlateDrawEffect Effect = ShouldBeEnabled(bParentEnabled) ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
			const auto Arc = [&](float Fraction)
			{
				const int32 Segments = FMath::Max(2, FMath::CeilToInt(64.f * Fraction));
				TArray<FVector2f> Points;
				Points.Reserve(Segments + 1);
				for (int32 Index = 0; Index <= Segments; ++Index)
				{
					const float Angle = -HALF_PI + 2.f * PI * Fraction * float(Index) / float(Segments);
					Points.Add(Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
				}
				return Points;
			};
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Arc(1.f), Effect,
				FLinearColor::FromSRGBColor(GreyLine) * InWidgetStyle.GetColorAndOpacityTint(), true, Thickness);
			const float Fraction = FMath::Clamp(Percent.Get(0.f), 0.f, 1.f);
			if (Fraction > 0.f)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Arc(Fraction), Effect,
					Color.Get().GetSpecifiedColor() * InWidgetStyle.GetColorAndOpacityTint(), true, Thickness);
			}
			return LayerId + 1;
		}

	private:
		TAttribute<float> Percent;
		TAttribute<FSlateColor> Color;
	};

	/**
	 * A new name with the characters that differ from the current name on a tinted background (prototype ".new mark"):
	 * green, or orange while the name cannot be used. Rebuilds itself when the name or its state changes.
	 */
	class SNameDiff : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNameDiff) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TSharedPtr<FAssetDoctorItem> InItem)
		{
			Item = InItem;
			ChildSlot[ SAssignNew(Box, SHorizontalBox) ];
			Rebuild();
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			if (Item->NewName != BuiltName || Item->Problem.IsEmpty() != bBuiltUsable)
			{
				Rebuild();
				// Tick runs inside Paint, after this frame's prepass: measure the new runs now, or they are drawn unlaid out for a frame.
				SlatePrepass(GetPrepassLayoutScaleMultiplier());
			}
		}

	private:
		void Rebuild()
		{
			BuiltName = Item->NewName;
			bBuiltUsable = Item->Problem.IsEmpty();
			Box->ClearChildren();
			const FLinearColor Plain = bBuiltUsable ? Green() : Orange();
			const FLinearColor Marked = bBuiltUsable ? GreenText() : OrangeText();
			const FString OldName = Item->Issue.Asset.AssetName.ToString();
			const std::vector<bool> Added = AssetDoctor::AddedMask(std::basic_string<TCHAR>(*OldName), std::basic_string<TCHAR>(*BuiltName));
			int32 Start = 0;
			while (Start < BuiltName.Len())
			{
				const bool bAdded = std::size_t(Start) < Added.size() && Added[std::size_t(Start)];
				int32 End = Start + 1;
				while (End < BuiltName.Len() && (std::size_t(End) < Added.size() && Added[std::size_t(End)]) == bAdded)
				{
					++End;
				}
				const FText Run = FText::FromString(BuiltName.Mid(Start, End - Start));
				if (bAdded)
				{
					Box->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder).BorderImage(Pill(Plain, 0.22f, 2.f)).Padding(FMargin(1.f, 0.f))
						[
							SNew(STextBlock).Text(Run).ColorAndOpacity(Marked).Font(FAppStyle::Get().GetFontStyle("NormalFontBold"))
						]
					];
				}
				else
				{
					Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 1.f))
					[
						SNew(STextBlock).Text(Run).ColorAndOpacity(Plain)
					];
				}
				Start = End;
			}
		}

		TSharedPtr<FAssetDoctorItem> Item;
		TSharedPtr<SHorizontalBox> Box;
		FString BuiltName;
		bool bBuiltUsable = true;
	};

	FString TypeName(const FAssetDoctorIssue& Issue)
	{
		return Issue.IsFolderIssue() ? Tr(TEXT("Folder"), TEXT("文件夹")).ToString() : Issue.Asset.AssetClassPath.GetAssetName().ToString();
	}

	FString DisplayName(const FAssetDoctorIssue& Issue)
	{
		return Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.AssetName.ToString();
	}

	/** "Naming · Separators" -> "Separators", for rows shown outside their rule group. */
	FText ShortRuleTitle(const FText& Title)
	{
		FString Left;
		FString Right;
		return Title.ToString().Split(TEXT(" · "), &Left, &Right) ? FText::FromString(Right) : Title;
	}

	/** A small borderless text button in the dim colour (row actions, "reset names"). */
	TSharedRef<SWidget> DimButton(const FText& Text, const FText& ToolTip, TFunction<void()> OnClick)
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(4.f, 1.f))
			.ToolTipText(ToolTip)
			.OnClicked_Lambda([OnClick] { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Text).Font(PanelFont(9)).ColorAndOpacity(FSlateColor::UseSubduedForeground())
			];
	}
}

void SAssetDoctorPanel::Construct(const FArguments& InArgs)
{
	Rules = FAssetDoctorScanner::GetRules();
	LoadLastScope();

	SAssignNew(RulesPage, SAssetDoctorRulesPage)
		.OnProfileChanged_Lambda([this] { bProfileChangedSinceScan = true; });

	const TSharedRef<SVerticalBox> ResultsPage = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MakeHealthBar() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeFilterBar() ]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SBorder)
			.BorderImage(Flat(GreyRow))
			.Padding(FMargin(0.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SAssignNew(ListView, SListView<FNodePtr>)
					.ListItemsSource(&Rows)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &SAssetDoctorPanel::MakeRow)
					.OnMouseButtonDoubleClick_Lambda([this](FNodePtr Node)
					{
						if (Node.IsValid() && Node->Item.IsValid())
						{
							OpenOrLocate(*Node->Item);
						}
						else if (Node.IsValid() && Node->IsGroup())
						{
							ToggleGroup(Node);
						}
					})
					.OnContextMenuOpening(this, &SAssetDoctorPanel::MakeContextMenu)
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(16.f, 48.f))
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this] { return Rows.Num() == 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					// All healthy: a big green check above the sentence.
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(SBox)
						.WidthOverride(32.f)
						.HeightOverride(32.f)
						.Visibility_Lambda([this] { return bHasScanned && Items.Num() == 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						[
							SNew(SImage).Image(FAppStyle::GetBrush("Icons.Check")).ColorAndOpacity(ColorGood)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Justification(ETextJustify::Center)
						.Text_Lambda([this]
						{
							if (!bHasScanned)
							{
								return Tr(TEXT("Check your assets against the project's conventions.\nNaming problems are fixed with one click; everything else comes with a how-to."),
									TEXT("按项目规范给资产做一次体检。\n命名问题一键修复，其他问题告诉你怎么改。"));
							}
							if (Items.Num() == 0)
							{
								return FText::Format(Tr(TEXT("All {0} assets are healthy."), TEXT("{0} 个资产全部健康。")), Report.NumAssets);
							}
							return Tr(TEXT("No issue matches the current filter."), TEXT("没有符合筛选条件的问题。"));
						})
					]
					// First run: the ways to start, as plain buttons.
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 10.f)
					[
						SNew(SHorizontalBox)
						.Visibility_Lambda([this] { return bHasScanned ? EVisibility::Collapsed : EVisibility::Visible; })
						+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
						[
							SNew(SButton)
							.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
							.Text(Tr(TEXT("Scan Whole Project"), TEXT("扫描整个项目")))
							.OnClicked_Lambda([this] { ScanProject(); return FReply::Handled(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
						[
							SNew(SButton)
							.Text(Tr(TEXT("Scan Content Browser Selection"), TEXT("扫描内容浏览器选中")))
							.OnClicked_Lambda([this] { ScanContentBrowserSelection(); return FReply::Handled(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
						[
							SNew(SButton)
							.Visibility_Lambda([this] { return LastFolders.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
							.ToolTipText_Lambda([this] { return FText::FromString(FString::Join(LastFolders, TEXT("\n"))); })
							.OnClicked_Lambda([this] { Scan(LastFolders, {}); return FReply::Handled(); })
							[
								SNew(SBox)
								.MaxDesiredWidth(260.f)
								[
									SNew(STextBlock)
									.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
									.Text_Lambda([this] { return FText::Format(Tr(TEXT("Last Time: {0}"), TEXT("上次：{0}")), GetLastFoldersLabel()); })
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Visibility_Lambda([this] { return bHasScanned ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Font(PanelFont(9))
						.Text(Tr(TEXT("Tip: right-click any folder or asset in the Content Browser > Check with Asset Doctor."),
							TEXT("也可以在内容浏览器里右键任意文件夹 / 资产 →“用 Asset Doctor 检查”。")))
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[ MakeBulkBar() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeBanner() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeProfileNotice() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakeFooter() ];

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ MakeTopBar() ]
		+ SVerticalBox::Slot().AutoHeight()[ MakePageBar() ]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SWidgetSwitcher)
			.WidgetIndex_Lambda([this] { return Page == EAssetDoctorPage::Rules ? 1 : 0; })
			+ SWidgetSwitcher::Slot()[ ResultsPage ]
			+ SWidgetSwitcher::Slot()[ RulesPage.ToSharedRef() ]
		]
	];
}

// ---------------------------------------------------------------- building

TSharedRef<SWidget> SAssetDoctorPanel::MakePageTab(EAssetDoctorPage TabPage, const FText& Label)
{
	// The prototype's .pages: plain text tabs, the current one in the normal colour over a 2 px accent line.
	return SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f))
		.Cursor(EMouseCursor::Hand)
		.OnClicked_Lambda([this, TabPage] { ShowPage(TabPage); return FReply::Handled(); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(14.f, 7.f))
			[
				SNew(STextBlock)
				.Text(Label)
				.ColorAndOpacity_Lambda([this, TabPage] { return Page == TabPage ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground(); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(2.f)
				[
					SNew(SBorder).BorderImage_Lambda([this, TabPage] { return Page == TabPage ? Flat(FColor(0x00, 0x70, 0xe0)) : Nothing(); })
				]
			]
		];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakePageBar()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(Flat(GreyTabs))
			.Padding(FMargin(10.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ MakePageTab(EAssetDoctorPage::Results, Tr(TEXT("Results"), TEXT("体检结果"))) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f, 0.f, 0.f)[ MakePageTab(EAssetDoctorPage::Rules, Tr(TEXT("Rules"), TEXT("规则"))) ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNullWidget::NullWidget ]
				// Your own settings, not the project's: kept small and out of the way of the tabs.
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					DimButton(Tr(TEXT("Preferences"), TEXT("偏好")),
						Tr(TEXT("Open Editor Preferences > Plugins > Asset Doctor One: your own settings. What the project checks is in Config/AssetDoctorOne/Profile.json."),
							TEXT("打开 编辑器偏好设置 > 插件 > Asset Doctor One：只影响你自己。项目检查什么写在 Config/AssetDoctorOne/Profile.json。")),
						[this] { OnOpenSettings(); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ];
}

void SAssetDoctorPanel::ShowPage(EAssetDoctorPage NewPage)
{
	if (NewPage == Page)
	{
		return;
	}
	Page = NewPage;
	if (Page == EAssetDoctorPage::Rules)
	{
		RulesPage->Refresh(); // "Ignore" wrote to the file while the page was away
	}
	else if (bProfileChangedSinceScan)
	{
		// What was ticked on the rules page decides what the results mean: scan again so the list is the one the profile gives.
		bProfileChangedSinceScan = false;
		if (bHasScanned)
		{
			Rescan();
		}
	}
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeTopBar()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 10.f, 4.f, 10.f)
		[
			SNew(SComboButton)
			.ComboButtonStyle(FAppStyle::Get(), "ComboButton")
			.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
			.ToolTipText(Tr(TEXT("Choose what to check: the whole project, the Content Browser selection or the last folders. Deep scan is in here too."),
				TEXT("选择检查范围：整个项目、内容浏览器选中、上次的文件夹。深度检查也在这里。")))
			.OnGetMenuContent(this, &SAssetDoctorPanel::MakeScanMenu)
			.ButtonContent()
			[
				SNew(STextBlock).Font(FAppStyle::Get().GetFontStyle("NormalFontBold")).Text(Tr(TEXT("Scan"), TEXT("扫描")))
			]
		]
		// What the last scan covered, as a chip (prototype .chip).
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
		[
			SNew(SBox)
			.MaxDesiredWidth(420.f)
			.Visibility_Lambda([this] { return bHasScanned ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SBorder)
				.BorderImage(ChipBrush())
				.Padding(FMargin(10.f, 2.f))
				[
					SNew(STextBlock)
					.Font(PanelFont(9))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Text_Lambda([this] { return FText::FromString(GetScopeLabel()); })
					.ToolTipText_Lambda([this] { return FText::FromString(GetScopeLabel()); })
				]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ SNullWidget::NullWidget ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 10.f)
		[
			SNew(SComboButton)
			.IsEnabled_Lambda([this] { return bHasScanned; })
			.OnGetMenuContent(this, &SAssetDoctorPanel::MakeExportMenu)
			.ButtonContent()
			[
				SNew(STextBlock).Text(Tr(TEXT("Export"), TEXT("导出")))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 10.f, 10.f, 10.f)
		[
			SNew(SButton)
			.ToolTipText(Tr(TEXT("Open the Rules page: what is checked, where, and how strictly."), TEXT("打开“规则”页：查什么、查哪里、多严格。")))
			.OnClicked_Lambda([this] { ShowPage(EAssetDoctorPage::Rules); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SImage).Image(FAppStyle::GetBrush("Icons.Settings")).ColorAndOpacity(FSlateColor::UseForeground())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Tr(TEXT("Rules"), TEXT("规则")))
				]
			]
		];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeScanMenu()
{
	FMenuBuilder Menu(true, nullptr);
	Menu.AddMenuEntry(
		Tr(TEXT("Whole Project (/Game)"), TEXT("整个项目 (/Game)")),
		Tr(TEXT("Check every asset in the project's content folder."), TEXT("检查项目内容目录下的所有资产。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::ScanProject)));
	Menu.AddMenuEntry(
		Tr(TEXT("Content Browser Selection (folders / assets)"), TEXT("内容浏览器当前选中的文件夹 / 资产")),
		Tr(TEXT("Check the folders and assets currently selected in the Content Browser."), TEXT("检查内容浏览器里当前选中的文件夹和资产。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::ScanContentBrowserSelection)));
	if (LastFolders.Num() > 0)
	{
		const TArray<FString> Recent = LastFolders;
		Menu.AddMenuEntry(
			FText::Format(Tr(TEXT("Recent: {0}"), TEXT("最近：{0}")), GetLastFoldersLabel()),
			FText::FromString(FString::Join(Recent, TEXT("\n"))),
			FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([this, Recent] { Scan(Recent, {}); })));
	}
	Menu.AddMenuEntry(
		Tr(TEXT("Rescan (F5)"), TEXT("重新扫描（F5）")),
		Tr(TEXT("Run the last scan again."), TEXT("按上次的范围再扫一遍。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::Rescan), FCanExecuteAction::CreateSP(this, &SAssetDoctorPanel::HasScanned)));
	Menu.AddMenuSeparator();
	Menu.AddMenuEntry(
		Tr(TEXT("Deep Scan (loads assets)"), TEXT("深度检查（会加载资产）")),
		Tr(TEXT("Also check what can only be seen inside an asset: Blueprint compile state, loose nodes, oversized functions, missing descriptions, lightmap UVs, sound sample rates. Slower; you can cancel it."),
			TEXT("同时检查要打开资产才看得到的问题：蓝图编译状态、游离节点、过大的函数、缺少的描述、光照 UV、音频采样率。较慢，可以中途取消。")),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::ToggleDeepScan), FCanExecuteAction(), FIsActionChecked::CreateSP(this, &SAssetDoctorPanel::IsDeepScan)),
		NAME_None, EUserInterfaceActionType::ToggleButton);
	return Menu.MakeWidget();
}

FText SAssetDoctorPanel::GetLastFoldersLabel() const
{
	// Two folders and a count, so a long list does not stretch the button or the menu.
	constexpr int32 MaxShown = 2;
	TArray<FString> Shown;
	for (int32 Index = 0; Index < LastFolders.Num() && Index < MaxShown; ++Index)
	{
		Shown.Add(LastFolders[Index]);
	}
	const FText Joined = FText::FromString(FString::Join(Shown, TEXT(", ")));
	return LastFolders.Num() > MaxShown ? FText::Format(Tr(TEXT("{0} and {1} more"), TEXT("{0} 等另 {1} 个")), Joined, LastFolders.Num() - MaxShown) : Joined;
}

void SAssetDoctorPanel::ToggleDeepScan()
{
	bDeepScan = !bDeepScan;
	if (bHasScanned)
	{
		Rescan();
	}
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeExportMenu()
{
	FMenuBuilder Menu(true, nullptr);
	Menu.AddMenuEntry(
		Tr(TEXT("HTML Report"), TEXT("HTML 报告")),
		Tr(TEXT("For people: saved under Saved/AssetDoctorOne and opened in the browser."), TEXT("给人看：存到 Saved/AssetDoctorOne 并用浏览器打开。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::ExportHtml)));
	Menu.AddMenuEntry(
		Tr(TEXT("JSON File"), TEXT("JSON 文件")),
		Tr(TEXT("For scripts and AI agents: saved under Saved/AssetDoctorOne."), TEXT("给脚本和 AI Agent：存到 Saved/AssetDoctorOne。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::ExportJson, false)));
	Menu.AddMenuEntry(
		Tr(TEXT("Copy JSON"), TEXT("复制 JSON")),
		Tr(TEXT("Copy the result to the clipboard, ready to paste into a chat with an AI assistant."), TEXT("把结果复制到剪贴板，可以直接贴给 AI 助手。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::ExportJson, true)));
	Menu.AddMenuSeparator();
	Menu.AddMenuEntry(
		Tr(TEXT("Copy Diagnostics"), TEXT("复制诊断信息")),
		Tr(TEXT("Engine and plugin version, settings summary and the last result. Paste it into a bug report."), TEXT("引擎和插件版本、设置概况、上次结果。反馈问题时贴上它。")),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::CopyDiagnostics)));
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeHealthBar()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return bHasScanned ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(Flat(GreyStrip))
			.Padding(FMargin(10.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
				[
					SNew(SBox)
					.WidthOverride(46.f)
					.HeightOverride(46.f)
					.ToolTipText(Tr(TEXT("Share of checked assets without any issue. Red while there is an error, whatever the share."),
						TEXT("没有任何问题的资产占比。只要有错误级问题就是红的，不论占比多少。")))
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SHealthRing)
							.Percent_Lambda([this] { return Report.GetHealth(); })
							.Color_Lambda([this]
							{
								// Errors break packaging: never show green while there is one, however small its share.
								const float Health = CountSeverity(EAssetDoctorSeverity::Error) > 0 ? 0.f : Report.GetHealth();
								return FSlateColor(Health >= 0.99f ? ColorGood : Health >= 0.9f ? ColorWarning : ColorError);
							})
						]
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(PanelFont(9, true))
							.Text_Lambda([this] { return FText::Format(INVTEXT("{0}%"), FMath::FloorToInt(Report.GetHealth() * 100.f)); })
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Font(PanelFont(11, true))
						.Text_Lambda([this]
						{
							if (Items.Num() == 0)
							{
								return Tr(TEXT("No issues"), TEXT("没有问题"));
							}
							return NumFixableTotal > 0
								? FText::Format(Tr(TEXT("{0} issues, {1} of them fixable with one click"), TEXT("{0} 个问题，其中 {1} 个可一键修复")), Items.Num(), NumFixableTotal)
								: FText::Format(Tr(TEXT("{0} issues"), TEXT("{0} 个问题")), Items.Num());
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Font(PanelFont(9))
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Text_Lambda([this]
						{
							const FText Checked = FText::Format(Tr(TEXT("{0} assets checked in {1} s"), TEXT("已检查 {0} 个资产 · 用时 {1} 秒")),
								Report.NumAssets, FText::AsNumber(FMath::RoundToFloat(float(Report.Seconds) * 100.f) / 100.f));
							return bDeepScan ? FText::Format(Tr(TEXT("{0} · deep scan included"), TEXT("{0} · 含深度检查")), Checked) : Checked;
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
				[ MakeSeverityToggle(EAssetDoctorSeverity::Error, Tr(TEXT("Errors"), TEXT("错误")), ColorError) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
				[ MakeSeverityToggle(EAssetDoctorSeverity::Warning, Tr(TEXT("Warnings"), TEXT("警告")), ColorWarning) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
				[ MakeSeverityToggle(EAssetDoctorSeverity::Info, Tr(TEXT("Info"), TEXT("提示")), ColorInfo) ]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeSeverityToggle(EAssetDoctorSeverity Severity, const FText& Label, const FLinearColor& Color)
{
	// The prototype's .pill: an outlined capsule with a dot, the label and a bold count; filled while it filters the list.
	const TSharedRef<TWeakPtr<SWidget>> Self = MakeShared<TWeakPtr<SWidget>>();
	const TSharedRef<SWidget> Toggle = SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f))
		.Cursor(EMouseCursor::Hand)
		.ToolTipText(Tr(TEXT("Show only this severity. Click again to show everything."), TEXT("只看这一类。再点一次显示全部。")))
		.OnClicked_Lambda([this, Severity]
		{
			const bool bOn = SeverityFilter.IsSet() && SeverityFilter.GetValue() == Severity;
			SeverityFilter = bOn ? TOptional<EAssetDoctorSeverity>() : TOptional<EAssetDoctorSeverity>(Severity);
			RebuildTree();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.Padding(FMargin(10.f, 3.f))
			.BorderImage_Lambda([this, Severity, Self]
			{
				const bool bOn = SeverityFilter.IsSet() && SeverityFilter.GetValue() == Severity;
				const TSharedPtr<SWidget> Widget = Self->Pin();
				const bool bHovered = Widget.IsValid() && Widget->IsHovered();
				return bOn ? Rounded(FLinearColor::FromSRGBColor(GreyHeader), 14.f, FLinearColor::FromSRGBColor(GreyOutline), 1.f)
					: Rounded(FLinearColor::Transparent, 14.f, bHovered ? Hex(0x77, 0x77, 0x77) : FLinearColor::FromSRGBColor(GreyLine), 1.f);
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[ Dot(Color) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(STextBlock).Text(Label)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(FAppStyle::Get().GetFontStyle("NormalFontBold")).Text_Lambda([this, Severity] { return FText::AsNumber(CountSeverity(Severity)); })
				]
			]
		];
	*Self = Toggle;
	return Toggle;
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeFilterBar()
{
	return SNew(SHorizontalBox)
		.Visibility_Lambda([this] { return bHasScanned ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(10.f, 10.f, 8.f, 10.f)
		[
			SAssignNew(SearchBox, SSearchBox)
			.HintText(Tr(TEXT("Search name, type or folder (Ctrl+F)"), TEXT("搜索名字、类型或文件夹（Ctrl+F）")))
			.OnTextChanged_Lambda([this](const FText& Text) { SearchText = Text.ToString(); RebuildTree(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(STextBlock).Font(PanelFont(9)).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(Tr(TEXT("Group by"), TEXT("分组")))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
		[
			SNew(SSegmentedControl<EAssetDoctorGroupBy>)
			.Value_Lambda([this] { return GroupBy; })
			.OnValueChanged_Lambda([this](EAssetDoctorGroupBy Value)
			{
				GroupBy = Value;
				CollapsedGroups.Reset();
				RebuildTree();
			})
			+ SSegmentedControl<EAssetDoctorGroupBy>::Slot(EAssetDoctorGroupBy::Rule).Text(Tr(TEXT("Rule"), TEXT("规则")))
			+ SSegmentedControl<EAssetDoctorGroupBy>::Slot(EAssetDoctorGroupBy::Folder).Text(Tr(TEXT("Folder"), TEXT("文件夹")))
			+ SSegmentedControl<EAssetDoctorGroupBy>::Slot(EAssetDoctorGroupBy::Type).Text(Tr(TEXT("Type"), TEXT("类型")))
		];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeBulkBar()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return bShowBulk && NumToFix() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(Flat(GreyStrip))
			.Padding(FMargin(10.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock)
					.Text(Tr(TEXT("Edit new names in bulk"), TEXT("批量改新名字")))
					.ToolTipText(Tr(TEXT("Find and replace inside the new names of the checked rows. Nothing is renamed until you click Fix."),
						TEXT("在已勾选行的新名字里查找替换。点“修复”之前不会真的改名。")))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SEditableTextBox)
					.HintText(Tr(TEXT("Find"), TEXT("查找")))
					.OnTextChanged_Lambda([this](const FText& Text) { FindText = Text.ToString(); })
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SEditableTextBox)
					.HintText(Tr(TEXT("Replace with"), TEXT("替换为")))
					.OnTextChanged_Lambda([this](const FText& Text) { ReplaceText = Text.ToString(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Apply to Checked"), TEXT("应用到已勾选")))
					.IsEnabled_Lambda([this] { return !FindText.IsEmpty(); })
					.OnClicked(this, &SAssetDoctorPanel::OnApplyBulk)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					DimButton(Tr(TEXT("Reset Names"), TEXT("还原新名字")), Tr(TEXT("Put every new name back to the suggestion."), TEXT("把所有新名字还原成建议名。")),
						[this] { OnResetNames(); })
				]
			]
		];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeProfileNotice()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return ProfileNotice.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(AssetDoctorStyle::Pill(ColorWarning, 0.12f, 0.f))
			.Padding(FMargin(10.f, 9.f))
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(ColorWarning).Text_Lambda([this] { return ProfileNotice; })
			]
		];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeBanner()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return BannerText.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			// Tinted by what the message is: green when something worked, orange or red when it did not.
			.BorderImage_Lambda([this] { return AssetDoctorStyle::Pill(BannerColor(BannerKind), 0.12f, 0.f); })
			.Padding(FMargin(10.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 3.f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.ColorAndOpacity_Lambda([this] { return FSlateColor(BannerColor(BannerKind)); })
					.Text_Lambda([this] { return BannerText; })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Fix Up Redirectors"), TEXT("清理重定向器")))
					.ToolTipText(Tr(TEXT("Point every reference at the renamed assets and delete the redirectors left in their folders."),
						TEXT("把引用都指向改名后的资产，并删除这些文件夹里留下的重定向器。")))
					.Visibility_Lambda([this] { return RedirectorFolders.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
					.OnClicked(this, &SAssetDoctorPanel::OnFixRedirectors)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Undo Renames"), TEXT("撤销改名")))
					.ToolTipText(Tr(TEXT("Give the assets renamed by the last Fix their old names back. Setting changes are not undone."),
						TEXT("把上一次修复改名的资产改回原来的名字。设置类的修改不会撤销。")))
					.Visibility_Lambda([this] { return UndoRenames.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
					.OnClicked(this, &SAssetDoctorPanel::OnUndoRenames)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.Text(Tr(TEXT("Dismiss"), TEXT("知道了")))
					.OnClicked_Lambda([this]
					{
						BannerText = FText::GetEmpty();
						UndoRenames.Reset();
						UndoFolders.Reset();
						RedirectorFolders.Reset();
						return FReply::Handled();
					})
				]
			]
		];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeFooter()
{
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return bHasScanned ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(10.f, 10.f, 8.f, 10.f)
			[
				SNew(STextBlock)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text_Lambda([this]
				{
					if (Items.Num() == 0)
					{
						return FText::GetEmpty();
					}
					if (NumFixableTotal == 0)
					{
						return Tr(TEXT("The remaining issues need to be handled by hand."), TEXT("剩下的问题需要手动处理。"));
					}
					const FText Fixable = FText::Format(Tr(TEXT("{0} can be fixed automatically, {1} selected."), TEXT("{0} 项可自动修复，已选 {1} 项。")), NumFixableTotal, NumToFix());
					return NumFixableTotal < Items.Num()
						? FText::Format(Tr(TEXT("{0} The rest need to be handled by hand."), TEXT("{0}其余需手动处理。")), Fixable)
						: Fixable;
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ContentPadding(FMargin(6.f, 2.f))
				.Visibility_Lambda([this] { return NumToFix() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
				.ToolTipText(Tr(TEXT("Find and replace inside the new names of the checked rows."), TEXT("对已勾选行的新名字做查找替换。")))
				.OnClicked_Lambda([this] { bShowBulk = !bShowBulk; return FReply::Handled(); })
				[
					SNew(STextBlock).ColorAndOpacity(ColorInfo).Text(Tr(TEXT("Find and Replace..."), TEXT("批量替换…")))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 10.f, 10.f, 10.f)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
				.Text_Lambda([this] { return FText::Format(Tr(TEXT("Fix {0}"), TEXT("修复 {0} 项")), NumToFix()); })
				.ToolTipText(Tr(TEXT("Rename the checked assets to their new names. The editor updates references and handles source control."),
					TEXT("把勾选的资产改成新名字。引用更新和版本控制签出由编辑器处理。")))
				.IsEnabled_Lambda([this] { return NumToFix() > 0; })
				.OnClicked(this, &SAssetDoctorPanel::OnFix)
			]
		];
}

TSharedRef<ITableRow> SAssetDoctorPanel::MakeRow(FNodePtr Node, const TSharedRef<STableViewBase>& Owner)
{
	const bool bItem = Node->Kind == FAssetDoctorNode::EKind::Item;
	TSharedPtr<STableRow<FNodePtr>> Row;
	SAssignNew(Row, STableRow<FNodePtr>, Owner)
		.Style(bItem ? &ItemRowStyle() : &GroupRowStyle())
		.ShowSelection(bItem)
		.Padding(FMargin(0.f));
	switch (Node->Kind)
	{
	case FAssetDoctorNode::EKind::Group:
		Row->SetContent(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeGroupRow(Node) ]);
		break;
	case FAssetDoctorNode::EKind::HowTo:
		Row->SetContent(MakeHowToRow(Node));
		break;
	default:
		Row->SetContent(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Line(GreyRowLine) ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeItemRow(Node, Row) ]);
		break;
	}
	return Row.ToSharedRef();
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeGroupRow(FNodePtr Node)
{
	EAssetDoctorSeverity Worst = EAssetDoctorSeverity::Info;
	for (const FNodePtr& Child : Node->Children)
	{
		Worst = Child->Item->Issue.Severity < Worst ? Child->Item->Issue.Severity : Worst;
	}

	// Prototype order: arrow, checkbox, severity dot, title, count chip, why, tag.
	const TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "NoBorder")
			.ContentPadding(FMargin(0.f))
			.ToolTipText(Tr(TEXT("Expand or collapse the group."), TEXT("展开 / 收起这一组。")))
			.OnClicked_Lambda([this, Node] { ToggleGroup(Node); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(16.f).HeightOverride(16.f)
				[
					SNew(SImage)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Image_Lambda([this, Node] { return FAppStyle::GetBrush(CollapsedGroups.Contains(Node->GroupKey) ? "TreeArrow_Collapsed" : "TreeArrow_Expanded"); })
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SCheckBox)
			.IsEnabled_Lambda([Node]
			{
				for (const FNodePtr& Child : Node->Children)
				{
					if (Child->Item->CanFix())
					{
						return true;
					}
				}
				return false;
			})
			.ToolTipText(Tr(TEXT("Check or uncheck the whole group."), TEXT("勾选 / 取消整组。")))
			.IsChecked(this, &SAssetDoctorPanel::GetGroupCheckState, Node)
			.OnCheckStateChanged_Lambda([this, Node](ECheckBoxState State) { SetGroupChecked(Node, State == ECheckBoxState::Checked); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[ Dot(SeverityColor(Worst)) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(STextBlock).Font(FAppStyle::Get().GetFontStyle("NormalFontBold")).Text(Node->Title)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(ChipBrush())
			.Padding(FMargin(8.f, 0.f))
			[
				SNew(STextBlock).Font(PanelFont(9)).Text(FText::AsNumber(Node->Children.Num()))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(STextBlock)
			.Font(PanelFont(9))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.Text(Node->Why)
			.ToolTipText(Node->HowToFix.IsEmpty() ? Node->Why : FText::Format(INVTEXT("{0}\n\n{1}"), Node->Why, Node->HowToFix))
		];

	if (Node->AutoFix.IsSet())
	{
		const bool bAutoFix = Node->AutoFix.GetValue();
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			AssetDoctorStyle::Tag(bAutoFix ? Tr(TEXT("Auto fix"), TEXT("可自动修复")) : Tr(TEXT("Manual"), TEXT("需手动")), bAutoFix ? ColorGood : ColorWarning,
				bAutoFix ? Tr(TEXT("Check the rows and click Fix."), TEXT("勾选后点“修复”即可。")) : Node->HowToFix)
		];
	}
	return SNew(SBox).Padding(FMargin(10.f, 7.f))[ Box ];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeHowToRow(FNodePtr Node)
{
	// Rules without auto fix say what to do right under the title, so nobody has to look it up. Shown only while the group is open.
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(58.f, 2.f, 10.f, 6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(STextBlock).Font(PanelFont(9, true)).Text(Tr(TEXT("How to fix"), TEXT("怎么修")))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock).Font(PanelFont(9)).ColorAndOpacity(FSlateColor::UseSubduedForeground()).AutoWrapText(true).Text(Node->HowToFix)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[ Line(GreyLine) ];
}

TSharedRef<SWidget> SAssetDoctorPanel::MakeItemRow(FNodePtr Node, TWeakPtr<STableRow<FNodePtr>> Row)
{
	const FItemPtr Item = Node->Item;
	const FAssetDoctorIssue& Issue = Item->Issue;
	const FAssetDoctorRuleInfo* Rule = FindRule(Issue.RuleId);

	// The names wrap as a unit, so a long name never pushes the folder off the row.
	const TSharedRef<SWrapBox> Names = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 4.f));
	auto Dim = [](const FText& Text) -> TSharedRef<SWidget> { return SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(Text); };

	if (Issue.IsSettingFix())
	{
		// "T_Rock_N  sRGB is on  ->  Turn off sRGB", or "/Game/Env/Old  ->  Delete the folder"
		Names->AddSlot().VAlign(VAlign_Center)[ SNew(STextBlock).Text(FText::FromString(DisplayName(Issue))) ];
		Names->AddSlot().VAlign(VAlign_Center)[ Dim(Issue.Detail) ];
		Names->AddSlot().VAlign(VAlign_Center)[ Dim(INVTEXT("→")) ];
		Names->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SBorder).BorderImage(AssetDoctorStyle::Pill(ColorGood, 0.22f, 2.f)).Padding(FMargin(2.f, 0.f))
			[
				SNew(STextBlock).ColorAndOpacity(GreenText()).Font(FAppStyle::Get().GetFontStyle("NormalFontBold")).Text(Issue.FixLabel)
			]
		];
	}
	else if (Issue.IsRename())
	{
		Names->AddSlot().VAlign(VAlign_Center)[ Dim(FText::FromName(Issue.Asset.AssetName)) ];
		Names->AddSlot().VAlign(VAlign_Center)[ Dim(INVTEXT("→")) ];
		// Shown with the changed characters highlighted; a click swaps in the editable field.
		const FText NameTip = Tr(TEXT("The new name, with what changes highlighted. Click to edit it."), TEXT("新名字，高亮的是改动的部分。点击可修改。"));
		TSharedPtr<SEditableText> NameEdit;
		const TSharedRef<SWidget> NameEditWidget =
			SAssignNew(NameEdit, SEditableText)
			.MinDesiredWidth(60.f)
			.SelectAllTextWhenFocused(true)
			.Text_Lambda([Item] { return FText::FromString(Item->NewName); })
			.ColorAndOpacity_Lambda([Item] { return FSlateColor(Item->Problem.IsEmpty() ? ColorGood : ColorWarning); })
			.ToolTipText_Lambda([Item, NameTip] { return Item->Problem.IsEmpty() ? NameTip : Item->Problem; })
			.OnTextCommitted_Lambda([this, Item](const FText& Text, ETextCommit::Type)
			{
				Item->bEditing = false;
				const FString Trimmed = Text.ToString().TrimStartAndEnd();
				if (!Trimmed.IsEmpty() && Trimmed != Item->NewName)
				{
					Item->NewName = Trimmed;
					Item->bChecked = true;
					RevalidateNames();
				}
			});
		const TWeakPtr<SEditableText> WeakNameEdit = NameEdit;
		Names->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SWidgetSwitcher)
			.WidgetIndex_Lambda([Item] { return Item->bEditing ? 1 : 0; })
			+ SWidgetSwitcher::Slot()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "NoBorder")
				.ContentPadding(FMargin(0.f))
				.Cursor(EMouseCursor::TextEditBeam)
				.ToolTipText_Lambda([Item, NameTip] { return Item->Problem.IsEmpty() ? NameTip : Item->Problem; })
				.OnClicked_Lambda([this, Item, WeakNameEdit]
				{
					Item->bEditing = true;
					// The field becomes visible on the next layout pass, so focus it one tick later.
					RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([WeakNameEdit](double, float)
					{
						if (const TSharedPtr<SEditableText> Edit = WeakNameEdit.Pin())
						{
							FSlateApplication::Get().SetKeyboardFocus(Edit, EFocusCause::SetDirectly);
						}
						return EActiveTimerReturnType::Stop;
					}));
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SNameDiff, Item) ]
					// Edited by hand: a small pencil after the name.
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
					[
						SNew(SBox)
						.WidthOverride(12.f)
						.HeightOverride(12.f)
						.Visibility_Lambda([Item] { return Item->NewName != Item->Issue.SuggestedName ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						[
							SNew(SImage).Image(FAppStyle::GetBrush("Icons.Edit")).ColorAndOpacity(FSlateColor::UseSubduedForeground())
						]
					]
				]
			]
			+ SWidgetSwitcher::Slot()
			[
				NameEditWidget
			]
		];
		Names->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SBox)
			.Visibility_Lambda([Item] { return Item->Problem.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			[
				SNew(SBorder)
				.BorderImage(AssetDoctorStyle::Pill(ColorWarning, 0.15f, 3.f))
				.Padding(FMargin(6.f, 1.f))
				[
					SNew(STextBlock).Font(PanelFont(8)).ColorAndOpacity(ColorWarning).Text_Lambda([Item] { return Item->Problem; })
				]
			]
		];
	}
	else
	{
		Names->AddSlot().VAlign(VAlign_Center)[ SNew(STextBlock).Text(FText::FromString(DisplayName(Issue))) ];
		Names->AddSlot().VAlign(VAlign_Center)[ Dim(Issue.Detail) ];
		// Fixed by hand: the button that takes you there, outlined like the prototype's .open.
		Names->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "Button")
			.ContentPadding(FMargin(8.f, 0.f))
			.ToolTipText(Rule ? Rule->HowToFix : FText::GetEmpty())
			.OnClicked_Lambda([this, Item] { OpenOrLocate(*Item); return FReply::Handled(); })
			[
				SNew(STextBlock).Font(PanelFont(9)).Text(Issue.IsFolderIssue() ? Tr(TEXT("Show"), TEXT("定位")) : Tr(TEXT("Open"), TEXT("打开")))
			]
		];
	}

	const TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SCheckBox)
			// Nothing to tick on issues that are fixed by hand; hidden keeps the names aligned.
			.Visibility(Issue.CanAutoFix() ? EVisibility::Visible : EVisibility::Hidden)
			.IsEnabled_Lambda([Item] { return Item->CanFix(); })
			.IsChecked_Lambda([Item] { return Item->WillFix() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([Item](ECheckBoxState State) { Item->bChecked = State == ECheckBoxState::Checked; })
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Names ];

	// Outside rule groups the row says which rule it is, as the rule's tag.
	if (GroupBy != EAssetDoctorGroupBy::Rule && Rule)
	{
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
		[
			AssetDoctorStyle::Tag(ShortRuleTitle(Rule->Title), Rule->bAutoFix ? ColorGood : ColorWarning, Rule->Title)
		];
	}
	const FString Meta = TypeName(Issue) + TEXT(" · ") + Issue.FolderPath;
	Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
	[
		SNew(SBox)
		.MaxDesiredWidth(320.f)
		[
			SNew(STextBlock)
			.Font(PanelFont(9))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.Text(FText::FromString(Meta))
			.ToolTipText(FText::FromString(Meta))
		]
	];
	// Locate and Ignore, shown while the pointer is on the row. Hidden, not collapsed, so the row does not jump.
	Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		.Visibility_Lambda([Row]
		{
			const TSharedPtr<STableRow<FNodePtr>> Pinned = Row.Pin();
			return Pinned.IsValid() && Pinned->IsHovered() ? EVisibility::Visible : EVisibility::Hidden;
		})
		+ SHorizontalBox::Slot().AutoWidth()
		[
			DimButton(Tr(TEXT("Locate"), TEXT("定位")), Tr(TEXT("Show it in the Content Browser."), TEXT("在内容浏览器里定位。")), [this, Item] { Locate(*Item); })
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			DimButton(Tr(TEXT("Ignore"), TEXT("忽略")),
				Tr(TEXT("Stop reporting this one finding; other rules still apply here. Saved to the profile file (Config/AssetDoctorOne/Profile.json); undo it by deleting the line there. Right-click for more."),
					TEXT("以后不再报这一条，其他规则照常检查这里。写入检查配置文件（Config/AssetDoctorOne/Profile.json），要恢复就删掉里面那一行。右键有更多选项。")),
				[this, Item] { IgnoreIssue(Item); })
		]
	];
	return SNew(SBox).MinDesiredHeight(34.f).VAlign(VAlign_Center).Padding(FMargin(34.f, 5.f, 10.f, 5.f))[ Box ];
}

TSharedPtr<SWidget> SAssetDoctorPanel::MakeContextMenu()
{
	const TArray<FNodePtr> Selected = ListView->GetSelectedItems();
	if (Selected.Num() != 1)
	{
		return nullptr;
	}
	FMenuBuilder Menu(true, nullptr);

	if (Selected[0]->IsGroup())
	{
		const FNodePtr Group = Selected[0];
		Menu.AddMenuEntry(
			Tr(TEXT("Check Group"), TEXT("勾选整组")), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([this, Group] { SetGroupChecked(Group, true); })));
		Menu.AddMenuEntry(
			Tr(TEXT("Uncheck Group"), TEXT("取消整组")), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([this, Group] { SetGroupChecked(Group, false); })));
		Menu.AddMenuSeparator();
		Menu.AddMenuEntry(
			Tr(TEXT("Expand All"), TEXT("全部展开")), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([this] { SetAllExpanded(true); })));
		Menu.AddMenuEntry(
			Tr(TEXT("Collapse All"), TEXT("全部收起")), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([this] { SetAllExpanded(false); })));
		return Menu.MakeWidget();
	}
	if (!Selected[0]->Item.IsValid())
	{
		return nullptr;
	}
	const FItemPtr Item = Selected[0]->Item;

	Menu.AddMenuEntry(
		Tr(TEXT("Find in Content Browser"), TEXT("在内容浏览器中定位")),
		FText::GetEmpty(), FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this, Item] { Locate(*Item); })));
	if (!Item->Issue.IsFolderIssue())
	{
		Menu.AddMenuEntry(
			Tr(TEXT("Open Asset"), TEXT("打开资产")),
			FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([Item]
			{
				if (UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr)
				{
					if (UObject* Object = Item->Issue.Asset.GetAsset())
					{
						Editors->OpenEditorForAsset(Object);
					}
				}
			})));
	}
	Menu.AddMenuEntry(
		Tr(TEXT("Ignore Just This Issue"), TEXT("只忽略这一条")),
		Tr(TEXT("Accept this one finding. Every other rule still applies here. Saved to the profile file (Config/AssetDoctorOne/Profile.json), so the whole team shares it."),
			TEXT("接受这一条发现，其他规则照常检查这里。写入检查配置文件（Config/AssetDoctorOne/Profile.json），全队共享。")),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::IgnoreIssue, Item)));
	Menu.AddMenuEntry(
		Item->Issue.IsFolderIssue() ? Tr(TEXT("Exclude This Folder from All Checks"), TEXT("这个文件夹里的东西都不查")) : Tr(TEXT("Ignore This Asset Entirely"), TEXT("这个资产什么都不查")),
		Tr(TEXT("Saved to the profile file (Config/AssetDoctorOne/Profile.json), so the whole team shares it. Undo it by deleting the line there."),
			TEXT("写入检查配置文件（Config/AssetDoctorOne/Profile.json），全队共享。要恢复就删掉里面那一行。")),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAssetDoctorPanel::IgnoreItem, Item)));
	return Menu.MakeWidget();
}

// ---------------------------------------------------------------- state

void SAssetDoctorPanel::Scan(const TArray<FString>& InFolders, const TArray<FAssetData>& InAssets)
{
	// A scan shows progress dialogs, which pump Slate: ignore a second request and stay alive until this one is done.
	if (bScanning)
	{
		return;
	}
	TGuardValue<bool> ScanGuard(bScanning, true);
	const TSharedRef<SWidget> KeepAlive = AsShared();

	// Copies first: callers may pass our own members.
	const TArray<FString> Folders = InFolders;
	const TArray<FAssetData> Picked = InAssets;
	ScopeFolders = Folders;
	ScopeAssets = Picked;
	bHasScanned = true;
	BannerText = FText::GetEmpty();
	RedirectorFolders.Reset();
	UndoRenames.Reset();
	UndoFolders.Reset();

	// One profile for the whole scan: gathering, the scan and the deep scan see the same file, read once.
	FAssetDoctorPlanner Planner;
	TArray<FAssetData> Assets;
	FAssetDoctorScanner::GatherAssets(Planner, ScopeFolders, Assets);
	for (const FAssetData& Asset : ScopeAssets)
	{
		Assets.AddUnique(Asset);
	}

	Rules = FAssetDoctorScanner::GetRules();
	Report = FAssetDoctorScanner::Scan(Planner, Assets, ScopeFolders);
	if (bDeepScan)
	{
		FAssetDoctorScanner::DeepScan(Planner, Assets, Report);
	}

	// What is wrong in the project's profile file stays on screen until the next scan: the scan did not run the way the file says.
	ProfileNotice = FText::GetEmpty();
	if (Report.ProfileProblems.Num() > 0)
	{
		constexpr int32 MaxListed = 6;
		TArray<FText> Lines;
		Lines.Add(Report.bProfileUnreadable
			? FText::Format(Tr(TEXT("{0} is not valid JSON, so it was not used: this scan ran on the built-in defaults. Fix the file or restore the defaults."),
				TEXT("{0} 不是合法的 JSON，没有生效：这次按插件内置默认检查。请改好文件或恢复默认。")), FText::FromString(FPaths::GetCleanFilename(Report.ProfileFile)))
			: FText::Format(Tr(TEXT("{0} has {1} problem(s). The rest of it applies:"),
				TEXT("{0} 里有 {1} 处读不懂。其余部分照常生效：")), FText::FromString(FPaths::GetCleanFilename(Report.ProfileFile)), Report.ProfileProblems.Num()));
		for (int32 Index = 0; Index < Report.ProfileProblems.Num() && Index < MaxListed; ++Index)
		{
			Lines.Add(FText::FromString(TEXT("  ") + Report.ProfileProblems[Index]));
		}
		if (Report.ProfileProblems.Num() > MaxListed)
		{
			Lines.Add(FText::Format(Tr(TEXT("  ... and {0} more"), TEXT("  ……另有 {0} 处")), Report.ProfileProblems.Num() - MaxListed));
		}
		ProfileNotice = FText::Join(FText::FromString(TEXT("\n")), Lines);
	}
	if (!Report.LegacyIniFile.IsEmpty())
	{
		// The editor turns the old settings file into the profile file when it opens the project; this is what is left when that did not work.
		const FText Legacy = FText::Format(Tr(TEXT("This scan used the old project settings in {0}: the project has no Config/AssetDoctorOne/Profile.json yet, and it could not be written from them."),
			TEXT("这次检查用的是 {0} 里的旧项目设置：项目还没有 Config/AssetDoctorOne/Profile.json，也没能由旧设置生成。")), FText::FromString(FPaths::GetCleanFilename(Report.LegacyIniFile)));
		ProfileNotice = ProfileNotice.IsEmpty() ? Legacy : FText::Join(FText::FromString(TEXT("\n")), TArray<FText>{ ProfileNotice, Legacy });
	}

	// Things the user should know about this result, most important first. A message from the action that led here (a fix) stays.
	if (FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().IsLoadingAssets())
	{
		ShowBanner(Tr(TEXT("The editor is still discovering assets, so this result may be incomplete. Scan again in a moment."),
			TEXT("编辑器还在加载资产列表，这次结果可能不全，稍后再扫一次。")), EAssetDoctorBannerKind::Warning);
		RedirectorFolders.Reset();
	}
	else if (Report.NumRedirectors > 0 && RedirectorFolders.Num() == 0 && ScopeFolders.Num() > 0)
	{
		ShowBanner(FText::Format(Tr(TEXT("{0} leftover redirectors in the scanned folders."), TEXT("范围内有 {0} 个残留的重定向器。")), Report.NumRedirectors), EAssetDoctorBannerKind::Warning);
		RedirectorFolders = ScopeFolders;
	}

	if (ScopeFolders.Num() > 0 && GConfig)
	{
		GConfig->SetArray(TEXT("AssetDoctorOne"), TEXT("LastFolders"), ScopeFolders, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
		LastFolders = ScopeFolders;
	}

	Items.Reset();
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		FItemPtr Item = MakeShared<FAssetDoctorItem>();
		Item->Issue = Issue;
		Item->NewName = Issue.SuggestedName;
		Item->bChecked = Issue.CanAutoFix();
		Items.Add(Item);
	}
	NumFixableTotal = 0;
	SeverityCounts[0] = SeverityCounts[1] = SeverityCounts[2] = 0;
	for (const FItemPtr& Item : Items)
	{
		NumFixableTotal += Item->Issue.CanAutoFix() ? 1 : 0;
		++SeverityCounts[int32(Item->Issue.Severity)];
	}
	RevalidateNames();
	RebuildTree();
}

void SAssetDoctorPanel::LoadLastScope()
{
	if (GConfig)
	{
		GConfig->GetArray(TEXT("AssetDoctorOne"), TEXT("LastFolders"), LastFolders, GEditorPerProjectIni);
	}
}

FReply SAssetDoctorPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::F5 && bHasScanned)
	{
		Rescan();
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::F && InKeyEvent.IsControlDown() && bHasScanned && SearchBox.IsValid())
	{
		return FReply::Handled().SetUserFocus(SearchBox.ToSharedRef(), EFocusCause::SetDirectly);
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SAssetDoctorPanel::Rescan()
{
	Scan(ScopeFolders, ScopeAssets);
}

void SAssetDoctorPanel::RevalidateNames()
{
	TSet<FString> Targets; // FString hashing ignores case, like asset names do
	for (const FItemPtr& Item : Items)
	{
		if (!Item->Issue.IsRename())
		{
			continue;
		}
		Item->Problem = FAssetDoctorScanner::ValidateNewName(Item->Issue.Asset, Item->NewName);
		if (Item->Problem.IsEmpty())
		{
			bool bTaken = false;
			Targets.Add(Item->Issue.FolderPath / Item->NewName, &bTaken);
			if (bTaken)
			{
				Item->Problem = Tr(TEXT("Another row wants this name too"), TEXT("列表里另一项也要用这个名字"));
			}
		}
	}
}

bool SAssetDoctorPanel::PassesFilter(const FAssetDoctorItem& Item) const
{
	if (SeverityFilter.IsSet() && Item.Issue.Severity != SeverityFilter.GetValue())
	{
		return false;
	}
	return SearchText.IsEmpty()
		|| DisplayName(Item.Issue).Contains(SearchText)
		|| Item.NewName.Contains(SearchText)
		|| TypeName(Item.Issue).Contains(SearchText)
		|| Item.Issue.FolderPath.Contains(SearchText);
}

void SAssetDoctorPanel::RebuildTree()
{
	RootNodes.Reset();
	TMap<FString, FNodePtr> Groups;

	auto FindOrAddGroup = [this, &Groups](const FString& Key, const FText& Title) -> FNodePtr
	{
		if (const FNodePtr* Existing = Groups.Find(Key))
		{
			return *Existing;
		}
		FNodePtr Group = MakeShared<FAssetDoctorNode>();
		Group->Kind = FAssetDoctorNode::EKind::Group;
		Group->GroupKey = Key;
		Group->Title = Title;
		Groups.Add(Key, Group);
		RootNodes.Add(Group);
		return Group;
	};

	if (GroupBy == EAssetDoctorGroupBy::Rule)
	{
		// Rule order is the display order, so create the groups up front and drop the empty ones afterwards.
		for (const FAssetDoctorRuleInfo& Rule : Rules)
		{
			FNodePtr Group = FindOrAddGroup(Rule.Id.ToString(), Rule.Title);
			Group->Why = Rule.Why;
			Group->HowToFix = Rule.HowToFix;
			Group->AutoFix = Rule.bAutoFix;
			if (!Rule.HowToFix.IsEmpty())
			{
				Group->HowTo = MakeShared<FAssetDoctorNode>();
				Group->HowTo->Kind = FAssetDoctorNode::EKind::HowTo;
				Group->HowTo->GroupKey = Group->GroupKey;
				Group->HowTo->HowToFix = Rule.HowToFix;
			}
		}
	}

	for (const FItemPtr& Item : Items)
	{
		if (!PassesFilter(*Item))
		{
			continue;
		}
		FString Key;
		switch (GroupBy)
		{
		case EAssetDoctorGroupBy::Rule: Key = Item->Issue.RuleId.ToString(); break;
		case EAssetDoctorGroupBy::Folder: Key = Item->Issue.FolderPath; break;
		default: Key = TypeName(Item->Issue); break;
		}
		FNodePtr Node = MakeShared<FAssetDoctorNode>();
		Node->Kind = FAssetDoctorNode::EKind::Item;
		Node->GroupKey = Key;
		Node->Item = Item;
		FindOrAddGroup(Key, FText::FromString(Key))->Children.Add(Node);
	}

	RootNodes.RemoveAll([](const FNodePtr& Group) { return Group->Children.Num() == 0; });
	if (GroupBy != EAssetDoctorGroupBy::Rule)
	{
		RootNodes.Sort([](const FNodePtr& A, const FNodePtr& B) { return A->GroupKey < B->GroupKey; });
	}
	RebuildRows();
}

void SAssetDoctorPanel::RebuildRows()
{
	Rows.Reset();
	for (const FNodePtr& Group : RootNodes)
	{
		Rows.Add(Group);
		if (CollapsedGroups.Contains(Group->GroupKey))
		{
			continue;
		}
		if (Group->HowTo.IsValid())
		{
			Rows.Add(Group->HowTo);
		}
		Rows.Append(Group->Children);
	}
	if (ListView.IsValid())
	{
		ListView->RequestListRefresh();
	}
}

void SAssetDoctorPanel::ToggleGroup(FNodePtr Node)
{
	if (CollapsedGroups.Contains(Node->GroupKey))
	{
		CollapsedGroups.Remove(Node->GroupKey);
	}
	else
	{
		CollapsedGroups.Add(Node->GroupKey);
	}
	RebuildRows();
}

void SAssetDoctorPanel::SetAllExpanded(bool bExpanded)
{
	CollapsedGroups.Reset();
	if (!bExpanded)
	{
		for (const FNodePtr& Group : RootNodes)
		{
			CollapsedGroups.Add(Group->GroupKey);
		}
	}
	RebuildRows();
}

void SAssetDoctorPanel::ShowBanner(const FText& Text, EAssetDoctorBannerKind Kind)
{
	BannerText = Text;
	BannerKind = Kind;
}

const FAssetDoctorRuleInfo* SAssetDoctorPanel::FindRule(FName RuleId) const
{
	return Rules.FindByPredicate([RuleId](const FAssetDoctorRuleInfo& Rule) { return Rule.Id == RuleId; });
}

int32 SAssetDoctorPanel::CountSeverity(EAssetDoctorSeverity Severity) const
{
	return SeverityCounts[int32(Severity)];
}

int32 SAssetDoctorPanel::NumToFix() const
{
	int32 Count = 0;
	for (const FItemPtr& Item : Items)
	{
		Count += Item->WillFix() ? 1 : 0;
	}
	return Count;
}

FString SAssetDoctorPanel::GetScopeLabel() const
{
	if (!bHasScanned)
	{
		return FString();
	}
	FString Label = FString::Join(ScopeFolders, TEXT(", "));
	if (ScopeAssets.Num() > 0)
	{
		const FString Picked = FText::Format(Tr(TEXT("{0} selected assets"), TEXT("{0} 个选中的资产")), ScopeAssets.Num()).ToString();
		Label = Label.IsEmpty() ? Picked : Label + TEXT(" + ") + Picked;
	}
	return Label;
}

// ---------------------------------------------------------------- actions

void SAssetDoctorPanel::ScanProject()
{
	Scan({ TEXT("/Game") }, {});
}

void SAssetDoctorPanel::ScanContentBrowserSelection()
{
	IContentBrowserSingleton& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get();

	TArray<FAssetData> Assets;
	ContentBrowser.GetSelectedAssets(Assets);

	TArray<FString> Folders;
	ContentBrowser.GetSelectedPathViewFolders(Folders);
	for (FString& Folder : Folders)
	{
		// The path view reports virtual paths: "/All/Game/Env" is the package path "/Game/Env",
		// "/All/Plugins/MyPlugin/Env" is "/MyPlugin/Env".
		if (Folder.StartsWith(TEXT("/All/")))
		{
			Folder.RightChopInline(4);
		}
		if (Folder.StartsWith(TEXT("/Plugins/")))
		{
			Folder.RightChopInline(8);
		}
	}
	// With assets selected, the folder shown around them is context, not the selection.
	if (Assets.Num() > 0)
	{
		Folders.Reset();
	}

	if (Assets.Num() == 0 && Folders.Num() == 0)
	{
		ShowBanner(Tr(TEXT("Nothing is selected in the Content Browser."), TEXT("内容浏览器里没有选中任何东西。")), EAssetDoctorBannerKind::Warning);
		return;
	}
	Scan(Folders, Assets);
}

FReply SAssetDoctorPanel::OnFix()
{
	// Renaming packages under a running game is asking for trouble.
	if (GEditor && GEditor->PlayWorld)
	{
		ShowBanner(Tr(TEXT("Stop Play In Editor first, then fix."), TEXT("先停止运行（PIE），再修复。")), EAssetDoctorBannerKind::Warning);
		RedirectorFolders.Reset();
		return FReply::Handled();
	}

	TArray<FAssetDoctorRename> Renames;
	TArray<FAssetDoctorIssue> SettingFixes;
	TArray<FString> Folders;
	for (const FItemPtr& Item : Items)
	{
		if (!Item->WillFix())
		{
			continue;
		}
		if (Item->Issue.IsSettingFix())
		{
			SettingFixes.Add(Item->Issue);
		}
		else
		{
			FAssetDoctorRename& Rename = Renames.AddDefaulted_GetRef();
			Rename.Asset = Item->Issue.Asset;
			Rename.NewName = Item->NewName;
			Folders.AddUnique(Item->Issue.FolderPath);
		}
	}
	if (Renames.Num() == 0 && SettingFixes.Num() == 0)
	{
		return FReply::Handled();
	}

	// Settings first, while the assets still answer to the paths in the issues.
	int32 NumUnsaved = 0;
	const int32 NumChanged = SettingFixes.Num() > 0 ? FAssetDoctorScanner::ApplySettingFixes(SettingFixes, &NumUnsaved) : 0;
	const int32 NumFoldersDeleted = SettingFixes.Num() > 0 ? FAssetDoctorScanner::DeleteEmptyFolders(SettingFixes) : 0;
	const int32 NumRenamed = Renames.Num() > 0 ? FAssetDoctorScanner::RenameAssets(Renames) : 0;

	// Individually picked assets changed their paths: follow them so the rescan still covers them.
	// The same lookup gives the way back: the asset as it is now plus its old name.
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetDoctorRename> NewUndo;
	for (const FAssetDoctorRename& Rename : Renames)
	{
		const FString Target = Rename.Asset.PackagePath.ToString() / Rename.NewName + TEXT(".") + Rename.NewName;
		const FAssetData Renamed = Registry.GetAssetByObjectPath(FSoftObjectPath(Target));
		// Names compare without case, so a failed case-only rename would still be found here: check the spelling too.
		if (!Renamed.IsValid() || Renamed.IsRedirector() || !Renamed.AssetName.ToString().Equals(Rename.NewName, ESearchCase::CaseSensitive))
		{
			continue;
		}
		FAssetDoctorRename& Back = NewUndo.AddDefaulted_GetRef();
		Back.Asset = Renamed;
		Back.NewName = Rename.Asset.AssetName.ToString();

		const int32 Index = ScopeAssets.IndexOfByPredicate([&Rename](const FAssetData& Asset) { return Asset.PackageName == Rename.Asset.PackageName; });
		if (Index != INDEX_NONE)
		{
			ScopeAssets[Index] = Renamed;
		}
	}

	TArray<FText> Lines;
	const bool bAutoRedirectors = NumRenamed > 0 && GetDefault<UAssetDoctorOneSettings>()->bFixRedirectorsAfterRename;
	if (Renames.Num() > 0)
	{
		Lines.Add(NumRenamed == Renames.Num()
			? FText::Format(Tr(TEXT("Renamed {0} assets."), TEXT("已重命名 {0} 个资产。")), NumRenamed)
			: FText::Format(Tr(TEXT("Renamed {0} of {1} assets; see the Message Log for the ones that failed."), TEXT("已重命名 {0} / {1} 个资产，失败的见消息日志。")), NumRenamed, Renames.Num()));
		if (bAutoRedirectors)
		{
			Lines.Add(FText::Format(Tr(TEXT("Fixed up {0} redirectors."), TEXT("清理了 {0} 个重定向器。")), FAssetDoctorScanner::FixUpRedirectors(Folders)));
		}
		else if (NumRenamed > 0)
		{
			Lines.Add(Tr(TEXT("Redirectors were left at the old names."), TEXT("旧名字的位置留有重定向器。")));
		}
	}
	if (NumChanged > 0)
	{
		Lines.Add(FText::Format(Tr(TEXT("Changed the settings of {0} assets and saved them."), TEXT("修改并保存了 {0} 个资产的设置。")), NumChanged));
	}
	if (NumUnsaved > 0)
	{
		Lines.Add(FText::Format(Tr(TEXT("{0} assets were changed but not saved: check them out, then save."), TEXT("{0} 个资产改了但没保存：先签出，再保存。")), NumUnsaved));
	}
	if (NumFoldersDeleted > 0)
	{
		Lines.Add(FText::Format(Tr(TEXT("Deleted {0} empty folders."), TEXT("删除了 {0} 个空文件夹。")), NumFoldersDeleted));
	}
	// Anything short of "all done" is a warning: some renames failed, some changes are unsaved, or nothing happened.
	const bool bAllWent = Lines.Num() > 0 && NumRenamed == Renames.Num() && NumUnsaved == 0;
	if (Lines.Num() == 0)
	{
		Lines.Add(Tr(TEXT("Nothing was changed; see the Output Log (LogAssetDoctor) for why."), TEXT("没有改动，原因见输出日志（LogAssetDoctor）。")));
	}
	Rescan();
	// After the rescan, which starts with a clean banner.
	ShowBanner(FText::Join(INVTEXT(" "), Lines), bAllWent ? EAssetDoctorBannerKind::Success : EAssetDoctorBannerKind::Warning);
	RedirectorFolders = NumRenamed > 0 && !bAutoRedirectors ? Folders : TArray<FString>();
	UndoRenames = MoveTemp(NewUndo);
	UndoFolders = Folders;
	return FReply::Handled();
}

FReply SAssetDoctorPanel::OnUndoRenames()
{
	if (GEditor && GEditor->PlayWorld)
	{
		ShowBanner(Tr(TEXT("Stop Play In Editor first, then undo."), TEXT("先停止运行（PIE），再撤销。")), EAssetDoctorBannerKind::Warning);
		return FReply::Handled();
	}

	const TArray<FAssetDoctorRename> Back = MoveTemp(UndoRenames);
	const TArray<FString> Folders = MoveTemp(UndoFolders);
	UndoRenames.Reset();
	UndoFolders.Reset();
	const int32 NumRestored = FAssetDoctorScanner::RenameAssets(Back);
	if (NumRestored > 0 && GetDefault<UAssetDoctorOneSettings>()->bFixRedirectorsAfterRename)
	{
		FAssetDoctorScanner::FixUpRedirectors(Folders);
	}

	// Follow individually picked assets back to their old paths.
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	for (const FAssetDoctorRename& Rename : Back)
	{
		const int32 Index = ScopeAssets.IndexOfByPredicate([&Rename](const FAssetData& Asset) { return Asset.PackageName == Rename.Asset.PackageName; });
		if (Index != INDEX_NONE)
		{
			const FString Target = Rename.Asset.PackagePath.ToString() / Rename.NewName + TEXT(".") + Rename.NewName;
			const FAssetData Restored = Registry.GetAssetByObjectPath(FSoftObjectPath(Target));
			if (Restored.IsValid())
			{
				ScopeAssets[Index] = Restored;
			}
		}
	}

	Rescan();
	if (NumRestored == Back.Num())
	{
		ShowBanner(FText::Format(Tr(TEXT("{0} assets have their old names back."), TEXT("已把 {0} 个资产改回原名。")), NumRestored), EAssetDoctorBannerKind::Success);
	}
	else
	{
		ShowBanner(FText::Format(Tr(TEXT("{0} of {1} assets have their old names back; see the Message Log for the rest."), TEXT("已把 {0} / {1} 个资产改回原名，其余见消息日志。")), NumRestored, Back.Num()),
			EAssetDoctorBannerKind::Warning);
	}
	return FReply::Handled();
}

FReply SAssetDoctorPanel::OnApplyBulk()
{
	int32 NumChanged = 0;
	for (const FItemPtr& Item : Items)
	{
		if (Item->bChecked && Item->Issue.IsRename())
		{
			const FString Replaced = Item->NewName.Replace(*FindText, *ReplaceText, ESearchCase::CaseSensitive);
			if (!Replaced.IsEmpty() && Replaced != Item->NewName)
			{
				Item->NewName = Replaced;
				++NumChanged;
			}
		}
	}
	RevalidateNames();
	ShowBanner(FText::Format(Tr(TEXT("{0} new names changed. Nothing is renamed until you click Fix."), TEXT("改了 {0} 个新名字。点“修复”之前不会真的改名。")), NumChanged),
		NumChanged > 0 ? EAssetDoctorBannerKind::Info : EAssetDoctorBannerKind::Warning);
	RedirectorFolders.Reset();
	return FReply::Handled();
}

FReply SAssetDoctorPanel::OnResetNames()
{
	for (const FItemPtr& Item : Items)
	{
		Item->NewName = Item->Issue.SuggestedName;
	}
	RevalidateNames();
	return FReply::Handled();
}

FReply SAssetDoctorPanel::OnFixRedirectors()
{
	const int32 NumRedirectors = FAssetDoctorScanner::FixUpRedirectors(RedirectorFolders);
	ShowBanner(FText::Format(Tr(TEXT("{0} redirectors fixed up."), TEXT("已处理 {0} 个重定向器。")), NumRedirectors), EAssetDoctorBannerKind::Success);
	RedirectorFolders.Reset();
	return FReply::Handled();
}

void SAssetDoctorPanel::ExportHtml()
{
	const FString FilePath = FAssetDoctorScanner::ExportHtml(Report, GetScopeLabel());
	if (FilePath.IsEmpty())
	{
		ShowBanner(Tr(TEXT("Could not write the report file."), TEXT("报告文件写入失败。")), EAssetDoctorBannerKind::Error);
	}
	else
	{
		ShowBanner(FText::Format(Tr(TEXT("Report saved: {0}"), TEXT("报告已保存：{0}")), FText::FromString(FilePath)), EAssetDoctorBannerKind::Success);
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*FilePath);
	}
	RedirectorFolders.Reset();
}

void SAssetDoctorPanel::CopyDiagnostics()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("AssetDoctorOne"));

	TMap<FName, int32> PerRule;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		PerRule.FindOrAdd(Issue.RuleId)++;
	}
	FString Text = FString::Printf(
		TEXT("AssetDoctorOne %s\nEngine %s\nLanguage %s\nScope %s%s\nAssets %d, with issues %d, issues %d, redirectors %d, %.2f s\n")
		TEXT("Profile: %s\n"),
		Plugin.IsValid() ? *Plugin->GetDescriptor().VersionName : TEXT("?"),
		*FEngineVersion::Current().ToString(),
		*FInternationalization::Get().GetCurrentLanguage()->GetName(),
		*GetScopeLabel(), bDeepScan ? TEXT(" (deep)") : TEXT(""),
		Report.NumAssets, Report.NumAssetsWithIssues, Report.Issues.Num(), Report.NumRedirectors, Report.Seconds,
		!Report.ProfileFile.IsEmpty() ? *Report.ProfileFile : !Report.LegacyIniFile.IsEmpty() ? *Report.LegacyIniFile : TEXT("built-in defaults"));
	for (const TPair<FName, int32>& Pair : PerRule)
	{
		Text += FString::Printf(TEXT("%s: %d\n"), *Pair.Key.ToString(), Pair.Value);
	}
	FPlatformApplicationMisc::ClipboardCopy(*Text);
	ShowBanner(Tr(TEXT("Diagnostics copied to the clipboard."), TEXT("诊断信息已复制到剪贴板。")), EAssetDoctorBannerKind::Success);
	RedirectorFolders.Reset();
}

void SAssetDoctorPanel::ExportJson(bool bToClipboard)
{
	const FString Json = FAssetDoctorScanner::ToJson(Report, GetScopeLabel());
	if (bToClipboard)
	{
		FPlatformApplicationMisc::ClipboardCopy(*Json);
		ShowBanner(Tr(TEXT("JSON copied to the clipboard."), TEXT("JSON 已复制到剪贴板。")), EAssetDoctorBannerKind::Success);
	}
	else
	{
		const FString FilePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AssetDoctorOne")
			/ FString::Printf(TEXT("Report_%s.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))));
		if (FFileHelper::SaveStringToFile(Json, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			ShowBanner(FText::Format(Tr(TEXT("Report saved: {0}"), TEXT("报告已保存：{0}")), FText::FromString(FilePath)), EAssetDoctorBannerKind::Success);
		}
		else
		{
			ShowBanner(Tr(TEXT("Could not write the report file."), TEXT("报告文件写入失败。")), EAssetDoctorBannerKind::Error);
		}
	}
	RedirectorFolders.Reset();
}

FReply SAssetDoctorPanel::OnOpenSettings()
{
	const UAssetDoctorOneSettings* Settings = GetDefault<UAssetDoctorOneSettings>();
	FModuleManager::LoadModuleChecked<ISettingsModule>("Settings").ShowViewer(Settings->GetContainerName(), Settings->GetCategoryName(), Settings->GetSectionName());
	return FReply::Handled();
}

void SAssetDoctorPanel::Locate(const FAssetDoctorItem& Item) const
{
	if (Item.Issue.IsFolderIssue())
	{
		FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().SyncBrowserToFolders({ Item.Issue.FolderPath });
	}
	else if (GEditor)
	{
		TArray<FAssetData> Assets = { Item.Issue.Asset };
		GEditor->SyncBrowserToObjects(Assets);
	}
}

void SAssetDoctorPanel::OpenOrLocate(const FAssetDoctorItem& Item) const
{
	UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	UObject* Object = Editors && !Item.Issue.IsFolderIssue() && !Item.Issue.CanAutoFix() ? Item.Issue.Asset.GetAsset() : nullptr;
	if (Object)
	{
		Editors->OpenEditorForAsset(Object);
	}
	else
	{
		Locate(Item);
	}
}

void SAssetDoctorPanel::IgnoreIssue(FItemPtr Item)
{
	ApplyProfileChange(FAssetDoctorProfileStore::IgnoreIssue(FAssetDoctorScanner::MakeIgnoreKey(Item->Issue)));
}

void SAssetDoctorPanel::IgnoreItem(FItemPtr Item)
{
	ApplyProfileChange(Item->Issue.IsFolderIssue()
		? FAssetDoctorProfileStore::ExcludeFolder(Item->Issue.FolderPath)
		: FAssetDoctorProfileStore::IgnoreAsset(Item->Issue.Asset.PackageName.ToString()));
}

void SAssetDoctorPanel::ApplyProfileChange(const FAssetDoctorProfileStore::FWriteResult& Result)
{
	Rescan();
	// The rescan starts with a clean banner: what the write has to say (file created, source control failed, session only) comes after it.
	if (!Result.Notice.IsEmpty())
	{
		// Not saved means it holds for this session only: a warning. Otherwise it is news (file created, checked out).
		ShowBanner(Result.Notice, Result.bSaved ? EAssetDoctorBannerKind::Info : EAssetDoctorBannerKind::Warning);
	}
}

void SAssetDoctorPanel::SetGroupChecked(FNodePtr Node, bool bChecked)
{
	for (const FNodePtr& Child : Node->Children)
	{
		if (Child->Item->CanFix())
		{
			Child->Item->bChecked = bChecked;
		}
	}
}

ECheckBoxState SAssetDoctorPanel::GetGroupCheckState(FNodePtr Node) const
{
	int32 NumFixable = 0;
	int32 NumChecked = 0;
	for (const FNodePtr& Child : Node->Children)
	{
		NumFixable += Child->Item->CanFix() ? 1 : 0;
		NumChecked += Child->Item->WillFix() ? 1 : 0;
	}
	return NumChecked == 0 ? ECheckBoxState::Unchecked : NumChecked == NumFixable ? ECheckBoxState::Checked : ECheckBoxState::Undetermined;
}
