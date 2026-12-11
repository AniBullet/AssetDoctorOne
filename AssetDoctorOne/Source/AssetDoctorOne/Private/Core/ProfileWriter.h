// Copyright Bullet.S. MIT License.
//
// Writing a profile file: a profile in memory -> JSON tree -> text, and the small edits the panel makes to a file that is
// already there ("Ignore" adds a line to a list). Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// The text is the same on every machine and every engine version (2-space indent, one list item per line, members in
// a fixed order), so a change to the profile shows up in a diff as exactly the lines that changed.
//
// Edits work on the JSON tree that was read from the file, not on a profile: what the plugin does not know
// (unknown fields, fields of a newer version) stays in the file, where it was.

#pragma once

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
		inline const char* LevelName(ERuleLevel Level)
		{
			switch (Level)
			{
			case ERuleLevel::Off: return "off";
			case ERuleLevel::Error: return "error";
			case ERuleLevel::Warning: return "warning";
			default: return "info";
			}
		}

		inline FJsonNode StringList(const std::vector<std::string>& Items)
		{
			std::vector<FJsonNode> Nodes;
			for (const std::string& Item : Items)
			{
				Nodes.push_back(FJsonNode::String(Item));
			}
			return FJsonNode::Array(std::move(Nodes));
		}

		/** "4096" is the number 4096; "007" and "1e3" stay texts, they would not read back as they are. */
		inline bool IsWholeNumberText(const std::string& Text, long long& Out)
		{
			long long Value = 0;
			if (!ProfileDetail::ParseNumber(Text, Value) || std::to_string(Value) != Text || Value < 0)
			{
				return false;
			}
			Out = Value;
			return true;
		}

		inline FJsonNode TextOrNumber(const std::string& Text)
		{
			long long Number = 0;
			return IsWholeNumberText(Text, Number) ? FJsonNode::Number(double(Number)) : FJsonNode::String(Text);
		}

		/** class path -> prefix text, or { prefix, suffix, parent }, or a list of those for a class with several rows. */
		inline FJsonNode NameTable(const std::vector<FNameRow>& Rows)
		{
			std::vector<std::string> Classes;
			for (const FNameRow& Row : Rows)
			{
				if (std::find(Classes.begin(), Classes.end(), Row.AssetClass) == Classes.end())
				{
					Classes.push_back(Row.AssetClass);
				}
			}
			std::vector<std::pair<std::string, FJsonNode>> Members;
			for (const std::string& Class : Classes)
			{
				std::vector<FJsonNode> Written;
				for (const FNameRow& Row : Rows)
				{
					if (Row.AssetClass != Class)
					{
						continue;
					}
					if (Row.Suffix.empty() && Row.ParentClass.empty())
					{
						Written.push_back(FJsonNode::String(Row.Prefix));
						continue;
					}
					std::vector<std::pair<std::string, FJsonNode>> Fields;
					if (!Row.Prefix.empty())
					{
						Fields.emplace_back("prefix", FJsonNode::String(Row.Prefix));
					}
					if (!Row.Suffix.empty())
					{
						Fields.emplace_back("suffix", FJsonNode::String(Row.Suffix));
					}
					if (!Row.ParentClass.empty())
					{
						Fields.emplace_back("parent", FJsonNode::String(Row.ParentClass));
					}
					Written.push_back(FJsonNode::Object(std::move(Fields)));
				}
				Members.emplace_back(Class, Written.size() == 1 ? std::move(Written[0]) : FJsonNode::Array(std::move(Written)));
			}
			return FJsonNode::Object(std::move(Members));
		}

		inline FJsonNode Params(const FEntry& Entry)
		{
			const FStandard* Standard = FindStandard(Entry.Standard);
			std::vector<std::pair<std::string, FJsonNode>> Members;
			for (const auto& Pair : Entry.Params)
			{
				const FParam* Param = nullptr;
				if (Standard)
				{
					for (const FParam& Candidate : Standard->Params)
					{
						if (Pair.first == Candidate.Id)
						{
							Param = &Candidate;
						}
					}
				}
				const std::vector<std::string>* List = nullptr;
				for (const auto& Custom : Entry.Lists)
				{
					if (Custom.first == Pair.first)
					{
						List = &Custom.second;
					}
				}
				if (List)
				{
					std::vector<FJsonNode> Items;
					for (const std::string& Item : *List)
					{
						Items.push_back(TextOrNumber(Item));
					}
					Members.emplace_back(Pair.first, FJsonNode::Array(std::move(Items)));
				}
				else if (Param && Param->Kind == EParamKind::Choice && Pair.second == "custom" && !Entry.NameTable.empty())
				{
					Members.emplace_back(Pair.first, NameTable(Entry.NameTable));
				}
				else if (Param && Param->Kind == EParamKind::Number)
				{
					Members.emplace_back(Pair.first, TextOrNumber(Pair.second));
				}
				else
				{
					Members.emplace_back(Pair.first, FJsonNode::String(Pair.second));
				}
			}
			return FJsonNode::Object(std::move(Members));
		}

		inline FJsonNode EntryNode(const FEntry& Entry)
		{
			std::vector<std::pair<std::string, FJsonNode>> Members;
			Members.emplace_back("standard", FJsonNode::String(Entry.Standard));
			if (!Entry.Folders.empty())
			{
				Members.emplace_back("folders", StringList(Entry.Folders));
			}
			if (!Entry.AssetClasses.empty())
			{
				Members.emplace_back("types", StringList(Entry.AssetClasses));
			}
			if (!Entry.bEnabled)
			{
				Members.emplace_back("enabled", FJsonNode::Bool(false));
			}
			if (!Entry.Params.empty())
			{
				Members.emplace_back("params", Params(Entry));
			}
			// Only differences from a rule's default level: reading drops the others, and a file written from what was read stays the same.
			std::vector<std::pair<std::string, FJsonNode>> Rules;
			const FStandard* Standard = FindStandard(Entry.Standard);
			for (const auto& Pair : Entry.Rules)
			{
				bool bDefault = false;
				if (Standard)
				{
					for (const FRule& Rule : Standard->Rules)
					{
						bDefault = bDefault || (Pair.first == Rule.Id && DefaultLevel(Rule) == Pair.second);
					}
				}
				if (!bDefault)
				{
					Rules.emplace_back(Pair.first, FJsonNode::String(LevelName(Pair.second)));
				}
			}
			if (!Rules.empty())
			{
				Members.emplace_back("rules", FJsonNode::Object(std::move(Rules)));
			}
			return FJsonNode::Object(std::move(Members));
		}

		inline void AppendQuoted(std::string& Out, const std::string& Text)
		{
			Out += '"';
			for (const char Ch : Text)
			{
				switch (Ch)
				{
				case '"': Out += "\\\""; break;
				case '\\': Out += "\\\\"; break;
				case '\n': Out += "\\n"; break;
				case '\r': Out += "\\r"; break;
				case '\t': Out += "\\t"; break;
				case '\b': Out += "\\b"; break;
				case '\f': Out += "\\f"; break;
				default:
					if (static_cast<unsigned char>(Ch) < 0x20)
					{
						char Escape[8];
						std::snprintf(Escape, sizeof(Escape), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(Ch)));
						Out += Escape;
					}
					else
					{
						Out += Ch; // UTF-8 bytes go through as they are
					}
				}
			}
			Out += '"';
		}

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
				AppendQuoted(Out, Node.Text);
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
					AppendQuoted(Out, Node.Keys[Index]);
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
				Root.Items.push_back(StringList(Initial));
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
	}

	/** The profile as a JSON tree: what ReadProfile reads back into the same profile. Always version 1, whatever version was read. */
	inline FJsonNode WriteProfile(const FProfile& Profile)
	{
		std::vector<FJsonNode> Entries;
		for (const FEntry& Entry : Profile.Entries)
		{
			Entries.push_back(ProfileWriterDetail::EntryNode(Entry));
		}
		std::vector<std::pair<std::string, FJsonNode>> Members;
		Members.emplace_back("version", FJsonNode::Number(1));
		Members.emplace_back("entries", FJsonNode::Array(std::move(Entries)));
		Members.emplace_back("excludedFolders", ProfileWriterDetail::StringList(Profile.ExcludedFolders));
		Members.emplace_back("ignoredAssets", ProfileWriterDetail::StringList(Profile.IgnoredAssets));
		Members.emplace_back("ignoredIssues", ProfileWriterDetail::StringList(Profile.IgnoredIssues));
		return FJsonNode::Object(std::move(Members));
	}

	/** The text of a JSON tree, UTF-8, ending in a newline. */
	inline std::string ToJsonText(const FJsonNode& Root)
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
