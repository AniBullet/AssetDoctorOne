// Copyright Bullet.S. MIT License.
//
// Reads a profile file: a JSON tree in, an FProfile and the list of things that could not be understood out.
// The editor module parses the file with the engine's JSON and converts the result into FJsonNode; everything
// that decides what a file means is here, so the host tests cover it.
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// Nothing in the file is ignored silently. A field this plugin does not know is an unknown field; a field it knows
// with a value that does not fit is an invalid value. Both come back as problems with the place in the file and a
// message in both languages. The part of the file that is fine still applies, and a value that is invalid reads as
// if it were not there (the default). Only the scope of an entry is different: an entry whose folders or types are
// wrong is dropped, because reading it with a wider scope than written could switch a check off for the whole project.
//
// File shape (docs/design/profile.md):
//   { "version": 1,
//     "entries": [ { "standard": "Texture", "folders": [...], "types": [...], "enabled": true,
//                    "params": { "maxSize": 4096 }, "rules": { "Texture.TooBig": "error" } } ],
//     "excludedFolders": [...], "ignoredAssets": [...], "ignoredIssues": [ "Naming.Affix|/Game/Env/rock" ] }
// Absent entries / ignore lists are empty; absent excludedFolders are the built-in ones.

#pragma once

#include "Profile.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	/** A JSON value, as plain data. */
	struct FJsonNode
	{
		enum class EType
		{
			Null,
			Bool,
			Number,
			String,
			Array,
			Object,
		};

		EType Type = EType::Null;
		bool bValue = false;
		double Num = 0.0;
		std::string Text;
		std::vector<FJsonNode> Items;   // array items, or object member values
		std::vector<std::string> Keys;  // object member names, parallel to Items

		static FJsonNode Bool(bool bIn) { FJsonNode N; N.Type = EType::Bool; N.bValue = bIn; return N; }
		static FJsonNode Number(double In) { FJsonNode N; N.Type = EType::Number; N.Num = In; return N; }
		static FJsonNode String(std::string In) { FJsonNode N; N.Type = EType::String; N.Text = std::move(In); return N; }
		static FJsonNode Array(std::vector<FJsonNode> In) { FJsonNode N; N.Type = EType::Array; N.Items = std::move(In); return N; }
		static FJsonNode Object(std::vector<std::pair<std::string, FJsonNode>> Members)
		{
			FJsonNode N;
			N.Type = EType::Object;
			for (auto& Member : Members)
			{
				N.Keys.push_back(std::move(Member.first));
				N.Items.push_back(std::move(Member.second));
			}
			return N;
		}

		bool IsString() const { return Type == EType::String; }
		bool IsNumber() const { return Type == EType::Number; }
		bool IsArray() const { return Type == EType::Array; }
		bool IsObject() const { return Type == EType::Object; }
	};

	enum class EProfileProblem
	{
		UnknownField, // a name this plugin does not know: a field, a parameter, a rule, a standard
		InvalidValue, // a known field with a value that does not fit
	};

	struct FProfileProblem
	{
		EProfileProblem Kind = EProfileProblem::InvalidValue;
		std::string Path; // where in the file: "entries[2].params.maxSize"; empty = the whole file
		std::string MessageEn;
		std::string MessageZh;
	};

	struct FProfileRead
	{
		FProfile Profile;
		std::vector<FProfileProblem> Problems;
	};

	namespace ProfileReaderDetail
	{
		inline std::string Describe(const FJsonNode& Node)
		{
			switch (Node.Type)
			{
			case FJsonNode::EType::String: return "\"" + Node.Text + "\"";
			case FJsonNode::EType::Bool: return Node.bValue ? "true" : "false";
			case FJsonNode::EType::Number:
			{
				char Buffer[40];
				std::snprintf(Buffer, sizeof(Buffer), "%.15g", Node.Num);
				return Buffer;
			}
			case FJsonNode::EType::Array: return "a list";
			case FJsonNode::EType::Object: return "an object";
			default: return "null";
			}
		}

		inline std::string DescribeZh(const FJsonNode& Node)
		{
			switch (Node.Type)
			{
			case FJsonNode::EType::Array: return "一个列表";
			case FJsonNode::EType::Object: return "一个对象";
			default: return Describe(Node);
			}
		}

		/** A whole number the way it is written in the profile: "4096". False for 12.5 and anything not finite. */
		inline bool WholeNumber(const FJsonNode& Node, long long& Out)
		{
			if (!Node.IsNumber() || !std::isfinite(Node.Num) || std::fabs(Node.Num) > 1e15 || Node.Num != std::floor(Node.Num))
			{
				return false;
			}
			Out = static_cast<long long>(Node.Num);
			return true;
		}

		inline std::string Subscript(const std::string& Path, std::size_t Position)
		{
			return Path + "[" + std::to_string(Position) + "]";
		}

		inline std::string Member(const std::string& Path, const std::string& Key)
		{
			return Path.empty() ? Key : Path + "." + Key;
		}

		inline std::string Join(const std::vector<std::string>& Words)
		{
			std::string Out;
			for (const std::string& Word : Words)
			{
				Out += (Out.empty() ? "" : ", ") + Word;
			}
			return Out;
		}

		class FReader
		{
		public:
			std::vector<FProfileProblem> Problems;

			void Unknown(const std::string& Path, const std::string& En, const std::string& Zh)
			{
				Problems.push_back({ EProfileProblem::UnknownField, Path, En, Zh });
			}

			void Invalid(const std::string& Path, const std::string& En, const std::string& Zh)
			{
				Problems.push_back({ EProfileProblem::InvalidValue, Path, En, Zh });
			}

			/** A value that is not what the field takes. Expected: what the field takes, in both languages. */
			void Wrong(const std::string& Path, const FJsonNode& Value, const std::string& ExpectedEn, const std::string& ExpectedZh)
			{
				Invalid(Path, "Got " + Describe(Value) + ", expected " + ExpectedEn + ".", "现在是 " + DescribeZh(Value) + "，应为" + ExpectedZh + "。");
			}

			void ReadRoot(const FJsonNode& Root, FProfile& Profile)
			{
				Profile.ExcludedFolders = DefaultProfile().ExcludedFolders;
				bool bHasVersion = false;
				for (std::size_t Index = 0; Index < Root.Keys.size(); ++Index)
				{
					const std::string& Key = Root.Keys[Index];
					const FJsonNode& Value = Root.Items[Index];
					if (Key == "version")
					{
						bHasVersion = true;
						ReadVersion(Value, Profile);
					}
					else if (Key == "entries")
					{
						ReadEntries(Value, Profile);
					}
					else if (Key == "excludedFolders")
					{
						ReadFolders(Value, Key, Profile.ExcludedFolders);
					}
					else if (Key == "ignoredAssets")
					{
						ReadAssets(Value, Key, Profile.IgnoredAssets);
					}
					else if (Key == "ignoredIssues")
					{
						ReadIssues(Value, Key, Profile.IgnoredIssues);
					}
					else
					{
						Unknown(Key, "This plugin does not know the field \"" + Key + "\". Known fields: version, entries, excludedFolders, ignoredAssets, ignoredIssues.",
							"插件不认识字段 \"" + Key + "\"。可用字段：version、entries、excludedFolders、ignoredAssets、ignoredIssues。");
					}
				}
				if (!bHasVersion)
				{
					Invalid("version", "The file has no \"version\"; write \"version\": 1.", "文件里没有 \"version\"，请写 \"version\": 1。");
				}
			}

		private:
			void ReadVersion(const FJsonNode& Value, FProfile& Profile)
			{
				long long Version = 0;
				if (!WholeNumber(Value, Version) || Version < 1)
				{
					Wrong("version", Value, "the number 1", "数字 1");
				}
				else if (Version > 1)
				{
					Profile.Version = static_cast<int>(Version);
					Invalid("version", "Version " + std::to_string(Version) + " is newer than this plugin understands (1). What it recognizes is applied.",
						"版本 " + std::to_string(Version) + " 比这个插件认得的新（1）。认得的部分照常生效。");
				}
			}

			void ReadEntries(const FJsonNode& Value, FProfile& Profile)
			{
				if (!Value.IsArray())
				{
					Wrong("entries", Value, "a list of entries", "条目列表");
					return;
				}
				for (std::size_t Index = 0; Index < Value.Items.size(); ++Index)
				{
					FEntry Entry;
					Entry.FileIndex = static_cast<int>(Index);
					if (ReadEntry(Value.Items[Index], Subscript("entries", Index), Entry))
					{
						Profile.Entries.push_back(std::move(Entry));
					}
				}
			}

			/** False: the entry is dropped. */
			bool ReadEntry(const FJsonNode& Node, const std::string& Path, FEntry& Entry)
			{
				if (!Node.IsObject())
				{
					Wrong(Path, Node, "an entry object", "条目对象");
					return false;
				}
				const FStandard* Standard = nullptr;
				for (std::size_t Index = 0; Index < Node.Keys.size(); ++Index)
				{
					if (Node.Keys[Index] != "standard")
					{
						continue;
					}
					const FJsonNode& Value = Node.Items[Index];
					if (!Value.IsString())
					{
						Wrong(Member(Path, "standard"), Value, "a standard id", "规范 id");
						return false;
					}
					Standard = FindStandard(Value.Text);
					if (!Standard)
					{
						std::vector<std::string> Ids;
						for (const FStandard& Known : GetStandards())
						{
							Ids.push_back(Known.Id);
						}
						Unknown(Member(Path, "standard"), "There is no standard \"" + Value.Text + "\". Standards: " + Join(Ids) + ". The entry is not used.",
							"没有叫 \"" + Value.Text + "\" 的规范。可用规范：" + Join(Ids) + "。这个条目没有生效。");
						return false;
					}
				}
				if (!Standard)
				{
					Invalid(Member(Path, "standard"), "The entry has no \"standard\". The entry is not used.", "条目里没有 \"standard\"。这个条目没有生效。");
					return false;
				}
				Entry.Standard = Standard->Id;

				bool bScopeOk = true;
				for (std::size_t Index = 0; Index < Node.Keys.size(); ++Index)
				{
					const std::string& Key = Node.Keys[Index];
					const FJsonNode& Value = Node.Items[Index];
					const std::string FieldPath = Member(Path, Key);
					if (Key == "standard")
					{
						continue;
					}
					if (Key == "folders")
					{
						bScopeOk = ReadFolders(Value, FieldPath, Entry.Folders) && bScopeOk;
					}
					else if (Key == "types")
					{
						bScopeOk = ReadTypes(Value, FieldPath, Entry.AssetClasses) && bScopeOk;
					}
					else if (Key == "enabled")
					{
						if (Value.Type == FJsonNode::EType::Bool)
						{
							Entry.bEnabled = Value.bValue;
						}
						else
						{
							Wrong(FieldPath, Value, "true or false", "true 或 false");
						}
					}
					else if (Key == "params")
					{
						ReadParams(Value, FieldPath, *Standard, Entry);
					}
					else if (Key == "rules")
					{
						ReadRules(Value, FieldPath, *Standard, Entry);
					}
					else
					{
						Unknown(FieldPath, "An entry does not have the field \"" + Key + "\". Fields: standard, folders, types, enabled, params, rules.",
							"条目没有字段 \"" + Key + "\"。可用字段：standard、folders、types、enabled、params、rules。");
					}
				}
				if (!bScopeOk)
				{
					// Read with a wider scope than written, "off for /Game/ThirdParty" would turn the check off everywhere.
					Invalid(Path, "The entry's folders or types are wrong, so the entry is not used.", "条目的文件夹或类型写得不对，这个条目没有生效。");
					return false;
				}
				return true;
			}

			/** Content paths: "/Game/UI". Every wrong item is reported, the list is read as far as it goes. */
			bool ReadFolders(const FJsonNode& Value, const std::string& Path, std::vector<std::string>& Out)
			{
				if (!Value.IsArray())
				{
					Wrong(Path, Value, "a list of folders such as \"/Game/UI\"", "文件夹列表，如 \"/Game/UI\"");
					return false;
				}
				bool bOk = true;
				std::vector<std::string> Folders;
				for (std::size_t Index = 0; Index < Value.Items.size(); ++Index)
				{
					const FJsonNode& Item = Value.Items[Index];
					if (Item.IsString() && !Item.Text.empty() && Item.Text[0] == '/')
					{
						Folders.push_back(Item.Text);
					}
					else
					{
						bOk = false;
						Wrong(Subscript(Path, Index), Item, "a content folder starting with \"/\", such as \"/Game/UI\"", "以 \"/\" 开头的内容文件夹，如 \"/Game/UI\"");
					}
				}
				Out = std::move(Folders);
				return bOk;
			}

			bool ReadTypes(const FJsonNode& Value, const std::string& Path, std::vector<std::string>& Out)
			{
				if (!Value.IsArray())
				{
					Wrong(Path, Value, "a list of asset classes such as \"/Script/Engine.Texture2D\"", "资产类列表，如 \"/Script/Engine.Texture2D\"");
					return false;
				}
				bool bOk = true;
				for (std::size_t Index = 0; Index < Value.Items.size(); ++Index)
				{
					const FJsonNode& Item = Value.Items[Index];
					if (Item.IsString() && !Item.Text.empty())
					{
						Out.push_back(Item.Text);
					}
					else
					{
						bOk = false;
						Wrong(Subscript(Path, Index), Item, "an asset class such as \"/Script/Engine.Texture2D\"", "资产类，如 \"/Script/Engine.Texture2D\"");
					}
				}
				return bOk;
			}

			void ReadAssets(const FJsonNode& Value, const std::string& Path, std::vector<std::string>& Out)
			{
				if (!Value.IsArray())
				{
					Wrong(Path, Value, "a list of asset paths", "资产路径列表");
					return;
				}
				for (std::size_t Index = 0; Index < Value.Items.size(); ++Index)
				{
					const FJsonNode& Item = Value.Items[Index];
					if (Item.IsString() && !Item.Text.empty())
					{
						Out.push_back(Item.Text);
					}
					else
					{
						Wrong(Subscript(Path, Index), Item, "an asset path such as \"/Game/Env/Rock\"", "资产路径，如 \"/Game/Env/Rock\"");
					}
				}
			}

			void ReadIssues(const FJsonNode& Value, const std::string& Path, std::vector<std::string>& Out)
			{
				if (!Value.IsArray())
				{
					Wrong(Path, Value, "a list of \"RuleId|path\" texts", "\"规则id|路径\" 文本的列表");
					return;
				}
				for (std::size_t Index = 0; Index < Value.Items.size(); ++Index)
				{
					const FJsonNode& Item = Value.Items[Index];
					const std::size_t Bar = Item.Text.find('|');
					if (!Item.IsString() || Bar == std::string::npos || Bar == 0 || Bar + 1 >= Item.Text.size())
					{
						Wrong(Subscript(Path, Index), Item, "a \"RuleId|path\" text such as \"Naming.Affix|/Game/Env/rock\"", "\"规则id|路径\" 文本，如 \"Naming.Affix|/Game/Env/rock\"");
						continue;
					}
					Out.push_back(Item.Text);
					const std::string RuleId = Item.Text.substr(0, Bar);
					if (!IsRuleId(RuleId))
					{
						Unknown(Subscript(Path, Index), "There is no rule \"" + RuleId + "\", so this ignored issue never matches.", "没有叫 \"" + RuleId + "\" 的规则，这条忽略不会匹配到任何问题。");
					}
				}
			}

			static bool IsRuleId(const std::string& RuleId)
			{
				for (const FRule* Rule : RulesInListOrder())
				{
					if (RuleId == Rule->Id)
					{
						return true;
					}
				}
				return false;
			}

			void ReadParams(const FJsonNode& Value, const std::string& Path, const FStandard& Standard, FEntry& Entry)
			{
				if (!Value.IsObject())
				{
					Wrong(Path, Value, "an object of parameters", "参数对象");
					return;
				}
				for (std::size_t Index = 0; Index < Value.Keys.size(); ++Index)
				{
					const std::string& Key = Value.Keys[Index];
					const std::string ParamPath = Member(Path, Key);
					const FParam* Param = nullptr;
					std::vector<std::string> Ids;
					for (const FParam& Candidate : Standard.Params)
					{
						Ids.push_back(Candidate.Id);
						if (Key == Candidate.Id)
						{
							Param = &Candidate;
						}
					}
					if (!Param)
					{
						Unknown(ParamPath, "The " + std::string(Standard.Id) + " standard has no parameter \"" + Key + "\"."
							+ (Ids.empty() ? " It has no parameters." : " Parameters: " + Join(Ids) + "."),
							std::string(Standard.Id) + " 规范没有参数 \"" + Key + "\"。" + (Ids.empty() ? "它没有参数。" : "可用参数：" + Join(Ids) + "。"));
						continue;
					}
					ReadParam(Value.Items[Index], ParamPath, *Param, Entry);
				}
			}

			static const FParamOption* FindOption(const FParam& Param, const std::string& Value)
			{
				for (const FParamOption& Option : Param.Options)
				{
					if (Value == Option.Value)
					{
						return &Option;
					}
				}
				return nullptr;
			}

			std::string OptionValues(const FParam& Param) const
			{
				std::vector<std::string> Values;
				for (const FParamOption& Option : Param.Options)
				{
					Values.push_back(std::string("\"") + Option.Value + "\"");
				}
				return Join(Values);
			}

			void ReadParam(const FJsonNode& Value, const std::string& Path, const FParam& Param, FEntry& Entry)
			{
				const std::string Id = Param.Id;
				switch (Param.Kind)
				{
				case EParamKind::Choice:
					if (Value.IsString() && FindOption(Param, Value.Text))
					{
						SetParam(Entry, Id, Value.Text);
					}
					else if (Value.IsObject() && Param.bAllowCustom)
					{
						std::vector<FNameRow> Rows;
						if (ReadNameTable(Value, Path, Rows))
						{
							SetNameTable(Entry, std::move(Rows));
						}
					}
					else
					{
						Wrong(Path, Value, "one of " + OptionValues(Param) + (Param.bAllowCustom ? ", or an object of prefixes" : ""),
							OptionValues(Param) + " 之一" + (Param.bAllowCustom ? "，或前缀对象" : ""));
					}
					break;
				case EParamKind::Number:
				{
					long long Number = 0;
					if (Value.IsString() && FindOption(Param, Value.Text))
					{
						SetParam(Entry, Id, Value.Text);
					}
					else if (Value.IsNumber() && WholeNumber(Value, Number) && Number >= 1)
					{
						SetParam(Entry, Id, std::to_string(Number));
					}
					else
					{
						Wrong(Path, Value, "a whole number of 1 or more (usual: " + OptionValues(Param) + ")", "不小于 1 的整数（常用：" + OptionValues(Param) + "）");
					}
					break;
				}
				case EParamKind::Text:
					if (Value.IsString() && !Value.Text.empty())
					{
						SetParam(Entry, Id, Value.Text);
					}
					else
					{
						Wrong(Path, Value, "a text that is not empty", "非空文本");
					}
					break;
				case EParamKind::List:
					if (Value.IsString() && FindOption(Param, Value.Text))
					{
						SetParam(Entry, Id, Value.Text);
					}
					else if (Value.IsArray())
					{
						std::vector<std::string> Items;
						bool bOk = true;
						for (std::size_t Index = 0; Index < Value.Items.size(); ++Index)
						{
							const FJsonNode& Item = Value.Items[Index];
							long long Number = 0;
							if (Item.IsString() && !Item.Text.empty())
							{
								Items.push_back(Item.Text);
							}
							else if (WholeNumber(Item, Number))
							{
								Items.push_back(std::to_string(Number));
							}
							else
							{
								bOk = false;
								Wrong(Subscript(Path, Index), Item, "a text or a whole number", "文本或整数");
							}
						}
						if (bOk)
						{
							SetList(Entry, Id, Items);
						}
					}
					else
					{
						Wrong(Path, Value, "one of " + OptionValues(Param) + ", or a list", OptionValues(Param) + " 之一，或一个列表");
					}
					break;
				}
			}

			/** A custom naming table: class path -> prefix, or { prefix, suffix, parent }, or a list of those. */
			bool ReadNameTable(const FJsonNode& Value, const std::string& Path, std::vector<FNameRow>& Rows)
			{
				bool bOk = true;
				for (std::size_t Index = 0; Index < Value.Keys.size(); ++Index)
				{
					const std::string& Class = Value.Keys[Index];
					const std::string ClassPath = Member(Path, Class);
					const FJsonNode& Row = Value.Items[Index];
					if (Class.empty() || Class[0] != '/' || Class.find('.') == std::string::npos)
					{
						bOk = false;
						Invalid(ClassPath, "\"" + Class + "\" is not a class path. Write the full path such as \"/Script/Engine.StaticMesh\".",
							"\"" + Class + "\" 不是类路径，请写完整路径，如 \"/Script/Engine.StaticMesh\"。");
						continue;
					}
					if (Row.IsArray())
					{
						for (std::size_t Item = 0; Item < Row.Items.size(); ++Item)
						{
							bOk = ReadNameRow(Row.Items[Item], Subscript(ClassPath, Item), Class, Rows) && bOk;
						}
					}
					else
					{
						bOk = ReadNameRow(Row, ClassPath, Class, Rows) && bOk;
					}
				}
				return bOk;
			}

			bool ReadNameRow(const FJsonNode& Node, const std::string& Path, const std::string& Class, std::vector<FNameRow>& Rows)
			{
				FNameRow Row;
				Row.AssetClass = Class;
				if (Node.IsString())
				{
					Row.Prefix = Node.Text;
				}
				else if (Node.IsObject())
				{
					for (std::size_t Index = 0; Index < Node.Keys.size(); ++Index)
					{
						const std::string& Key = Node.Keys[Index];
						const FJsonNode& Field = Node.Items[Index];
						std::string* Target = Key == "prefix" ? &Row.Prefix : Key == "suffix" ? &Row.Suffix : Key == "parent" ? &Row.ParentClass : nullptr;
						if (!Target)
						{
							Unknown(Member(Path, Key), "A naming row does not have the field \"" + Key + "\". Fields: prefix, suffix, parent.",
								"命名表的一行没有字段 \"" + Key + "\"。可用字段：prefix、suffix、parent。");
						}
						else if (Field.IsString())
						{
							*Target = Field.Text;
						}
						else
						{
							Wrong(Member(Path, Key), Field, "a text", "文本");
							return false;
						}
					}
				}
				else
				{
					Wrong(Path, Node, "a prefix text, or { \"prefix\": ..., \"suffix\": ..., \"parent\": ... }", "前缀文本，或 { \"prefix\": ..., \"suffix\": ..., \"parent\": ... }");
					return false;
				}
				if (Row.Prefix.empty() && Row.Suffix.empty())
				{
					Invalid(Path, "A naming row needs a prefix or a suffix.", "命名表的一行至少要有前缀或后缀。");
					return false;
				}
				Rows.push_back(std::move(Row));
				return true;
			}

			void ReadRules(const FJsonNode& Value, const std::string& Path, const FStandard& Standard, FEntry& Entry)
			{
				if (!Value.IsObject())
				{
					Wrong(Path, Value, "an object of rule levels", "规则级别对象");
					return;
				}
				for (std::size_t Index = 0; Index < Value.Keys.size(); ++Index)
				{
					const std::string& RuleId = Value.Keys[Index];
					const FJsonNode& Level = Value.Items[Index];
					const std::string RulePath = Member(Path, RuleId);
					bool bKnown = false;
					std::vector<std::string> Ids;
					for (const FRule& Rule : Standard.Rules)
					{
						Ids.push_back(Rule.Id);
						bKnown = bKnown || RuleId == Rule.Id;
					}
					if (!bKnown)
					{
						Unknown(RulePath, "The " + std::string(Standard.Id) + " standard has no rule \"" + RuleId + "\". Rules: " + Join(Ids) + ".",
							std::string(Standard.Id) + " 规范没有规则 \"" + RuleId + "\"。可用规则：" + Join(Ids) + "。");
						continue;
					}
					const std::string Name = Level.IsString() ? ProfileDetail::Lower(Level.Text) : "";
					if (Name == "off")
					{
						SetRule(Entry, RuleId, ERuleLevel::Off);
					}
					else if (Name == "error")
					{
						SetRule(Entry, RuleId, ERuleLevel::Error);
					}
					else if (Name == "warning")
					{
						SetRule(Entry, RuleId, ERuleLevel::Warning);
					}
					else if (Name == "info")
					{
						SetRule(Entry, RuleId, ERuleLevel::Info);
					}
					else
					{
						Wrong(RulePath, Level, "\"off\", \"error\", \"warning\" or \"info\"", "\"off\"、\"error\"、\"warning\" 或 \"info\"");
					}
				}
			}
		};
	}

	/** Turns the parsed JSON of a profile file into a profile and the problems found in it. */
	inline FProfileRead ReadProfile(const FJsonNode& Root)
	{
		FProfileRead Read;
		ProfileReaderDetail::FReader Reader;
		if (!Root.IsObject())
		{
			Reader.Wrong("", Root, "an object with \"version\" and \"entries\"", "带 \"version\" 和 \"entries\" 的对象");
			Read.Profile = DefaultProfile();
		}
		else
		{
			Reader.ReadRoot(Root, Read.Profile);
		}
		Read.Problems = std::move(Reader.Problems);
		return Read;
	}
}
