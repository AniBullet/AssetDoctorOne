// Copyright Bullet.S. MIT License.
//
// Writing a profile file: a profile in memory -> JSON tree -> text, and the small edits the panel makes to a file that is
// already there ("Ignore" adds a line to a list). Entries are written by Catalog.h's EntryToNode, the same shape the
// catalog shows as default entries. Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// The text is the same on every machine and every engine version (2-space indent, one list item per line, members in
// a fixed order), so a change to the profile shows up in a diff as exactly the lines that changed.
//
// Edits work on the JSON tree that was read from the file, not on a profile: what the plugin does not know
// (unknown fields, fields of a newer version) stays in the file, where it was.

#pragma once

#include "Catalog.h"
#include "ProfileReader.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	namespace ProfileWriterDetail
	{
		/** Like Catalog.h's ToJsonText, except that every list item gets its own line, so adding one is a one-line diff. */
		inline void AppendNode(std::string& Out, const FJsonNode& Node, int Depth)
		{
			const std::string Inner(std::size_t(Depth + 1) * 2, ' ');
			const std::string Outer(std::size_t(Depth) * 2, ' ');
			switch (Node.Type)
			{
			case FJsonNode::EType::Null:
				Out += "null";
				break;
			case FJsonNode::EType::Bool:
				Out += Node.bValue ? "true" : "false";
				break;
			case FJsonNode::EType::Number:
			{
				char Text[40];
				if (Node.Num == std::floor(Node.Num) && std::fabs(Node.Num) < 1e15)
				{
					std::snprintf(Text, sizeof(Text), "%lld", static_cast<long long>(Node.Num));
				}
				else
				{
					std::snprintf(Text, sizeof(Text), "%.17g", Node.Num);
				}
				Out += Text;
				break;
			}
			case FJsonNode::EType::String:
				CatalogDetail::AppendEscaped(Out, Node.Text);
				break;
			case FJsonNode::EType::Array:
				if (Node.Items.empty())
				{
					Out += "[]";
					break;
				}
				Out += "[\n";
				for (std::size_t Index = 0; Index < Node.Items.size(); ++Index)
				{
					Out += Inner;
					AppendNode(Out, Node.Items[Index], Depth + 1);
					Out += Index + 1 < Node.Items.size() ? ",\n" : "\n";
				}
				Out += Outer + "]";
				break;
			case FJsonNode::EType::Object:
				if (Node.Items.empty())
				{
					Out += "{}";
					break;
				}
				Out += "{\n";
				for (std::size_t Index = 0; Index < Node.Items.size(); ++Index)
				{
					Out += Inner;
					CatalogDetail::AppendEscaped(Out, Node.Keys[Index]);
					Out += ": ";
					AppendNode(Out, Node.Items[Index], Depth + 1);
					Out += Index + 1 < Node.Items.size() ? ",\n" : "\n";
				}
				Out += Outer + "}";
				break;
			}
		}

		/** Appends Item to the list at Field unless it is there (ignoring case; for folders also a trailing slash). Absent field: Initial first. */
		inline bool AddToList(FJsonNode& Root, const char* Field, const std::string& Item, bool bFolder, const std::vector<std::string>& Initial)
		{
			if (!Root.IsObject())
			{
				return false;
			}
			auto Key = [bFolder](const std::string& Text) { return ProfileDetail::Lower(bFolder ? ProfileDetail::TrimTrailingSlashes(Text) : Text); };
			FJsonNode* List = nullptr;
			for (std::size_t Index = 0; Index < Root.Keys.size(); ++Index)
			{
				if (Root.Keys[Index] == Field)
				{
					List = &Root.Items[Index];
				}
			}
			if (!List)
			{
				Root.Keys.push_back(Field);
				Root.Items.push_back(CatalogDetail::StringList(Initial));
				List = &Root.Items.back();
			}
			if (!List->IsArray())
			{
				return false;
			}
			const std::string Wanted = Key(Item);
			for (const FJsonNode& Existing : List->Items)
			{
				if (Existing.IsString() && Key(Existing.Text) == Wanted)
				{
					return true;
				}
			}
			List->Items.push_back(FJsonNode::String(Item));
			return true;
		}

		inline const FJsonNode* FindMember(const FJsonNode& Object, const std::string& Key)
		{
			for (std::size_t Index = 0; Index < Object.Keys.size(); ++Index)
			{
				if (Object.Keys[Index] == Key)
				{
					return &Object.Items[Index];
				}
			}
			return nullptr;
		}

		inline FJsonNode* FindMember(FJsonNode& Object, const std::string& Key)
		{
			return const_cast<FJsonNode*>(FindMember(static_cast<const FJsonNode&>(Object), Key));
		}

		inline bool SameRows(const std::vector<FNameRow>& A, const std::vector<FNameRow>& B)
		{
			return std::equal(A.begin(), A.end(), B.begin(), B.end(), [](const FNameRow& X, const FNameRow& Y)
			{
				return X.AssetClass == Y.AssetClass && X.ParentClass == Y.ParentClass && X.Prefix == Y.Prefix && X.Suffix == Y.Suffix;
			});
		}

		/** The entry says the same as it did when it was read: the user did not edit it. */
		inline bool SameEntry(const FEntry& A, const FEntry& B)
		{
			return A.Standard == B.Standard && A.Folders == B.Folders && A.AssetClasses == B.AssetClasses && A.bEnabled == B.bEnabled
				&& A.Params == B.Params && A.Lists == B.Lists && SameRows(A.NameTable, B.NameTable) && A.Rules == B.Rules;
		}

		/** Copies into Object the members of Source that Known rejects and Object does not have yet, at the end. */
		template <typename FIsKnown>
		void KeepUnknownMembers(FJsonNode& Object, const FJsonNode& Source, FIsKnown IsKnown)
		{
			for (std::size_t Index = 0; Index < Source.Keys.size(); ++Index)
			{
				if (!IsKnown(Source.Keys[Index]) && !FindMember(Object, Source.Keys[Index]))
				{
					Object.Keys.push_back(Source.Keys[Index]);
					Object.Items.push_back(Source.Items[Index]);
				}
			}
		}

		/** An edited entry as written from the profile, plus what the plugin did not know in the entry it was read from: fields, parameters, rules. */
		inline FJsonNode EditedEntryNode(const FEntry& Entry, const FJsonNode& Source)
		{
			FJsonNode Node = EntryToNode(Entry);
			KeepUnknownMembers(Node, Source, [](const std::string& Key)
			{
				return Key == "standard" || Key == "folders" || Key == "types" || Key == "enabled" || Key == "params" || Key == "rules";
			});
			const FStandard* Standard = FindStandard(Entry.Standard);
			auto KeepInside = [&Node, &Source](const char* Field, auto IsKnown)
			{
				const FJsonNode* Old = FindMember(Source, Field);
				if (!Old || !Old->IsObject())
				{
					return;
				}
				FJsonNode* New = FindMember(Node, Field);
				if (!New)
				{
					Node.Keys.push_back(Field);
					Node.Items.push_back(FJsonNode::Object({}));
					New = &Node.Items.back();
				}
				KeepUnknownMembers(*New, *Old, IsKnown);
				if (New->Items.empty())
				{
					Node.Keys.pop_back();
					Node.Items.pop_back();
				}
			};
			KeepInside("params", [Standard](const std::string& Key)
			{
				return Standard && std::any_of(Standard->Params.begin(), Standard->Params.end(), [&Key](const FParam& Param) { return Key == Param.Id; });
			});
			KeepInside("rules", [Standard](const std::string& Key)
			{
				return Standard && std::any_of(Standard->Rules.begin(), Standard->Rules.end(), [&Key](const FRule& Rule) { return Key == Rule.Id; });
			});
			return Node;
		}

		/**
		 * The file's entries with the profile's in them. An entry the user did not edit stays as written, invalid values included; an edited
		 * one is rewritten and keeps what the plugin did not know in it; an entry the reader could not use stays where it stood.
		 */
		inline FJsonNode MergeEntries(const FJsonNode* OldEntries, const std::vector<FEntry>& Entries)
		{
			const std::size_t NumOld = OldEntries && OldEntries->IsArray() ? OldEntries->Items.size() : 0;
			std::vector<FEntry> AsRead(NumOld); // what the reader made of each old entry; Standard empty = it could not use it
			if (NumOld > 0)
			{
				const FJsonNode Wrapper = FJsonNode::Object({ { "version", FJsonNode::Number(1) }, { "entries", *OldEntries } });
				for (FEntry& Read : ReadProfile(Wrapper).Profile.Entries)
				{
					AsRead[std::size_t(Read.FileIndex)] = std::move(Read);
				}
			}
			auto FromFile = [&](const FEntry& Entry)
			{
				return Entry.FileIndex >= 0 && std::size_t(Entry.FileIndex) < NumOld && AsRead[std::size_t(Entry.FileIndex)].Standard == Entry.Standard;
			};

			std::vector<FJsonNode> Out;
			std::size_t NextOld = 0;
			auto KeepUnusable = [&](std::size_t Until)
			{
				for (; NextOld < Until; ++NextOld)
				{
					if (AsRead[NextOld].Standard.empty())
					{
						Out.push_back(OldEntries->Items[NextOld]);
					}
				}
			};
			std::size_t LastFromFile = Entries.size();
			for (std::size_t Index = 0; Index < Entries.size(); ++Index)
			{
				LastFromFile = FromFile(Entries[Index]) ? Index : LastFromFile;
			}
			if (LastFromFile == Entries.size())
			{
				KeepUnusable(NumOld);
			}
			for (std::size_t Index = 0; Index < Entries.size(); ++Index)
			{
				const FEntry& Entry = Entries[Index];
				if (!FromFile(Entry))
				{
					Out.push_back(EntryToNode(Entry));
					continue;
				}
				const std::size_t Source = std::size_t(Entry.FileIndex);
				KeepUnusable(Source + 1);
				Out.push_back(SameEntry(Entry, AsRead[Source]) ? OldEntries->Items[Source] : EditedEntryNode(Entry, OldEntries->Items[Source]));
				if (Index == LastFromFile)
				{
					KeepUnusable(NumOld);
				}
			}
			return FJsonNode::Array(std::move(Out));
		}
	}

	/** The profile as a JSON tree: what ReadProfile reads back into the same profile. Always version 1, whatever version was read. */
	inline FJsonNode WriteProfile(const FProfile& Profile)
	{
		std::vector<FJsonNode> Entries;
		for (const FEntry& Entry : Profile.Entries)
		{
			Entries.push_back(EntryToNode(Entry));
		}
		std::vector<std::pair<std::string, FJsonNode>> Members;
		Members.emplace_back("version", FJsonNode::Number(1));
		Members.emplace_back("entries", FJsonNode::Array(std::move(Entries)));
		Members.emplace_back("excludedFolders", CatalogDetail::StringList(Profile.ExcludedFolders));
		Members.emplace_back("ignoredAssets", CatalogDetail::StringList(Profile.IgnoredAssets));
		Members.emplace_back("ignoredIssues", CatalogDetail::StringList(Profile.IgnoredIssues));
		return FJsonNode::Object(std::move(Members));
	}

	/**
	 * Puts a profile into the JSON tree of a file that is already there. The members the plugin writes (entries, excluded
	 * folders, ignored assets and issues) take the profile's content in the place they stand, or are added at the end; every
	 * other member, and the version of a file, stays as it is. Entries are matched to the file by FEntry::FileIndex: one the
	 * user did not edit stays as written, an edited one keeps the fields, parameters and rules the plugin does not know, and
	 * one the reader could not use stays where it stood. False, tree untouched: the root is not an object.
	 */
	inline bool ApplyProfile(FJsonNode& Root, const FProfile& Profile)
	{
		if (!Root.IsObject())
		{
			return false;
		}
		FJsonNode Written = WriteProfile(Profile);
		*ProfileWriterDetail::FindMember(Written, "entries") = ProfileWriterDetail::MergeEntries(ProfileWriterDetail::FindMember(static_cast<const FJsonNode&>(Root), "entries"), Profile.Entries);
		for (std::size_t Index = 0; Index < Written.Keys.size(); ++Index)
		{
			if (FJsonNode* Existing = ProfileWriterDetail::FindMember(Root, Written.Keys[Index]))
			{
				if (Written.Keys[Index] != "version")
				{
					*Existing = Written.Items[Index];
				}
			}
			else
			{
				Root.Keys.push_back(Written.Keys[Index]);
				Root.Items.push_back(Written.Items[Index]);
			}
		}
		return true;
	}

	/** The text of a profile file's JSON tree, UTF-8, one list item per line, ending in a newline. */
	inline std::string ToProfileText(const FJsonNode& Root)
	{
		std::string Out;
		ProfileWriterDetail::AppendNode(Out, Root, 0);
		Out += '\n';
		return Out;
	}

	// Edits of a profile file's JSON tree. False: the file cannot be edited safely (the root is not an object, or the field is
	// not a list) and the tree is as it was. Adding what is already there succeeds and changes nothing.

	/** Key: "RuleId|/Game/Env/Rock". */
	inline bool AddIgnoredIssue(FJsonNode& Root, const std::string& Key)
	{
		return ProfileWriterDetail::AddToList(Root, "ignoredIssues", Key, false, {});
	}

	/** PackageName: "/Game/Env/Rock". */
	inline bool AddIgnoredAsset(FJsonNode& Root, const std::string& PackageName)
	{
		return ProfileWriterDetail::AddToList(Root, "ignoredAssets", PackageName, false, {});
	}

	/** A file without "excludedFolders" excludes the built-in folders: they are written out first so they do not vanish. */
	inline bool AddExcludedFolder(FJsonNode& Root, const std::string& Folder)
	{
		return ProfileWriterDetail::AddToList(Root, "excludedFolders", Folder, true, DefaultProfile().ExcludedFolders);
	}
}
