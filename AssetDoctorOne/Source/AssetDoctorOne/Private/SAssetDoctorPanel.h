// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetDoctorNaming.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

struct FAssetDoctorIssueItem
{
	FAssetDoctorNameIssue Issue;
	bool bChecked = true;
};

/** The Asset Doctor tab: scan result list with "current name -> suggested name" and batch fix. */
class SAssetDoctorPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAssetDoctorPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Scans folders (recursive) plus individually picked assets, and remembers the scope for rescans. */
	void Scan(const TArray<FString>& InFolders, const TArray<FAssetData>& InAssets);

private:
	using FItemPtr = TSharedPtr<FAssetDoctorIssueItem>;

	TSharedRef<ITableRow> MakeRow(FItemPtr Item, const TSharedRef<STableViewBase>& Owner);
	void RefreshVisibleItems();
	void SetAllChecked(bool bChecked);
	int32 NumChecked() const;
	FText GetSummary() const;
	FReply OnScanProject();
	FReply OnRescan();
	FReply OnFixChecked();
	void OnRowDoubleClicked(FItemPtr Item);

	TArray<FString> ScopeFolders;
	TArray<FAssetData> ScopeAssets;
	bool bHasScanned = false;
	int32 NumScanned = 0;

	TArray<FItemPtr> AllItems;
	TArray<FItemPtr> VisibleItems;
	FString FilterText;
	TSharedPtr<SListView<FItemPtr>> ListView;
};
