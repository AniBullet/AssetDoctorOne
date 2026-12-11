// Copyright Bullet.S. MIT License.
//
// The standards catalog and the other JSON the automation entry points print, built from the standard
// descriptions (Standards.h) and nothing else: what the catalog says can be written into a profile is read by
// ReadProfile, and the host tests check that every value in it does read back.
//
//   BuildCatalog()        every standard: rules (default levels, texts), parameters (options, default, custom value),
//                         the default entry in profile-file shape, and a short description of the file itself
//   EntryToNode(entry)    one profile entry in file shape (also what the catalog's default entries are)
//   ProfileCheckToNode()  the result of checking a profile file: valid or not, and every problem
//   ToJsonText(node)      JSON text of any of them, so the engine side needs no JSON writer of its own
//
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.

#pragma once

#include "ProfileReader.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	// ---- JSON text ----

	namespace CatalogDetail
	{
		inline void AppendEscaped(std::string& Out, const std::string& Text)
		{
			Out += '"';
			for (const char Char : Text)
			{
				switch (Char)
				{
				case '"': Out += "\\\""; break;
				case '\\': Out += "\\\\"; break;
				case '\n': Out += "\\n"; break;
				case '\r': Out += "\\r"; break;
				case '\t': Out += "\\t"; break;
				case '\b': Out += "\\b"; break;
				case '\f': Out += "\\f"; break;
				default:
					if (static_cast<unsigned char>(Char) < 0x20)
					{
						char Buffer[8];
						std::snprintf(Buffer, sizeof(Buffer), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(Char)));
						Out += Buffer;
					}
					else
					{
						Out += Char; // UTF-8 bytes go through as they are
					}
				}
			}
			Out += '"';
		}

		inline bool IsScalar(const FJsonNode& Node)
		{
			return !Node.IsArray() && !Node.IsObject();
		}

		inline void Append(std::string& Out, const FJsonNode& Node, int Depth)
		{
			const std::string Indent(std::size_t(Depth) * 2, ' ');
			const std::string Inner(std::size_t(Depth + 1) * 2, ' ');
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
				char Buffer[40];
				if (Node.Num == std::floor(Node.Num) && std::fabs(Node.Num) < 1e15)
				{
					std::snprintf(Buffer, sizeof(Buffer), "%lld", static_cast<long long>(Node.Num));
				}
				else
				{
					std::snprintf(Buffer, sizeof(Buffer), "%.15g", Node.Num);
				}
				Out += Buffer;
				break;
			}
			case FJsonNode::EType::String:
				AppendEscaped(Out, Node.Text);
				break;
			case FJsonNode::EType::Array:
			{
				if (Node.Items.empty())
				{
					Out += "[]";
					break;
				}
				bool bFlat = true;
				for (const FJsonNode& Item : Node.Items)
				{
					bFlat = bFlat && IsScalar(Item);
				}
				if (bFlat)
				{
					Out += '[';
					for (std::size_t Index = 0; Index < Node.Items.size(); ++Index)
					{
						Out += Index ? ", " : "";
						Append(Out, Node.Items[Index], Depth + 1);
					}
					Out += ']';
					break;
				}
				Out += "[\n";
				for (std::size_t Index = 0; Index < Node.Items.size(); ++Index)
				{
					Out += Inner;
					Append(Out, Node.Items[Index], Depth + 1);
					Out += Index + 1 < Node.Items.size() ? ",\n" : "\n";
				}
				Out += Indent + "]";
				break;
			}
			case FJsonNode::EType::Object:
			{
				if (Node.Items.empty())
				{
					Out += "{}";
					break;
				}
				Out += "{\n";
				for (std::size_t Index = 0; Index < Node.Items.size(); ++Index)
				{
					Out += Inner;
					AppendEscaped(Out, Node.Keys[Index]);
					Out += ": ";
					Append(Out, Node.Items[Index], Depth + 1);
					Out += Index + 1 < Node.Items.size() ? ",\n" : "\n";
				}
				Out += Indent + "}";
				break;
			}
			}
		}

		using FMembers = std::vector<std::pair<std::string, FJsonNode>>;

		inline FJsonNode Str(const std::string& Text) { return FJsonNode::String(Text); }

		inline FJsonNode Label(const std::string& En, const std::string& Zh)
		{
			return FJsonNode::Object({ { "en", Str(En) }, { "zh", Str(Zh) } });
		}

		inline FJsonNode Label(const FLabel& Text) { return Label(Text.En, Text.Zh); }

		inline bool IsWhole(const std::string& Text)
		{
			if (Text.empty() || Text.size() > 15)
			{
				return false;
			}
			for (const char Char : Text)
			{
				if (Char < '0' || Char > '9')
				{
					return false;
				}
			}
			return true;
		}

		inline FJsonNode WholeNumber(const std::string& Text)
		{
			return FJsonNode::Number(double(std::stoll(Text)));
		}

		/** A list parameter whose ready-made lists are all whole numbers (sample rates) takes numbers; the others take texts. */
		inline bool ListHoldsNumbers(const FParam& Param)
		{
			bool bAny = false;
			for (const FParamOption& Option : Param.Options)
			{
				for (const std::string& Item : Option.Items)
				{
					if (!IsWhole(Item))
					{
						return false;
					}
					bAny = true;
				}
			}
			return bAny;
		}

		inline FJsonNode ListItem(const FParam& Param, const std::string& Item)
		{
			return ListHoldsNumbers(Param) && IsWhole(Item) ? WholeNumber(Item) : Str(Item);
		}

		/** An option value as the file takes it: a number for a number parameter, a text otherwise. */
		inline FJsonNode ValueNode(const FParam& Param, const std::string& Value)
		{
			return Param.Kind == EParamKind::Number && IsWhole(Value) ? WholeNumber(Value) : Str(Value);
		}

		inline const FParam* FindParam(const std::string& StandardId, const std::string& ParamId)
		{
			if (const FStandard* Standard = FindStandard(StandardId))
			{
				for (const FParam& Param : Standard->Params)
				{
					if (ParamId == Param.Id)
					{
						return &Param;
					}
				}
			}
			return nullptr;
		}

		inline const char* LevelText(ERuleLevel Level)
		{
			switch (Level)
			{
			case ERuleLevel::Off: return "off";
			case ERuleLevel::Error: return "error";
			case ERuleLevel::Warning: return "warning";
			default: return "info";
			}
		}

		inline const char* SeverityText(ESeverity Severity)
		{
			return Severity == ESeverity::Error ? "error" : Severity == ESeverity::Warning ? "warning" : "info";
		}

		inline FJsonNode StringList(const std::vector<std::string>& Items)
		{
			std::vector<FJsonNode> Nodes;
			for (const std::string& Item : Items)
			{
				Nodes.push_back(Str(Item));
			}
			return FJsonNode::Array(std::move(Nodes));
		}

		/** The naming table as the file writes it: class path -> prefix, or { prefix, suffix, parent }, or a list of those for a class with several rows. */
		inline FJsonNode NameTableNode(const std::vector<FNameRow>& Rows)
		{
			std::vector<std::string> Classes;
			for (const FNameRow& Row : Rows)
			{
				if (std::find(Classes.begin(), Classes.end(), Row.AssetClass) == Classes.end())
				{
					Classes.push_back(Row.AssetClass);
				}
			}
			FMembers Members;
			for (const std::string& Class : Classes)
			{
				std::vector<FJsonNode> Items;
				for (const FNameRow& Row : Rows)
				{
					if (Row.AssetClass != Class)
					{
						continue;
					}
					if (Row.Suffix.empty() && Row.ParentClass.empty())
					{
						Items.push_back(Str(Row.Prefix));
						continue;
					}
					FMembers Fields;
					if (!Row.Prefix.empty()) { Fields.emplace_back("prefix", Str(Row.Prefix)); }
					if (!Row.Suffix.empty()) { Fields.emplace_back("suffix", Str(Row.Suffix)); }
					if (!Row.ParentClass.empty()) { Fields.emplace_back("parent", Str(Row.ParentClass)); }
					Items.push_back(FJsonNode::Object(std::move(Fields)));
				}
				Members.emplace_back(Class, Items.size() == 1 ? std::move(Items[0]) : FJsonNode::Array(std::move(Items)));
			}
			return FJsonNode::Object(std::move(Members));
		}
	}

	/** JSON text of a node, two-space indent; a list of plain values stays on one line. No trailing newline. */
	inline std::string ToJsonText(const FJsonNode& Node)
	{
		std::string Out;
		CatalogDetail::Append(Out, Node, 0);
		return Out;
	}

	// ---- One entry ----

	/** An entry in file shape. Only what differs from "nothing said" is written: no enabled when on, no selector when empty, no rule at its default level. */
	inline FJsonNode EntryToNode(const FEntry& Entry)
	{
		using namespace CatalogDetail;
		FMembers Members;
		Members.emplace_back("standard", Str(Entry.Standard));
		if (!Entry.Folders.empty()) { Members.emplace_back("folders", StringList(Entry.Folders)); }
		if (!Entry.AssetClasses.empty()) { Members.emplace_back("types", StringList(Entry.AssetClasses)); }
		if (!Entry.bEnabled) { Members.emplace_back("enabled", FJsonNode::Bool(false)); }

		FMembers Params;
		for (const auto& Pair : Entry.Params)
		{
			const FParam* Param = FindParam(Entry.Standard, Pair.first);
			const std::vector<std::string>* Custom = nullptr;
			for (const auto& List : Entry.Lists)
			{
				if (List.first == Pair.first) { Custom = &List.second; }
			}
			if (Pair.second == "custom" && Custom && Param)
			{
				std::vector<FJsonNode> Items;
				for (const std::string& Item : *Custom)
				{
					Items.push_back(ListItem(*Param, Item));
				}
				Params.emplace_back(Pair.first, FJsonNode::Array(std::move(Items)));
			}
			else if (Pair.second == "custom" && Pair.first == "scheme" && !Entry.NameTable.empty())
			{
				Params.emplace_back(Pair.first, NameTableNode(Entry.NameTable));
			}
			else
			{
				Params.emplace_back(Pair.first, Param ? ValueNode(*Param, Pair.second) : Str(Pair.second));
			}
		}
		if (!Params.empty()) { Members.emplace_back("params", FJsonNode::Object(std::move(Params))); }

		FMembers Rules;
		for (const auto& Pair : Entry.Rules)
		{
			const FStandard* Standard = FindStandard(StandardIdOfRule(Pair.first));
			bool bIsDefault = false;
			for (const FRule& Rule : Standard ? Standard->Rules : std::vector<FRule>())
			{
				bIsDefault = bIsDefault || (Pair.first == Rule.Id && DefaultLevel(Rule) == Pair.second);
			}
			if (!bIsDefault)
			{
				Rules.emplace_back(Pair.first, Str(LevelText(Pair.second)));
			}
		}
		if (!Rules.empty()) { Members.emplace_back("rules", FJsonNode::Object(std::move(Rules))); }
		return FJsonNode::Object(std::move(Members));
	}

	// ---- The catalog ----

	inline FJsonNode BuildCatalog()
	{
		using namespace CatalogDetail;

		const auto Field = [](const char* Name, bool bRequired, const char* En, const char* Zh)
		{
			return FJsonNode::Object({ { "name", Str(Name) }, { "required", FJsonNode::Bool(bRequired) }, { "description", Label(En, Zh) } });
		};
		FJsonNode FileInfo = FJsonNode::Object({
			{ "file", Str("Config/AssetDoctorOne/Profile.json") },
			{ "version", FJsonNode::Number(1) },
			{ "ruleLevels", StringList({ "off", "error", "warning", "info" }) },
			{ "precedence", Label(
				"For each asset and each standard the most specific entry that covers it applies, as a whole (parameters are not merged): a deeper folder selector beats a shallower one, "
				"no folder selector is the least specific; at the same folder depth an entry that names asset types beats one that does not; if still equal, the later entry wins. "
				"A standard that no entry covers uses its default entry (defaultEntry below).",
				"对每个资产、每套规范，挑管到它的最具体的一条条目，整条说了算（参数不合并）：文件夹限定越深越具体，没限定文件夹最不具体；文件夹一样深时限定了资产类型的更具体；仍相同则排在后面的优先。"
				"没有条目管到的规范用它的默认条目（见下面的 defaultEntry）。") },
			{ "fileFields", FJsonNode::Array({
				Field("version", false, "The file format version, 1.", "文件格式版本，目前是 1。"),
				Field("entries", false, "The entries. Absent = none: every standard runs its default entry.", "条目列表。不写 = 没有条目，每套规范用默认条目。"),
				Field("excludedFolders", false, "Content folders nothing is checked in. Absent = /Game/Developers and /Game/L10N; [] = exclude nothing.", "整个不查的内容文件夹。不写 = /Game/Developers 和 /Game/L10N；写 [] = 什么都不排除。"),
				Field("ignoredAssets", false, "Asset paths nothing is checked on, e.g. \"/Game/Env/Rock\".", "什么都不查的资产路径，如 \"/Game/Env/Rock\"。"),
				Field("ignoredIssues", false, "Single findings to ignore, \"RuleId|path\", e.g. \"Naming.Affix|/Game/Env/rock\".", "忽略的单条问题，\"规则 id|路径\"，如 \"Naming.Affix|/Game/Env/rock\"。"),
			}) },
			{ "entryFields", FJsonNode::Array({
				Field("standard", true, "The id of the standard, from the list below.", "规范 id，取自下面的列表。"),
				Field("folders", false, "Content folders the entry covers, subfolders included, e.g. [\"/Game/UI\"]. Absent or [] = everywhere.", "条目管哪些内容文件夹（含子文件夹），如 [\"/Game/UI\"]。不写或 [] = 全部。"),
				Field("types", false, "Asset classes the entry covers, full class paths such as \"/Script/Engine.Texture2D\"; subclasses match. Absent or [] = every type.", "条目管哪些资产类型，写完整类路径如 \"/Script/Engine.Texture2D\"，子类也算。不写或 [] = 全部类型。"),
				Field("enabled", false, "false switches the whole standard off where the entry applies. Default true.", "写 false 就在条目管到的范围里整套关掉。默认 true。"),
				Field("params", false, "Parameter id -> one of the parameter's option values, or a custom value (see each parameter's custom). Absent = the parameter's default.", "参数 id → 该参数的选项值，或自定义值（见各参数的 custom）。不写 = 参数默认值。"),
				Field("rules", false, "Rule id -> \"off\", \"error\", \"warning\" or \"info\". Absent = the rule's default level.", "规则 id → \"off\"、\"error\"、\"warning\" 或 \"info\"。不写 = 规则的默认级别。"),
			}) },
		});

		std::vector<FJsonNode> Standards;
		for (const FStandard& Standard : GetStandards())
		{
			std::vector<FJsonNode> Rules;
			bool bAllDeep = !Standard.Rules.empty();
			for (const FRule& Rule : Standard.Rules)
			{
				bAllDeep = bAllDeep && Rule.bDeep;
				FMembers Members = {
					{ "id", Str(Rule.Id) },
					{ "severity", Str(SeverityText(Rule.Severity)) },
					{ "defaultLevel", Str(LevelText(DefaultLevel(Rule))) },
					{ "defaultOn", FJsonNode::Bool(Rule.bDefaultOn) },
					{ "autoFix", FJsonNode::Bool(Rule.bAutoFix) },
					{ "deep", FJsonNode::Bool(Rule.bDeep) },
					{ "title", Label(Rule.Title) },
					{ "why", Label(Rule.Why) },
				};
				if (*Rule.HowToFix.En || *Rule.HowToFix.Zh)
				{
					Members.emplace_back("howToFix", Label(Rule.HowToFix));
				}
				Rules.push_back(FJsonNode::Object(std::move(Members)));
			}

			std::vector<FJsonNode> Params;
			for (const FParam& Param : Standard.Params)
			{
				const char* Kind = Param.Kind == EParamKind::Choice ? "choice" : Param.Kind == EParamKind::Number ? "number" : Param.Kind == EParamKind::Text ? "text" : "list";
				std::vector<FJsonNode> Options;
				for (const FParamOption& Option : Param.Options)
				{
					FMembers Members = { { "value", ValueNode(Param, Option.Value) }, { "title", Label(Option.Title) } };
					if (Param.Kind == EParamKind::List)
					{
						std::vector<FJsonNode> Items;
						for (const std::string& Item : Option.Items)
						{
							Items.push_back(ListItem(Param, Item));
						}
						Members.emplace_back("items", FJsonNode::Array(std::move(Items)));
					}
					Options.push_back(FJsonNode::Object(std::move(Members)));
				}
				FMembers Members = {
					{ "id", Str(Param.Id) },
					{ "title", Label(Param.Title) },
					{ "kind", Str(Kind) },
					{ "default", ValueNode(Param, Param.Default) },
					{ "options", FJsonNode::Array(std::move(Options)) },
					{ "allowCustom", FJsonNode::Bool(Param.bAllowCustom) },
				};
				if (Param.bAllowCustom)
				{
					switch (Param.Kind)
					{
					case EParamKind::Number:
						Members.emplace_back("custom", FJsonNode::Object({ { "type", Str("number") },
							{ "description", Label("Any whole number of 1 or more.", "任意不小于 1 的整数。") } }));
						break;
					case EParamKind::Text:
						Members.emplace_back("custom", FJsonNode::Object({ { "type", Str("string") },
							{ "description", Label("Any text that is not empty.", "任意非空文本。") } }));
						break;
					case EParamKind::List:
						Members.emplace_back("custom", FJsonNode::Object({ { "type", Str("array") }, { "itemType", Str(ListHoldsNumbers(Param) ? "number" : "string") },
							{ "description", ListHoldsNumbers(Param) ? Label("Your own list of whole numbers.", "自己写的整数列表。") : Label("Your own list of texts.", "自己写的文本列表。") } }));
						break;
					case EParamKind::Choice:
						Members.emplace_back("custom", FJsonNode::Object({ { "type", Str("object") },
							{ "description", Label(
								"Your own table: full class path -> prefix text, or { \"prefix\", \"suffix\", \"parent\" } (at least a prefix or a suffix), or a list of those for a class with several rows. "
								"Example: { \"/Script/Engine.StaticMesh\": \"SM_\", \"/Script/Engine.SoundCue\": { \"prefix\": \"A_\", \"suffix\": \"_Cue\" } }.",
								"自己写的前缀表：完整类路径 → 前缀文本，或 { \"prefix\", \"suffix\", \"parent\" }（前缀和后缀至少写一个），同一个类有多行时写成它们的数组。"
								"例：{ \"/Script/Engine.StaticMesh\": \"SM_\", \"/Script/Engine.SoundCue\": { \"prefix\": \"A_\", \"suffix\": \"_Cue\" } }。") } }));
						break;
					}
				}
				Params.push_back(FJsonNode::Object(std::move(Members)));
			}

			Standards.push_back(FJsonNode::Object({
				{ "id", Str(Standard.Id) },
				{ "title", Label(Standard.Title) },
				{ "deep", FJsonNode::Bool(bAllDeep) },
				{ "rules", FJsonNode::Array(std::move(Rules)) },
				{ "params", FJsonNode::Array(std::move(Params)) },
				{ "defaultEntry", EntryToNode(DefaultEntry(Standard)) },
			}));
		}

		return FJsonNode::Object({
			{ "tool", Str("AssetDoctorOne") },
			{ "schema", FJsonNode::Number(1) },
			{ "profile", std::move(FileInfo) },
			{ "standards", FJsonNode::Array(std::move(Standards)) },
		});
	}

	// ---- Checking a profile file ----

	/**
	 * The result of checking a profile file. bUnreadable: the file is missing or is not JSON (Problems then holds why).
	 * NumEntries: how many entries the file holds that apply.
	 */
	inline FJsonNode ProfileCheckToNode(const std::string& File, bool bUnreadable, const std::vector<FProfileProblem>& Problems, std::size_t NumEntries)
	{
		using namespace CatalogDetail;
		std::vector<FJsonNode> List;
		for (const FProfileProblem& Problem : Problems)
		{
			List.push_back(FJsonNode::Object({
				{ "kind", Str(Problem.Kind == EProfileProblem::UnknownField ? "unknownField" : "invalidValue") },
				{ "path", Str(Problem.Path) },
				{ "message", Label(Problem.MessageEn, Problem.MessageZh) },
			}));
		}
		return FJsonNode::Object({
			{ "tool", Str("AssetDoctorOne") },
			{ "schema", FJsonNode::Number(1) },
			{ "file", Str(File) },
			{ "valid", FJsonNode::Bool(!bUnreadable && Problems.empty()) },
			{ "unreadable", FJsonNode::Bool(bUnreadable) },
			{ "entries", FJsonNode::Number(double(NumEntries)) },
			{ "problems", FJsonNode::Array(std::move(List)) },
		});
	}
}
