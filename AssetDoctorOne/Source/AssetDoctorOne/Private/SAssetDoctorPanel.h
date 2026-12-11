// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorTypes.h"
#include "Input/Reply.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STreeView.h"

class SAssetDoctorRulesPage;

/** One issue as shown in the list, plus what the user decided about it. */
struct FAssetDoctorItem
{
	FAssetDoctorIssue Issue;
	/** The name the asset will get. Starts as the suggestion, editable in the row. */
	FString NewName;
	bool bChecked = false;
	/** Why NewName cannot be used. Empty = fine. */
	FText Problem;
	/** True while the name is being typed; otherwise the row shows the name with its changes highlighted. */
	bool bEditing = false;
	/** Rich text for NewName with the changed characters marked, and the name it was built for. */
	FString DiffSource;
	FText DiffMarkup;

	bool CanFix() const { return Issue.CanAutoFix() && Problem.IsEmpty(); }
	bool WillFix() const { return bChecked && CanFix(); }
};

/** Tree node: a group header or one issue under it. */
struct FAssetDoctorNode
{
	FString GroupKey;
	FText Title;
	FText Why;
	FText HowToFix;
	TOptional<bool> AutoFix; // set when the group is a rule
	TArray<TSharedPtr<FAssetDoctorNode>> Children;
	TSharedPtr<FAssetDoctorItem> Item; // null for group headers

	bool IsGroup() const { return !Item.IsValid(); }
};

enum class EAssetDoctorPage : uint8
{
	Results,
	Rules,
};

enum class EAssetDoctorGroupBy : uint8
{
	Rule,
	Folder,
	Type,
};

/**
 * The Asset Doctor tab. Scan -> issues grouped by rule with "old name -> new name" previews -> fix what is checked.
 * Design and reasoning: docs/design/ui-v2.html
 */
class SAssetDoctorPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAssetDoctorPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Scans folders (recursive) plus individually picked assets, and remembers the scope for rescans. */
	void Scan(const TArray<FString>& InFolders, const TArray<FAssetData>& InAssets);

	// F5 rescans, Ctrl+F jumps to the search box.
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	using FNodePtr = TSharedPtr<FAssetDoctorNode>;
	using FItemPtr = TSharedPtr<FAssetDoctorItem>;

	// Building
	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakePageBar();
	void ShowPage(EAssetDoctorPage NewPage);
	TSharedRef<SWidget> MakeHealthBar();
	TSharedRef<SWidget> MakeFilterBar();
	TSharedRef<SWidget> MakeBulkBar();
	TSharedRef<SWidget> MakeBanner();
	TSharedRef<SWidget> MakeProfileNotice();
	TSharedRef<SWidget> MakeFooter();
	TSharedRef<SWidget> MakeSeverityToggle(EAssetDoctorSeverity Severity, const FText& Label, const FLinearColor& Color);
	TSharedRef<SWidget> MakeScanMenu();
	TSharedRef<ITableRow> MakeRow(FNodePtr Node, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<SWidget> MakeGroupRow(FNodePtr Node);
	TSharedRef<SWidget> MakeItemRow(FNodePtr Node);
	TSharedPtr<SWidget> MakeContextMenu();

	// State
	void Rescan();
	/** After "Ignore" changed the profile: scans again, then shows what the write has to say (file created, source control failed, this session only). */
	void ApplyProfileChange(const FAssetDoctorProfileStore::FWriteResult& Result);
	bool HasScanned() const { return bHasScanned; }
	void ToggleDeepScan();
	bool IsDeepScan() const { return bDeepScan; }
	void RevalidateNames();
	void RebuildTree();
	bool PassesFilter(const FAssetDoctorItem& Item) const;
	const FAssetDoctorRuleInfo* FindRule(FName RuleId) const;
	int32 CountSeverity(EAssetDoctorSeverity Severity) const;
	int32 NumToFix() const;
	FString GetScopeLabel() const;

	// Actions
	void ScanProject();
	void ScanContentBrowserSelection();
	FReply OnFix();
	FReply OnApplyBulk();
	FReply OnResetNames();
	FReply OnFixRedirectors();
	FReply OnUndoRenames();
	TSharedRef<SWidget> MakeExportMenu();
	void ExportHtml();
	void ExportJson(bool bToClipboard);
	void LoadLastScope();
	/** Versions, settings summary and the last result as text, for bug reports. */
	void CopyDiagnostics();
	FReply OnOpenSettings();
	void Locate(const FAssetDoctorItem& Item) const;
	/** What a double-click does: issues to fix by hand open the asset, everything else is shown in the Content Browser. */
	void OpenOrLocate(const FAssetDoctorItem& Item) const;
	void IgnoreItem(FItemPtr Item);
	void IgnoreIssue(FItemPtr Item);
	void SetGroupChecked(FNodePtr Node, bool bChecked);
	ECheckBoxState GetGroupCheckState(FNodePtr Node) const;

	// Scope
	TArray<FString> ScopeFolders;
	TArray<FAssetData> ScopeAssets;
	bool bHasScanned = false;
	TSharedPtr<class SSearchBox> SearchBox;
	/** True while Scan runs, so progress dialogs pumping Slate cannot start a second one. */
	bool bScanning = false;
	bool bDeepScan = false;
	bool bShowBulk = false;
	/** The folders of the last folder scan in an earlier session, offered on the start screen. */
	TArray<FString> LastFolders;

	// Result
	FAssetDoctorReport Report;
	TArray<FAssetDoctorRuleInfo> Rules;
	TArray<FItemPtr> Items;
	TArray<FNodePtr> RootNodes;
	// Counted once per scan; the texts that show them are polled every frame.
	int32 SeverityCounts[3] = { 0, 0, 0 };
	int32 NumFixableTotal = 0;
	TSet<FString> CollapsedGroups;

	// Pages: the results, and the rules page that edits the profile.
	EAssetDoctorPage Page = EAssetDoctorPage::Results;
	TSharedPtr<SAssetDoctorRulesPage> RulesPage;
	/** The rules page saved a change after the last scan, so that scan no longer shows what the profile says. */
	bool bProfileChangedSinceScan = false;

	// View
	EAssetDoctorGroupBy GroupBy = EAssetDoctorGroupBy::Rule;
	TOptional<EAssetDoctorSeverity> SeverityFilter;
	FString SearchText;
	FString FindText;
	FString ReplaceText;
	FText BannerText;
	/** What is wrong in the profile file of the last scan. Cleared by the next scan. */
	FText ProfileNotice;
	TArray<FString> RedirectorFolders;
	/** The last Fix in reverse: each renamed asset as it is now, with the name it had before. Offered in the banner until the next scan. */
	TArray<FAssetDoctorRename> UndoRenames;
	TArray<FString> UndoFolders;

	TSharedPtr<STreeView<FNodePtr>> TreeView;
};
