// Copyright Bullet.S. MIT License.
//
// The deep rules: everything that needs the asset loaded.

#include "AssetDoctorPlanner.h"
#include "AssetDoctorScanner.h"
#include "AssetDoctorText.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CastByteToEnum.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionTerminator.h"
#include "K2Node_Knot.h"
#include "K2Node_Self.h"
#include "K2Node_StructMemberGet.h"
#include "K2Node_TemporaryVariable.h"
#include "K2Node_Tunnel.h"
#include "K2Node_VariableGet.h"
#include "Misc/ScopedSlowTask.h"
#include "Sound/SoundWave.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UObjectGlobals.h"

#include <algorithm>
#include <string>

using AssetDoctor::Tr;

namespace
{
	/** "A, B, C and 4 more": 7 names show three and count the other four. */
	FText ListNames(const TArray<FString>& Names)
	{
		const int32 NumShown = FMath::Min(Names.Num(), 3);
		FString Shown;
		for (int32 Index = 0; Index < NumShown; ++Index)
		{
			Shown += (Index > 0 ? TEXT(", ") : TEXT("")) + Names[Index];
		}
		return Names.Num() > NumShown
			? FText::Format(Tr(TEXT("{0} and {1} more"), TEXT("{0}，另有 {1} 个")), FText::FromString(Shown), Names.Num() - NumShown)
			: FText::FromString(Shown);
	}

	/** Nodes that carry no logic of their own and should not count towards a function's size. */
	bool IsTrivialNode(const UEdGraphNode* Node)
	{
		if (Node->IsA<UK2Node_Knot>() || Node->IsA<UK2Node_Self>() || Node->IsA<UK2Node_DynamicCast>() || Node->IsA<UK2Node_BreakStruct>()
			|| Node->IsA<UEdGraphNode_Comment>() || Node->IsA<UK2Node_VariableGet>() || Node->IsA<UK2Node_StructMemberGet>() || Node->IsA<UK2Node_Tunnel>()
			|| Node->IsA<UK2Node_TemporaryVariable>() || Node->IsA<UK2Node_FunctionTerminator>() || Node->IsA<UK2Node_CastByteToEnum>())
		{
			return true;
		}
		if (const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node))
		{
			const FString Function = Call->FunctionReference.GetMemberName().ToString();
			return Function.StartsWith(TEXT("Make")) || Function.StartsWith(TEXT("Break")) || Function.StartsWith(TEXT("Conv_")) || Function.Contains(TEXT("ToString"));
		}
		return false;
	}

	bool IsLooseNode(const UEdGraphNode* Node)
	{
		if (Node->IsAutomaticallyPlacedGhostNode() || Node->IsA<UK2Node_Event>() || Node->IsA<UK2Node_FunctionEntry>() || Node->IsA<UK2Node_Knot>()
			|| Node->IsA<UEdGraphNode_Comment>() || Node->IsA<UK2Node_Tunnel>() || Node->Pins.Num() == 0)
		{
			return false;
		}
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->LinkedTo.Num() > 0)
			{
				return false;
			}
		}
		return true;
	}

	struct FDeepContext
	{
		FAssetDoctorReport& Report;
		const FAssetData& Asset;

		void Add(FName RuleId, FText Detail) const
		{
			FAssetDoctorIssue& Issue = Report.Issues.AddDefaulted_GetRef();
			Issue.RuleId = RuleId;
			Issue.Asset = Asset;
			Issue.FolderPath = Asset.PackagePath.ToString();
			Issue.Detail = MoveTemp(Detail);
		}
	};

	void CheckBlueprint(const FDeepContext& Context, const AssetDoctor::FStandardPlan& Plan, UBlueprint* Blueprint)
	{
		if (Plan.IsOn("Blueprint.Compile"))
		{
			if (Blueprint->Status == BS_Error)
			{
				Context.Add(AssetDoctorRules::BlueprintCompile, Tr(TEXT("Compile error. Open the Blueprint and compile it to see the messages."), TEXT("编译报错。打开蓝图点编译查看具体信息。")));
			}
			else if (Blueprint->Status == BS_UpToDateWithWarnings)
			{
				Context.Add(AssetDoctorRules::BlueprintCompile, Tr(TEXT("Compiles with warnings."), TEXT("编译有警告。")));
			}
		}

		if (Plan.IsOn("Blueprint.LooseNodes"))
		{
			TArray<UEdGraph*> Graphs;
			Blueprint->GetAllGraphs(Graphs);
			TArray<FString> Loose;
			for (const UEdGraph* Graph : Graphs)
			{
				// Plain Blueprint graphs only: animation, state machine and other special graphs have their own idea of "connected".
				if (!Graph || Graph->Schema != UEdGraphSchema_K2::StaticClass())
				{
					continue;
				}
				for (const UEdGraphNode* Node : Graph->Nodes)
				{
					if (Node && IsLooseNode(Node))
					{
						Loose.Add(FString::Printf(TEXT("%s (%s)"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Graph->GetName()));
					}
				}
			}
			if (Loose.Num() > 0)
			{
				Context.Add(AssetDoctorRules::BlueprintLooseNodes, ListNames(Loose));
			}
		}

		const int32 MaxFunctionNodes = Plan.IsOn("Blueprint.FunctionSize") ? int32(Plan.Number("maxFunctionNodes")) : 0;
		const bool bCheckDescriptions = Plan.IsOn("Blueprint.FunctionDescription");
		const bool bHasCallableFunctions = Blueprint->BlueprintType == BPTYPE_Normal || Blueprint->BlueprintType == BPTYPE_Const
			|| Blueprint->BlueprintType == BPTYPE_LevelScript || Blueprint->BlueprintType == BPTYPE_FunctionLibrary;
		TArray<FString> TooBig;
		TArray<FString> NoDescription;
		for (const UEdGraph* Graph : Blueprint->FunctionGraphs)
		{
			if (!Graph || Graph->Schema != UEdGraphSchema_K2::StaticClass() || Graph->GetFName() == UEdGraphSchema_K2::FN_UserConstructionScript)
			{
				continue;
			}

			if (MaxFunctionNodes > 0 && Graph->Nodes.Num() > MaxFunctionNodes)
			{
				int32 NumNodes = 0;
				for (const UEdGraphNode* Node : Graph->Nodes)
				{
					NumNodes += Node && !IsTrivialNode(Node) ? 1 : 0;
				}
				if (NumNodes > MaxFunctionNodes)
				{
					TooBig.Add(FString::Printf(TEXT("%s (%d)"), *Graph->GetName(), NumNodes));
				}
			}

			if (bCheckDescriptions && bHasCallableFunctions)
			{
				TArray<UK2Node_FunctionEntry*> Entries;
				Graph->GetNodesOfClass(Entries);
				if (Entries.Num() > 0 && Entries[0]->IsEditable() && (Entries[0]->GetFunctionFlags() & FUNC_Public) && Entries[0]->MetaData.ToolTip.IsEmpty())
				{
					NoDescription.Add(Graph->GetName());
				}
			}
		}
		if (TooBig.Num() > 0)
		{
			Context.Add(AssetDoctorRules::BlueprintFunctionSize, FText::Format(
				Tr(TEXT("{0}. The limit is {1} nodes."), TEXT("{0}。上限 {1} 个节点。")), ListNames(TooBig), MaxFunctionNodes));
		}
		if (NoDescription.Num() > 0)
		{
			Context.Add(AssetDoctorRules::BlueprintFunctionDescription, ListNames(NoDescription));
		}

		if (Plan.IsOn("Blueprint.VariableTooltip"))
		{
			TArray<FString> NoTooltip;
			for (const FBPVariableDescription& Variable : Blueprint->NewVariables)
			{
				const bool bInstanceEditable = (Variable.PropertyFlags & CPF_DisableEditOnInstance) == 0;
				if (bInstanceEditable && (!Variable.HasMetaData(FBlueprintMetadata::MD_Tooltip) || Variable.GetMetaData(FBlueprintMetadata::MD_Tooltip).IsEmpty()))
				{
					NoTooltip.Add(Variable.VarName.ToString());
				}
			}
			if (NoTooltip.Num() > 0)
			{
				Context.Add(AssetDoctorRules::BlueprintVariableTooltip, ListNames(NoTooltip));
			}
		}
	}

	void CheckStaticMesh(const FDeepContext& Context, const AssetDoctor::FStandardPlan& Plan, UStaticMesh* Mesh)
	{
		if (!Plan.IsOn("StaticMesh.LightmapUVs"))
		{
			return;
		}
		TArray<FString> Missing;
		TArray<FString> Bad;
		TArray<FString> Valid;
		UStaticMesh::CheckLightMapUVs(Mesh, Missing, Bad, Valid, false);
		if (Missing.Num() > 0)
		{
			Context.Add(AssetDoctorRules::MeshLightmapUVs, Tr(TEXT("No lightmap UV channel."), TEXT("没有光照 UV 通道。")));
		}
		else if (Bad.Num() > 0)
		{
			Context.Add(AssetDoctorRules::MeshLightmapUVs, Tr(TEXT("Lightmap UVs overlap or leave the 0-1 range."), TEXT("光照 UV 有重叠或超出 0-1 范围。")));
		}
	}

	void CheckSoundWave(const FDeepContext& Context, const AssetDoctor::FStandardPlan& Plan, USoundWave* Sound)
	{
		if (!Plan.IsOn("Sound.SampleRate"))
		{
			return;
		}
		const std::vector<std::string> AllowedRates = Plan.List("sampleRates");
		if (AllowedRates.empty())
		{
			return;
		}
		const int32 SampleRate = FMath::RoundToInt(float(Sound->GetSampleRateForCurrentPlatform()));
		if (SampleRate > 0 && std::find(AllowedRates.begin(), AllowedRates.end(), std::to_string(SampleRate)) == AllowedRates.end())
		{
			Context.Add(AssetDoctorRules::SoundSampleRate, FText::Format(Tr(TEXT("{0} Hz"), TEXT("{0} Hz")), FText::AsNumber(SampleRate, &FNumberFormattingOptions::DefaultNoGrouping())));
		}
	}
}

void FAssetDoctorScanner::DeepScan(const TArray<FAssetData>& Assets, FAssetDoctorReport& Report)
{
	const double StartTime = FPlatformTime::Seconds();
	FAssetDoctorPlanner Planner;
	const UClass* BlueprintClass = UBlueprint::StaticClass();
	const UClass* MeshClass = UStaticMesh::StaticClass();
	const UClass* SoundClass = USoundWave::StaticClass();

	// Only the types a deep rule looks at get loaded.
	TArray<const FAssetData*> ToLoad;
	for (const FAssetData& Asset : Assets)
	{
		const UClass* Class = FindObject<UClass>(nullptr, *Asset.AssetClassPath.ToString());
		const char* StandardId = !Class || !Asset.IsUAsset() ? nullptr
			: Class->IsChildOf(BlueprintClass) ? "Blueprint"
			: Class->IsChildOf(MeshClass) ? "StaticMesh"
			: Class->IsChildOf(SoundClass) ? "Sound" : nullptr;
		// A standard that is switched off for the asset's folder has nothing to look at: no need to load it.
		if (StandardId && Planner.ForAsset(StandardId, Asset).IsEnabled())
		{
			ToLoad.Add(&Asset);
		}
	}

	FScopedSlowTask SlowTask(float(ToLoad.Num()), Tr(TEXT("Deep scan: loading assets..."), TEXT("深度检查：正在加载资产…")));
	SlowTask.MakeDialog(true);

	int32 NumLoadedSinceGC = 0;
	for (const FAssetData* Asset : ToLoad)
	{
		if (SlowTask.ShouldCancel())
		{
			break;
		}
		SlowTask.EnterProgressFrame(1.f, FText::FromName(Asset->AssetName));

		const bool bWasLoaded = Asset->IsAssetLoaded();
		UObject* Object = Asset->GetAsset();
		const FDeepContext Context{ Report, *Asset };
		if (UBlueprint* Blueprint = Cast<UBlueprint>(Object))
		{
			CheckBlueprint(Context, Planner.ForAsset("Blueprint", *Asset), Blueprint);
		}
		else if (UStaticMesh* Mesh = Cast<UStaticMesh>(Object))
		{
			CheckStaticMesh(Context, Planner.ForAsset("StaticMesh", *Asset), Mesh);
		}
		else if (USoundWave* Sound = Cast<USoundWave>(Object))
		{
			CheckSoundWave(Context, Planner.ForAsset("Sound", *Asset), Sound);
		}

		// Keep memory flat on big projects: drop what this scan loaded every now and then.
		if (!bWasLoaded && ++NumLoadedSinceGC >= 200)
		{
			NumLoadedSinceGC = 0;
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		}
	}

	TSet<FName> PackagesWithIssues;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		if (!Issue.IsFolderIssue())
		{
			PackagesWithIssues.Add(Issue.Asset.PackageName);
		}
	}
	Report.NumAssetsWithIssues = PackagesWithIssues.Num();
	RemoveIgnoredIssues(Report);
	Planner.Apply(Report);
	Report.bDeep = true;
	Report.Seconds += FPlatformTime::Seconds() - StartTime;
}
