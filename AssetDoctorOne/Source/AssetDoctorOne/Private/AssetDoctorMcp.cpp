// Copyright Bullet.S. MIT License.

#include "AssetDoctorMcp.h"

#if WITH_ASSETDOCTOR_MCP

#include "AssetDoctorLibrary.h"
#include "AssetDoctorLog.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Editor.h"
#include "IModelContextProtocolModule.h"
#include "IModelContextProtocolTool.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/EngineVersionComparison.h"
#include "ModelContextProtocolToolResults.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// Only headers of the MCP plugin are used, never its exports: nothing links against it, so a project that keeps it disabled loads this plugin as before.
namespace
{
	const FName McpModuleName(TEXT("ModelContextProtocol"));

	TSharedPtr<FJsonObject> ParseObject(const FString& Json)
	{
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object);
		return Object;
	}

	FString WriteObject(const TSharedRef<FJsonObject>& Object)
	{
		FString Json;
		FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Json));
		return Json;
	}

	TSharedRef<FJsonObject> Property(const TCHAR* Type, const TCHAR* Description)
	{
		TSharedRef<FJsonObject> Schema = MakeShared<FJsonObject>();
		Schema->SetStringField(TEXT("type"), Type);
		Schema->SetStringField(TEXT("description"), Description);
		return Schema;
	}

	TSharedRef<FJsonObject> FoldersProperty(const TCHAR* Description)
	{
		TSharedRef<FJsonObject> Schema = Property(TEXT("array"), Description);
		TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("type"), TEXT("string"));
		Schema->SetObjectField(TEXT("items"), Item);
		return Schema;
	}

	TSharedRef<FJsonObject> ObjectSchema(const TMap<FString, TSharedRef<FJsonObject>>& Properties, const TArray<FString>& Required)
	{
		TSharedRef<FJsonObject> Schema = MakeShared<FJsonObject>();
		Schema->SetStringField(TEXT("type"), TEXT("object"));
		TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
		for (const TPair<FString, TSharedRef<FJsonObject>>& Pair : Properties)
		{
			Props->SetObjectField(Pair.Key, Pair.Value);
		}
		Schema->SetObjectField(TEXT("properties"), Props);
		if (Required.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> Names;
			for (const FString& Name : Required)
			{
				Names.Add(MakeShared<FJsonValueString>(Name));
			}
			Schema->SetArrayField(TEXT("required"), Names);
		}
		return Schema;
	}

	/** Reads "folders"; every entry must be a content path such as /Game/Env. */
	bool ReadFolders(const TSharedPtr<FJsonObject>& Params, TArray<FString>& OutFolders, FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Params.IsValid() && Params->TryGetArrayField(TEXT("folders"), Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				FString Folder;
				if (!Value.IsValid() || !Value->TryGetString(Folder) || !Folder.StartsWith(TEXT("/")))
				{
					OutError = TEXT("Each entry of \"folders\" must be a content path such as \"/Game\" or \"/Game/Env\".");
					return false;
				}
				Folder.RemoveFromEnd(TEXT("/"));
				OutFolders.Add(Folder);
			}
		}
		return true;
	}

	bool ReadBool(const TSharedPtr<FJsonObject>& Params, const TCHAR* Name)
	{
		bool bValue = false;
		return Params.IsValid() && Params->TryGetBoolField(Name, bValue) && bValue;
	}

	/** The report's summary fields, without the issue list. */
	TSharedRef<FJsonObject> Summary(const TSharedPtr<FJsonObject>& Report)
	{
		TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		if (Report.IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Report->Values)
			{
				if (Pair.Key != TEXT("issues"))
				{
					Out->SetField(Pair.Key, Pair.Value);
				}
			}
		}
		return Out;
	}

	bool IsPlaying(FString& OutError)
	{
		if (GEditor && GEditor->PlayWorld)
		{
			OutError = TEXT("Play In Editor is running. Ask the user to stop it, then call again.");
			return true;
		}
		return false;
	}

	/** One tool: its MCP description plus the function that answers it. */
	struct FAssetDoctorTool : IModelContextProtocolTool
	{
		using FRun = TFunction<FModelContextProtocolToolResult(const TSharedPtr<FJsonObject>&)>;

		FAssetDoctorTool(const TCHAR* InName, const TCHAR* InDescription, TSharedRef<FJsonObject> InSchema, bool bInReadOnly, FRun InRun)
			: Name(InName), Description(InDescription), Schema(InSchema), bReadOnly(bInReadOnly), RunFunction(MoveTemp(InRun))
		{
		}

		virtual FString GetName() const override { return Name; }
		virtual FString GetDescription() const override { return Description; }
		virtual TSharedPtr<FJsonObject> GetInputJsonSchema() const override { return Schema; }
#if UE_VERSION_NEWER_THAN(5, 8, 99)
		virtual TSharedPtr<FJsonObject> GetAnnotations() const override
		{
			TSharedRef<FJsonObject> Annotations = MakeShared<FJsonObject>();
			Annotations->SetBoolField(TEXT("readOnlyHint"), bReadOnly);
			return Annotations;
		}
#endif
		virtual FModelContextProtocolToolResult Run(const TSharedPtr<FJsonObject>& Params) override { return RunFunction(Params); }

		FString Name;
		FString Description;
		TSharedRef<FJsonObject> Schema;
		bool bReadOnly;
		FRun RunFunction;
	};

	FModelContextProtocolToolResult Scan(const TSharedPtr<FJsonObject>& Params)
	{
		TArray<FString> Folders;
		FString Error;
		if (!ReadFolders(Params, Folders, Error))
		{
			return UE::ModelContextProtocol::MakeErrorResult(Error);
		}
		if (Folders.Num() == 0)
		{
			Folders.Add(TEXT("/Game"));
		}
		double MaxIssues = 200;
		if (Params.IsValid())
		{
			Params->TryGetNumberField(TEXT("max_issues"), MaxIssues);
		}

		FString ProfileFile;
		if (Params.IsValid())
		{
			Params->TryGetStringField(TEXT("profile_file"), ProfileFile);
		}

		// An HTML report for people comes from the same scan: html_file names the file, html alone takes a new one under Saved/AssetDoctorOne.
		FString HtmlFile;
		if (Params.IsValid())
		{
			Params->TryGetStringField(TEXT("html_file"), HtmlFile);
		}
		const bool bHtml = ReadBool(Params, TEXT("html")) || !HtmlFile.IsEmpty();
		FString HtmlWritten;
		TSharedPtr<FJsonObject> Report = ParseObject(UAssetDoctorLibrary::ScanToJsonAndHtml(Folders, ReadBool(Params, TEXT("deep")), ProfileFile, bHtml, HtmlFile, HtmlWritten));
		if (!Report.IsValid())
		{
			return UE::ModelContextProtocol::MakeErrorResult(TEXT("The scan produced no report; see LogAssetDoctor in the Output Log."));
		}
		if (Report->HasField(TEXT("error")))
		{
			// The profile file asked for cannot be used: the reply says why, with the check result.
			return UE::ModelContextProtocol::MakeErrorResult(WriteObject(Report.ToSharedRef()));
		}
		// A big project can have thousands of findings: keep the reply small, the summary counts all of them.
		const TArray<TSharedPtr<FJsonValue>>* Issues = nullptr;
		const int32 Limit = FMath::Max(0, int32(MaxIssues));
		if (Report->TryGetArrayField(TEXT("issues"), Issues) && Issues->Num() > Limit)
		{
			TArray<TSharedPtr<FJsonValue>> Shown(Issues->GetData(), Limit);
			Report->SetNumberField(TEXT("issuesOmitted"), Issues->Num() - Limit);
			Report->SetArrayField(TEXT("issues"), Shown);
		}
		if (bHtml)
		{
			// The full path of the written file, or "" when it could not be written.
			Report->SetStringField(TEXT("htmlReport"), HtmlWritten);
		}
		return UE::ModelContextProtocol::MakeTextResult(WriteObject(Report.ToSharedRef()));
	}

	FModelContextProtocolToolResult ListStandards(const TSharedPtr<FJsonObject>&)
	{
		return UE::ModelContextProtocol::MakeTextResult(UAssetDoctorLibrary::ListStandards());
	}

	FModelContextProtocolToolResult ValidateProfile(const TSharedPtr<FJsonObject>& Params)
	{
		FString File;
		if (Params.IsValid())
		{
			Params->TryGetStringField(TEXT("file"), File);
		}
		return UE::ModelContextProtocol::MakeTextResult(UAssetDoctorLibrary::ValidateProfile(File));
	}

	FModelContextProtocolToolResult Fix(const TSharedPtr<FJsonObject>& Params)
	{
		TArray<FString> Folders;
		FString Error;
		if (!ReadFolders(Params, Folders, Error) || IsPlaying(Error))
		{
			return UE::ModelContextProtocol::MakeErrorResult(Error);
		}
		if (Folders.Num() == 0)
		{
			return UE::ModelContextProtocol::MakeErrorResult(TEXT("Give the folders to fix explicitly, e.g. [\"/Game/Env\"]; use [\"/Game\"] for the whole project."));
		}

		const bool bNamingOnly = ReadBool(Params, TEXT("naming_only"));
		UE_LOG(LogAssetDoctor, Display, TEXT("MCP: fixing %s%s"), *FString::Join(Folders, TEXT(", ")), bNamingOnly ? TEXT(" (naming only)") : TEXT(""));
		const int32 NumChanged = bNamingOnly ? UAssetDoctorLibrary::FixNaming(Folders) : UAssetDoctorLibrary::FixAll(Folders);

		TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
		Result->SetNumberField(TEXT("changed"), NumChanged);
		// What is left, so the agent knows whether to report manual issues without a second call.
		Result->SetObjectField(TEXT("after"), Summary(ParseObject(UAssetDoctorLibrary::ScanToJson(Folders, false))));
		return UE::ModelContextProtocol::MakeTextResult(WriteObject(Result));
	}

	FModelContextProtocolToolResult SuggestName(const TSharedPtr<FJsonObject>& Params)
	{
		FString Asset;
		if (!Params.IsValid() || !Params->TryGetStringField(TEXT("asset"), Asset) || !Asset.StartsWith(TEXT("/")))
		{
			return UE::ModelContextProtocol::MakeErrorResult(TEXT("\"asset\" must be an asset path such as \"/Game/Env/rock\"."));
		}
		TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
		Result->SetStringField(TEXT("suggestedName"), UAssetDoctorLibrary::SuggestName(Asset));
		return UE::ModelContextProtocol::MakeTextResult(WriteObject(Result));
	}

	TArray<TSharedRef<IModelContextProtocolTool>> Tools;
#if UE_VERSION_NEWER_THAN(5, 8, 99)
	FDelegateHandle InstructionsHandle;
#endif

	IModelContextProtocolModule* GetMcp()
	{
		// Only when the project enabled the MCP plugin; it is never turned on from here.
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ModelContextProtocol"));
		return Plugin.IsValid() && Plugin->IsEnabled() ? FModuleManager::LoadModulePtr<IModelContextProtocolModule>(McpModuleName) : nullptr;
	}
}

void AssetDoctorMcp::Register()
{
	IModelContextProtocolModule* Mcp = GetMcp();
	if (!Mcp)
	{
		return;
	}

	Tools.Add(MakeShared<FAssetDoctorTool>(TEXT("asset_doctor_scan"),
		TEXT("Check Unreal assets against the project's naming and content conventions (Asset Doctor One): asset name prefixes and suffixes, ")
		TEXT("casing, folder names, path length, texture size and settings, meshes without LODs, empty folders, broken references, leftover redirectors. ")
		TEXT("Changes no asset (only the HTML report file, when asked for); uses the Asset Registry and does not load assets unless deep is true. Returns a JSON report: summary counts, then issues. ")
		TEXT("An issue with suggestedName or fix can be fixed by asset_doctor_fix; the others need a person, report them with their howToFix. ")
		TEXT("Branch on rule and field names, which are stable; title, detail and howToFix are prose in the editor's language."),
		ObjectSchema({
			{ TEXT("folders"), FoldersProperty(TEXT("Content folders to check, recursive. Default [\"/Game\"].")) },
			{ TEXT("deep"), Property(TEXT("boolean"), TEXT("Also run the rules that load assets: Blueprint compile state, loose nodes, function size, lightmap UVs, sound sample rates. Slow on big folders. Default false.")) },
			{ TEXT("max_issues"), Property(TEXT("integer"), TEXT("Most issues to list; the summary still counts all of them. Default 200.")) },
			{ TEXT("profile_file"), Property(TEXT("string"), TEXT("Check against this profile file instead of the project's own, to try a new convention before it goes live. A path; relative paths are taken from the project folder. An error, with the check result, when the file is missing or is not JSON.")) },
			{ TEXT("html"), Property(TEXT("boolean"), TEXT("Also write a standalone HTML report for people (summary, issues by rule with why and how to fix) under Saved/AssetDoctorOne. The reply's htmlReport is its full path. Default false.")) },
			{ TEXT("html_file"), Property(TEXT("string"), TEXT("Write the HTML report to this file instead (implies html). Relative paths are taken from the project folder.")) },
		}, {}),
		true, &Scan));

	Tools.Add(MakeShared<FAssetDoctorTool>(TEXT("asset_doctor_list_standards"),
		TEXT("The standards catalog of Asset Doctor One as JSON: every built-in standard (Naming, Folder, Location, Texture, StaticMesh, Usage, Blueprint, Sound) with its rules ")
		TEXT("(default level, whether it is on by default, auto-fixable, deep), its parameters (options, default, the shape of a custom value) and its default entry, ")
		TEXT("plus what the project's profile file Config/AssetDoctorOne/Profile.json is made of and which entry wins when several cover an asset. ")
		TEXT("Texts come in English and Chinese. Read it before writing or changing a profile file; everything a valid file can say is in it. Read-only."),
		ObjectSchema({}, {}),
		true, &ListStandards));

	Tools.Add(MakeShared<FAssetDoctorTool>(TEXT("asset_doctor_validate_profile"),
		TEXT("Check a profile file against the standards catalog: returns valid, and every problem with its place in the file (e.g. entries[2].params.maxSize) and an English and a Chinese message. ")
		TEXT("Unknown names and values that do not fit are problems; the rest of the file still applies when scanning. Run it after editing a profile file. Read-only."),
		ObjectSchema({
			{ TEXT("file"), Property(TEXT("string"), TEXT("Path of the profile file; relative paths are taken from the project folder. Default: the project's own Config/AssetDoctorOne/Profile.json (valid when there is none).")) },
		}, {}),
		true, &ValidateProfile));

	Tools.Add(MakeShared<FAssetDoctorTool>(TEXT("asset_doctor_fix"),
		TEXT("Apply Asset Doctor One's one-click fixes under the folders: rename assets to their suggested names (references are updated and redirectors ")
		TEXT("fixed up), fix texture settings, delete folders that hold no file. Changes the project: files are checked out under source control, which ")
		TEXT("can show a prompt to the user in the editor. Never moves folders. Run asset_doctor_scan first and confirm with the user before fixing ")
		TEXT("a whole project. Returns how many were changed and the summary of a rescan."),
		ObjectSchema({
			{ TEXT("folders"), FoldersProperty(TEXT("Content folders to fix, recursive, e.g. [\"/Game/Env\"].")) },
			{ TEXT("naming_only"), Property(TEXT("boolean"), TEXT("Only rename; leave texture settings and empty folders alone. Default false.")) },
		}, { TEXT("folders") }),
		false, &Fix));

	Tools.Add(MakeShared<FAssetDoctorTool>(TEXT("asset_doctor_suggest_name"),
		TEXT("The name the project's naming conventions want for one Unreal asset, e.g. /Game/Env/rock -> SM_Rock. Empty when the name is already fine ")
		TEXT("or the asset does not exist. Read-only. Use it to name a new asset correctly before creating it, too."),
		ObjectSchema({
			{ TEXT("asset"), Property(TEXT("string"), TEXT("Asset path such as \"/Game/Env/rock\".")) },
		}, { TEXT("asset") }),
		true, &SuggestName));

	for (const TSharedRef<IModelContextProtocolTool>& Tool : Tools)
	{
		if (!Mcp->AddTool(Tool))
		{
			UE_LOG(LogAssetDoctor, Warning, TEXT("MCP: could not register tool %s"), *Tool->GetName());
		}
	}
#if UE_VERSION_NEWER_THAN(5, 8, 99)
	InstructionsHandle = Mcp->OnGatherInstructions().AddLambda([](TArray<FString>& OutInstructions)
	{
		OutInstructions.Add(TEXT("To check or fix asset naming and content conventions in this project, use the asset_doctor_* tools rather than renaming assets one by one."));
	});
#endif
	UE_LOG(LogAssetDoctor, Log, TEXT("MCP: registered %d tools"), Tools.Num());
}

void AssetDoctorMcp::Unregister()
{
	if (IModelContextProtocolModule* Mcp = FModuleManager::GetModulePtr<IModelContextProtocolModule>(McpModuleName))
	{
		for (const TSharedRef<IModelContextProtocolTool>& Tool : Tools)
		{
			Mcp->RemoveTool(Tool);
		}
#if UE_VERSION_NEWER_THAN(5, 8, 99)
		Mcp->OnGatherInstructions().Remove(InstructionsHandle);
#endif
	}
	Tools.Reset();
}

#else

void AssetDoctorMcp::Register()
{
}

void AssetDoctorMcp::Unregister()
{
}

#endif
