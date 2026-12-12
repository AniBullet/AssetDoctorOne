// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetDoctorProfileStore.h"
#include "Core/ProfileEdit.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class SGridPanel;
class SScrollBox;

/**
 * The rules page of the Asset Doctor tab: the project's profile with the standards listed on the left and the selected one edited
 * on the right (scope tabs, parameters, rules). "Excluded folders" and "More" are two more entries of the list.
 * Every control is made from the standard descriptions (Core/Standards.h) by kind (a dropdown for options, a box for a custom
 * value, a tick for a rule), so a new standard or parameter needs no code here.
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

	/** Shows the standard of one profile entry, on that entry's scope tab. An index outside the profile changes nothing. */
	void SelectEntry(int32 Index);
	/** Shows a standard, on its "everything" tab (or the built-in default note when the profile has no such entry). */
	void SelectStandard(const FString& StandardId);
	/** Shows the list of folders that are never checked. */
	void SelectExcludedFolders();
	/** Shows "More": the ignored counts, the priority rule and the Profile.json text. */
	void SelectMore();
	/** The profile entry whose scope tab is shown; INDEX_NONE on the other panes and for a standard without an "everything" entry. */
	int32 GetSelectedEntry() const { return Shown == EPane::Standard ? SelectedEntry : INDEX_NONE; }

	/** Builds the widgets at once instead of at the next frame. For tests. */
	void RebuildNow() { Rebuild(); }

private:
	/** The screenshot test (Tests/AssetDoctorUiShotTests.cpp) stands in for the folder and class pickers it cannot click. */
	friend struct FRulesPageShotAccess;

	enum class EPane : uint8
	{
		Standard,
		ExcludedFolders,
		More,
	};

	// Building
	void Rebuild();
	void RequestRebuild();
	EActiveTimerReturnType OnRebuildTimer(double CurrentTime, float DeltaTime);
	TSharedRef<SWidget> MakeToolbar();
	TSharedRef<SWidget> MakeNotices();
	TSharedRef<SWidget> MakeNav();
	TSharedRef<SWidget> MakeNavRow(const FText& Title, const FText& Count, bool bSelected, bool bDim, bool bDeep, TFunction<void()> OnPick);
	TSharedRef<SWidget> MakeStandardPane();
	TSharedRef<SWidget> MakeTabs(const AssetDoctor::FStandard& Standard);
	TSharedRef<SWidget> MakeAddStrip(const AssetDoctor::FStandard& Standard);
	TSharedRef<SWidget> MakeScopeLine(int32 Index);
	TSharedRef<SWidget> MakeParams(int32 Index, const AssetDoctor::FStandard& Standard);
	void AddParamRows(int32 Index, const AssetDoctor::FParam& Param, SGridPanel& Grid, int32& Row);
	TSharedRef<SWidget> MakeNameTable(int32 Index);
	TSharedRef<SWidget> MakeRules(int32 Index, const AssetDoctor::FStandard& Standard);
	TSharedRef<SWidget> MakeRuleRow(int32 Index, const AssetDoctor::FRule& Rule);
	TSharedRef<SWidget> MakeExcludedPane();
	TSharedRef<SWidget> MakeMorePane();

	// Pieces used by several of those
	struct FChoice
	{
		FText Label;
		bool bChecked = false;
		TFunction<void()> OnPick;
	};
	/** One chip: the item it names and what its "x" does. */
	struct FChip
	{
		FString Item;
		TFunction<void()> OnRemove;
	};
	/** A menu of radio entries, one per choice. */
	static TSharedRef<SWidget> MakeMenu(const TArray<FChoice>& Choices);
	static TSharedRef<SWidget> MakeDropdown(const FText& Current, TArray<FChoice> Choices, bool bEnabled = true);
	/** The severity dropdown of a rule: no frame, one width, the text coloured by level (subdued when the rule is off). */
	static TSharedRef<SWidget> MakeLevelDropdown(const FText& Current, const FSlateColor& Color, TArray<FChoice> Choices, bool bEnabled);
	/** A text box that applies its text when it is committed; Validate returns the reason a text is not acceptable, empty when it is. */
	static TSharedRef<SWidget> MakeValueBox(const FString& Text, const FText& Hint, int32 Width, TFunction<FText(const FString&)> Validate, TFunction<void(const FString&)> Apply);
	/** A label, then chips (or WhenEmpty), then the buttons, flowing as one line that wraps. */
	static TSharedRef<SWidget> MakeChips(const FText& Label, const TArray<FChip>& Chips, const FText& WhenEmpty, const TArray<TSharedRef<SWidget>>& Buttons);
	/** Opens a menu that lets the user pick one folder / one class, then calls OnPicked with its path. */
	static TSharedRef<SWidget> MakeFolderButton(TFunction<void(const FString&)> OnPicked);
	static TSharedRef<SWidget> MakeClassButton(const FText& Label, TFunction<void(const FString&)> OnPicked);

	static FString ParamKey(int32 Index, const AssetDoctor::FParam& Param);
	bool IsCustomShown(int32 Index, const AssetDoctor::FParam& Param) const;
	/** The profile entry at Index, or null. */
	const AssetDoctor::FEntry* EntryAt(int32 Index) const;
	/** The index of the entry of a standard that applies everywhere (no folders, no types), or INDEX_NONE. */
	int32 FindBaseEntry(const FString& StandardId) const;
	/** Keeps the selection pointing at something that exists after the profile changed. */
	void FixSelection();
	FText ScopeText(const AssetDoctor::FEntry& Entry) const;
	FString ProfileText() const;
	void CancelAdd();

	// State
	AssetDoctor::FProfile Model;
	FAssetDoctorProfileStore::FLoaded Loaded;
	FText Notice;
	FSimpleDelegate OnProfileChanged;
	EPane Shown = EPane::Standard;
	FString SelectedStandard;
	/** The entry of SelectedStandard whose tab is open; INDEX_NONE = the "everything" tab of a standard that has no such entry. */
	int32 SelectedEntry = INDEX_NONE;
	/** Parameters the user switched to "Custom...": the value may equal one of the options and still be shown as the user's own. */
	TSet<FString> CustomChosen;
	bool bRestoreAsk = false;
	bool bRebuildQueued = false;
	/** The prefix typed next to "Add type..." in a custom naming table. */
	FString NewPrefix;
	/** The custom naming table is unfolded, and what its filter box holds. Both reset when another pane or tab is shown. */
	bool bNameTableOpen = false;
	FString NameFilter;

	/** The "+ Add override" strip is open, with the scope picked so far. */
	bool bAdding = false;
	TArray<FString> AddFolders;
	TArray<FString> AddTypes;

	/** What the pane showed when it was last built, so a rebuild for an edit keeps the scroll position and a new selection starts at the top. */
	FString BuiltKey;
	TSharedPtr<SBox> Host;
	TSharedPtr<SScrollBox> PaneScroll;
};
