// Copyright Bullet.S. MIT License.

#include "SAssetDoctorPanel.h"

#include "Editor.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "AssetDoctorPanel"

namespace AssetDoctorColumns
{
	static const FName Check("Check");
	static const FName Current("Current");
	static const FName Suggested("Suggested");
	static const FName Type("Type");
	static const FName Folder("Folder");
}

class SAssetDoctorIssueRow : public SMultiColumnTableRow<TSharedPtr<FAssetDoctorIssueItem>>
{
public:
	SLATE_BEGIN_ARGS(SAssetDoctorIssueRow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner, TSharedPtr<FAssetDoctorIssueItem> InItem)
	{
		Item = InItem;
		SMultiColumnTableRow::Construct(FSuperRowType::FArguments(), Owner);
	}

	virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
	{
		const FAssetDoctorNameIssue& Issue = Item->Issue;
		const FMargin Padding(6.f, 3.f);

		if (Column == AssetDoctorColumns::Check)
		{
			TSharedPtr<FAssetDoctorIssueItem> ItemRef = Item;
			return SNew(SCheckBox)
				.IsEnabled(!Issue.bConflict)
				.IsChecked_Lambda([ItemRef] { return ItemRef->bChecked && !ItemRef->Issue.bConflict ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([ItemRef](ECheckBoxState State) { ItemRef->bChecked = State == ECheckBoxState::Checked; });
		}
		if (Column == AssetDoctorColumns::Current)
		{
			return SNew(STextBlock).Margin(Padding).Text(FText::FromName(Issue.Asset.AssetName));
		}
		if (Column == AssetDoctorColumns::Suggested)
		{
			return SNew(STextBlock)
				.Margin(Padding)
				.Text(Issue.bConflict
					? FText::Format(LOCTEXT("ConflictFmt", "{0}  (name already taken)"), FText::FromString(Issue.SuggestedName))
					: FText::FromString(Issue.SuggestedName))
				.ColorAndOpacity(Issue.bConflict ? FLinearColor(1.f, 0.45f, 0.2f) : FLinearColor(0.35f, 0.85f, 0.45f))
				.ToolTipText(Issue.bConflict
					? LOCTEXT("ConflictTip", "Another asset in this folder already uses the suggested name, or another fix in this list wants it too. Rename this one by hand.")
					: FText::GetEmpty());
		}
		if (Column == AssetDoctorColumns::Type)
		{
			return SNew(STextBlock).Margin(Padding).Text(FText::FromName(Issue.Asset.AssetClassPath.GetAssetName()));
		}
		return SNew(STextBlock).Margin(Padding).Text(FText::FromName(Issue.Asset.PackagePath)).ColorAndOpacity(FSlateColor::UseSubduedForeground());
	}

private:
	TSharedPtr<FAssetDoctorIssueItem> Item;
};

void SAssetDoctorPanel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("ScanProject", "Scan Project"))
				.ToolTipText(LOCTEXT("ScanProjectTip", "Check every asset under /Game. To check less, right-click folders or assets in the Content Browser."))
				.OnClicked(this, &SAssetDoctorPanel::OnScanProject)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Rescan", "Rescan"))
				.ToolTipText(LOCTEXT("RescanTip", "Run the last scan again."))
				.IsEnabled_Lambda([this] { return bHasScanned; })
				.OnClicked(this, &SAssetDoctorPanel::OnRescan)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SSearchBox)
				.HintText(LOCTEXT("FilterHint", "Filter by name, type or folder"))
				.OnTextChanged_Lambda([this](const FText& Text) { FilterText = Text.ToString(); RefreshVisibleItems(); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
				.Text_Lambda([this] { return FText::Format(LOCTEXT("FixChecked", "Fix Checked ({0})"), NumChecked()); })
				.ToolTipText(LOCTEXT("FixCheckedTip", "Rename the checked assets to their suggested names. References are updated by the editor."))
				.IsEnabled_Lambda([this] { return NumChecked() > 0; })
				.OnClicked(this, &SAssetDoctorPanel::OnFixChecked)
			]
		]

		+ SVerticalBox::Slot().FillHeight(1.f).Padding(8.f, 0.f)
		[
			SAssignNew(ListView, SListView<FItemPtr>)
			.ListItemsSource(&VisibleItems)
			.SelectionMode(ESelectionMode::Single)
			.OnGenerateRow(this, &SAssetDoctorPanel::MakeRow)
			.OnMouseButtonDoubleClick(this, &SAssetDoctorPanel::OnRowDoubleClicked)
			.HeaderRow
			(
				SNew(SHeaderRow)
				+ SHeaderRow::Column(AssetDoctorColumns::Check).FixedWidth(28.f).DefaultLabel(FText::GetEmpty())
				.HeaderContent()
				[
					SNew(SCheckBox)
					.ToolTipText(LOCTEXT("CheckAllTip", "Check or uncheck everything in the list."))
					.IsChecked_Lambda([this]
					{
						const int32 Checked = NumChecked();
						return Checked == 0 ? ECheckBoxState::Unchecked : ECheckBoxState::Checked;
					})
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { SetAllChecked(State == ECheckBoxState::Checked); })
				]
				+ SHeaderRow::Column(AssetDoctorColumns::Current).DefaultLabel(LOCTEXT("ColCurrent", "Current Name")).FillWidth(0.28f)
				+ SHeaderRow::Column(AssetDoctorColumns::Suggested).DefaultLabel(LOCTEXT("ColSuggested", "Suggested Name")).FillWidth(0.28f)
				+ SHeaderRow::Column(AssetDoctorColumns::Type).DefaultLabel(LOCTEXT("ColType", "Type")).FillWidth(0.14f)
				+ SHeaderRow::Column(AssetDoctorColumns::Folder).DefaultLabel(LOCTEXT("ColFolder", "Folder")).FillWidth(0.30f)
			)
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(8.f)
		[
			SNew(STextBlock).Text(this, &SAssetDoctorPanel::GetSummary)
		]
	];
}

void SAssetDoctorPanel::Scan(const TArray<FString>& InFolders, const TArray<FAssetData>& InAssets)
{
	ScopeFolders = InFolders;
	ScopeAssets = InAssets;
	bHasScanned = true;

	TArray<FAssetData> Assets;
	FAssetDoctorNaming::GatherAssets(ScopeFolders, Assets);
	for (const FAssetData& Asset : ScopeAssets)
	{
		if (!Asset.IsRedirector())
		{
			Assets.AddUnique(Asset);
		}
	}
	NumScanned = Assets.Num();

	TArray<FAssetDoctorNameIssue> Issues;
	FAssetDoctorNaming::CheckAssets(Assets, Issues);

	AllItems.Reset();
	for (FAssetDoctorNameIssue& Issue : Issues)
	{
		FItemPtr Item = MakeShared<FAssetDoctorIssueItem>();
		Item->bChecked = !Issue.bConflict;
		Item->Issue = MoveTemp(Issue);
		AllItems.Add(Item);
	}
	RefreshVisibleItems();
}

TSharedRef<ITableRow> SAssetDoctorPanel::MakeRow(FItemPtr Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(SAssetDoctorIssueRow, Owner, Item);
}

void SAssetDoctorPanel::RefreshVisibleItems()
{
	VisibleItems.Reset();
	for (const FItemPtr& Item : AllItems)
	{
		const FAssetDoctorNameIssue& Issue = Item->Issue;
		if (FilterText.IsEmpty()
			|| Issue.Asset.AssetName.ToString().Contains(FilterText)
			|| Issue.SuggestedName.Contains(FilterText)
			|| Issue.Asset.AssetClassPath.GetAssetName().ToString().Contains(FilterText)
			|| Issue.Asset.PackagePath.ToString().Contains(FilterText))
		{
			VisibleItems.Add(Item);
		}
	}
	if (ListView.IsValid())
	{
		ListView->RequestListRefresh();
	}
}

void SAssetDoctorPanel::SetAllChecked(bool bChecked)
{
	// Only what the filter shows, so "filter, check all, fix" works on a subset.
	for (const FItemPtr& Item : VisibleItems)
	{
		Item->bChecked = bChecked && !Item->Issue.bConflict;
	}
}

int32 SAssetDoctorPanel::NumChecked() const
{
	int32 Count = 0;
	for (const FItemPtr& Item : AllItems)
	{
		Count += Item->bChecked && !Item->Issue.bConflict ? 1 : 0;
	}
	return Count;
}

FText SAssetDoctorPanel::GetSummary() const
{
	if (!bHasScanned)
	{
		return LOCTEXT("SummaryIdle", "Click Scan Project, or right-click folders or assets in the Content Browser and choose Check Naming.");
	}
	if (AllItems.Num() == 0)
	{
		return FText::Format(LOCTEXT("SummaryClean", "{0} assets checked. All names follow the convention."), NumScanned);
	}
	const int32 Conflicts = AllItems.FilterByPredicate([](const FItemPtr& Item) { return Item->Issue.bConflict; }).Num();
	return FText::Format(LOCTEXT("SummaryIssues", "{0} assets checked, {1} with naming issues, {2} of them need a manual rename. Double-click a row to find the asset."),
		NumScanned, AllItems.Num(), Conflicts);
}

FReply SAssetDoctorPanel::OnScanProject()
{
	Scan({ TEXT("/Game") }, {});
	return FReply::Handled();
}

FReply SAssetDoctorPanel::OnRescan()
{
	// Copies: Scan assigns to the members it is given.
	const TArray<FString> Folders = ScopeFolders;
	const TArray<FAssetData> Assets = ScopeAssets;
	Scan(Folders, Assets);
	return FReply::Handled();
}

FReply SAssetDoctorPanel::OnFixChecked()
{
	TArray<FAssetDoctorNameIssue> ToFix;
	for (const FItemPtr& Item : AllItems)
	{
		if (Item->bChecked && !Item->Issue.bConflict)
		{
			ToFix.Add(Item->Issue);
		}
	}
	FAssetDoctorNaming::FixIssues(ToFix);

	// Individually picked assets were renamed, so their old registry entries are stale: rescan their folders instead.
	TArray<FString> Folders = ScopeFolders;
	for (const FAssetData& Asset : ScopeAssets)
	{
		Folders.AddUnique(Asset.PackagePath.ToString());
	}
	if (ScopeAssets.Num() > 0)
	{
		// Keep the scope narrow: only names that were in the picked set or are their new names.
		TSet<FName> Wanted;
		for (const FAssetData& Asset : ScopeAssets)
		{
			Wanted.Add(Asset.PackageName);
		}
		for (const FAssetDoctorNameIssue& Issue : ToFix)
		{
			Wanted.Add(FName(*(Issue.Asset.PackagePath.ToString() / Issue.SuggestedName)));
		}
		TArray<FAssetData> InFolders;
		FAssetDoctorNaming::GatherAssets(Folders, InFolders);
		TArray<FAssetData> Picked = InFolders.FilterByPredicate([&Wanted](const FAssetData& Asset) { return Wanted.Contains(Asset.PackageName); });
		const TArray<FString> OriginalFolders = ScopeFolders;
		Scan(OriginalFolders, Picked);
	}
	else
	{
		OnRescan();
	}
	return FReply::Handled();
}

void SAssetDoctorPanel::OnRowDoubleClicked(FItemPtr Item)
{
	if (Item.IsValid() && GEditor)
	{
		TArray<FAssetData> Assets = { Item->Issue.Asset };
		GEditor->SyncBrowserToObjects(Assets);
	}
}

#undef LOCTEXT_NAMESPACE
