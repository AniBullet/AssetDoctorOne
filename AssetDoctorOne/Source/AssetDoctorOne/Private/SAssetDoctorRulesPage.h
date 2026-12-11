// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetDoctorProfileStore.h"
#include "Core/ProfileEdit.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SScrollBox;

/**
 * The rules page of the Asset Doctor tab: the project's profile as an overview table, a row opens to edit, "Add row" and
 * "Restore defaults". Every control is made from the standard descriptions (Core/Standards.h) by kind (a dropdown for options,
 * a box for a custom value, a tick for a rule), so a new standard or parameter needs no code here.
 * Every change is saved to Config/AssetDoctorOne/Profile.json at once (FAssetDoctorProfileStore::SaveProfile).
 * Design: docs/design/ui-v2.html (page "Rules"), docs/design/profile.md.
 */
class SAssetDoctorRulesPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAssetDoctorRulesPage) {}
		/** The profile file changed (saved or restored): scans before this are out of date. */
		SLATE_EVENT(FSimpleDelegate, OnProfileChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Reads the profile again: "Ignore" on the results page and hand edits change the file behind the page's back. */
	void Reload();
	/** Reload, then show it: for when the page comes back to the front. */
	void Refresh() { Reload(); RequestRebuild(); }

	/**
	 * Changes the profile, saves it and shows what the file holds afterwards. Change gets the profile in force. This is what every
	 * control calls; nothing is saved when the change leaves the profile as it was.
	 */
	void Edit(TFunctionRef<void(AssetDoctor::FProfile&)> Change);

	const AssetDoctor::FProfile& GetProfile() const { return Model; }
	/** The profile file exists, so the rows below are what is saved. */
	bool HasFile() const { return !Loaded.File.IsEmpty(); }
	/** The file is not valid JSON: it is shown but cannot be edited from here (it can be restored to the defaults). */
	bool IsReadOnly() const { return Loaded.bUnreadable; }
	/** What the last save said (file created, source control, not saved); empty when there is nothing to say. */
	const FText& GetNotice() const { return Notice; }
	/** Opens one row for editing (INDEX_NONE closes them all). */
	void Expand(int32 Index) { Expanded = Index; RequestRebuild(); }
	/** Builds the widgets at once instead of at the next frame. For tests. */
	void RebuildNow() { Rebuild(); }

private:
	// Building
	void Rebuild();
	void RequestRebuild();
	EActiveTimerReturnType OnRebuildTimer(double CurrentTime, float DeltaTime);
	TSharedRef<SWidget> MakeToolbar();
	TSharedRef<SWidget> MakeNotices();
	TSharedRef<SWidget> MakeAddPanel();
	TSharedRef<SWidget> MakeTable();
	TSharedRef<SWidget> MakeEntryRow(int32 Index);
	TSharedRef<SWidget> MakeEditor(int32 Index);
	TSharedRef<SWidget> MakeParamEditor(int32 Index, const AssetDoctor::FParam& Param);
	TSharedRef<SWidget> MakeNameTable(int32 Index, const AssetDoctor::FParam& Param);
	TSharedRef<SWidget> MakeRuleRow(int32 Index, const AssetDoctor::FRule& Rule);
	TSharedRef<SWidget> MakeFooter();

	// Pieces used by several of those
	struct FChoice
	{
		FText Label;
		bool bChecked = false;
		TFunction<void()> OnPick;
	};
	static TSharedRef<SWidget> MakeDropdown(const FText& Current, TArray<FChoice> Choices, bool bEnabled = true, float Width = 0.f);
	/** A text box that applies its text when it is committed; Validate returns the reason a text is not acceptable, empty when it is. */
	static TSharedRef<SWidget> MakeValueBox(const FString& Text, const FText& Hint, int32 Width, TFunction<FText(const FString&)> Validate, TFunction<void(const FString&)> Apply);
	TSharedRef<SWidget> MakeChips(const TArray<FString>& Items, TFunction<void(const FString&)> OnRemove, const FText& WhenEmpty, const TSharedRef<SWidget>& Button) const;
	/** Opens a menu that lets the user pick one folder / one class, then calls OnPicked with its path. */
	TSharedRef<SWidget> MakeFolderButton(TFunction<void(const FString&)> OnPicked);
	TSharedRef<SWidget> MakeClassButton(const FText& Label, TFunction<void(const FString&)> OnPicked);

	static FString ParamKey(int32 Index, const AssetDoctor::FParam& Param);
	bool IsCustomShown(int32 Index, const AssetDoctor::FParam& Param) const;
	FText ScopeText(const AssetDoctor::FEntry& Entry) const;
	FText StandardTitle(const AssetDoctor::FStandard& Standard) const;
	FText SummaryText(const AssetDoctor::FEntry& Entry) const;
	FString ProfileText() const;
	void CancelAdd();

	// State
	AssetDoctor::FProfile Model;
	FAssetDoctorProfileStore::FLoaded Loaded;
	FText Notice;
	FSimpleDelegate OnProfileChanged;
	int32 Expanded = INDEX_NONE;
	/** Parameters the user switched to "Custom...": the value may equal one of the options and still be shown as the user's own. */
	TSet<FString> CustomChosen;
	bool bRestoreAsk = false;
	bool bRebuildQueued = false;
	/** The prefix typed next to "Add type..." in a custom naming table. */
	FString NewPrefix;

	/** "Add row" in two steps: 0 = closed, 1 = pick the standard, 2 = pick where it applies. */
	int32 AddStep = 0;
	FString AddStandard;
	TArray<FString> AddFolders;
	TArray<FString> AddTypes;

	TSharedPtr<SScrollBox> Scroll;
};
