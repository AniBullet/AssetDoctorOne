// Copyright Bullet.S. MIT License.
//
// The built-in naming tables, one per scheme of the Naming standard: "Epic" (the default) is Epic's own list and nothing else;
// "EpicAllar" takes Epic's list first and the Gamemakin (Allar) style guide and community usage where Epic is silent.
// Sources and reasoning per row: docs/NAMING_RULES.md. Class paths are plain strings, so rows for plugin types
// (Niagara, Enhanced Input, ...) cost nothing when that plugin is disabled.
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.

#pragma once

#include "Profile.h"
#include "Standards.h"

#include <string>
#include <vector>

namespace AssetDoctor
{
	/** The table the Naming scheme "EpicAllar" stands for (opt-in). Several rows for one class are alternatives. */
	inline const std::vector<FNameRow>& EpicAllarNameRows()
	{
		static const std::vector<FNameRow> Rows = []
		{
			std::vector<FNameRow> R;
			auto Add = [&R](const char* Class, const char* Prefix, const char* Suffix = "", const char* Parent = "")
			{
				R.push_back({ Class, Parent, Prefix, Suffix });
			};
			const char* Blueprint = "/Script/Engine.Blueprint";

			// Meshes and physics
			Add("/Script/Engine.StaticMesh", "SM_");
			Add("/Script/Engine.SkeletalMesh", "SK_");
			Add("/Script/Engine.Skeleton", "SKEL_");
			Add("/Script/Engine.PhysicsAsset", "PHYS_");
			Add("/Script/PhysicsCore.PhysicalMaterial", "PM_");

			// Materials
			Add("/Script/Engine.Material", "M_");
			Add("/Script/Engine.Material", "PPM_"); // post process materials, accepted as an alternative
			Add("/Script/Engine.MaterialInstanceConstant", "MI_");
			Add("/Script/Engine.MaterialFunction", "MF_");
			Add("/Script/Engine.MaterialFunctionInstance", "MFI_");
			Add("/Script/Engine.MaterialParameterCollection", "MPC_");
			Add("/Script/Engine.SubsurfaceProfile", "SP_");

			// Textures
			Add("/Script/Engine.Texture2D", "T_");
			Add("/Script/Engine.TextureCube", "TC_");
			Add("/Script/Engine.TextureCube", "HDR_");
			Add("/Script/Engine.TextureRenderTarget2D", "RT_");
			Add("/Script/Engine.TextureRenderTargetCube", "RTC_");
			Add("/Script/Engine.TextureLightProfile", "TLP_");

			// Animation
			Add("/Script/Engine.AnimSequence", "AS_");
			Add("/Script/Engine.AnimMontage", "AM_");
			Add("/Script/Engine.AnimComposite", "AC_");
			Add("/Script/Engine.BlendSpace", "BS_");
			Add("/Script/Engine.AimOffsetBlendSpace", "AO_");
			Add("/Script/Engine.AimOffsetBlendSpace1D", "AO_");
			Add("/Script/Engine.AnimBlueprint", "ABP_");
			Add("/Script/ControlRigDeveloper.ControlRigBlueprint", "Rig_");
			Add("/Script/ControlRigDeveloper.ControlRigBlueprint", "CR_"); // widely used, accepted as an alternative
			Add("/Script/ControlRig.ControlRigRuntimeAsset", "Rig_"); // the Control Rig asset class from UE 5.8 on
			Add("/Script/ControlRig.ControlRigRuntimeAsset", "CR_");
			Add("/Script/IKRig.IKRigDefinition", "IK_");
			Add("/Script/IKRig.IKRetargeter", "RTG_");
			Add("/Script/LevelSequence.LevelSequence", "LS_");
			Add("/Script/LevelSequence.LevelSequence", "EDIT_"); // a sequence that is an edit of shots

			// Blueprints
			Add(Blueprint, "BP_");
			Add(Blueprint, "AC_", "", "/Script/Engine.ActorComponent");
			Add(Blueprint, "BI_", "", "/Script/CoreUObject.Interface");
			Add(Blueprint, "BPFL_", "", "/Script/Engine.BlueprintFunctionLibrary");
			Add("/Script/UMGEditor.WidgetBlueprint", "WBP_");
			Add("/Script/Blutility.EditorUtilityWidgetBlueprint", "EUW_");
			Add("/Script/Blutility.EditorUtilityBlueprint", "EUB_");
			Add("/Script/Engine.UserDefinedEnum", "E_");
			Add("/Script/Engine.UserDefinedStruct", "F_");
			Add("/Script/CoreUObject.UserDefinedStruct", "F_"); // the class moved out of Engine in newer 5.x versions

			// AI
			Add(Blueprint, "AIC_", "", "/Script/AIModule.AIController");
			Add(Blueprint, "BTTask_", "", "/Script/AIModule.BTTask_BlueprintBase");
			Add(Blueprint, "BTDecorator_", "", "/Script/AIModule.BTDecorator_BlueprintBase");
			Add(Blueprint, "BTService_", "", "/Script/AIModule.BTService_BlueprintBase");
			Add("/Script/AIModule.BehaviorTree", "BT_");
			Add("/Script/AIModule.BlackboardData", "BB_");
			Add("/Script/AIModule.EnvQuery", "EQS_");

			// Gameplay Ability System
			Add(Blueprint, "GA_", "", "/Script/GameplayAbilities.GameplayAbility");
			Add(Blueprint, "GE_", "", "/Script/GameplayAbilities.GameplayEffect");
			Add(Blueprint, "GC_", "", "/Script/GameplayAbilities.GameplayCueNotify_Static");
			Add(Blueprint, "GC_", "", "/Script/GameplayAbilities.GameplayCueNotify_Actor");

			// Data and input
			Add("/Script/Engine.DataTable", "DT_");
			Add("/Script/Engine.CurveTable", "CT_");
			Add("/Script/Engine.CurveBase", "Curve_");
			Add("/Script/Engine.PrimaryDataAsset", "DA_");
			Add("/Script/Engine.StringTable", "ST_");
			Add("/Script/EnhancedInput.InputAction", "IA_");
			Add("/Script/EnhancedInput.InputMappingContext", "IMC_");

			// Effects
			Add("/Script/Niagara.NiagaraSystem", "FXS_");
			Add("/Script/Niagara.NiagaraEmitter", "FXE_");
			Add("/Script/Niagara.NiagaraScript", "FXF_");
			Add("/Script/Engine.ParticleSystem", "PS_");
			Add("/Script/CascadeRuntime.ParticleSystem", "PS_"); // Cascade moved into its own plugin in UE 5.9

			// Audio
			Add("/Script/Engine.SoundWave", "A_");
			Add("/Script/Engine.SoundCue", "A_", "_Cue");
			Add("/Script/Engine.SoundAttenuation", "ATT_");
			Add("/Script/Engine.SoundMix", "Mix_");
			Add("/Script/Engine.ReverbEffect", "Reverb_");
			Add("/Script/Engine.DialogueVoice", "DV_");
			Add("/Script/Engine.DialogueWave", "DW_");
			Add("/Script/MetasoundEngine.MetaSoundSource", "MSS_");

			// Media
			Add("/Script/MediaAssets.MediaPlayer", "MP_");
			Add("/Script/MediaAssets.MediaSource", "MS_");
			Add("/Script/MediaAssets.MediaTexture", "MT_");
			Add("/Script/MediaIOCore.MediaOutput", "MO_");
			Add("/Script/MediaFrameworkUtilities.MediaProfile", "MPR_");
			Add("/Script/MediaProfile.MediaProfile", "MPR_"); // moved to its own plugin in UE 5.8

			// Foliage, landscape, 2D
			Add("/Script/Foliage.FoliageType", "FT_");
			Add("/Script/Landscape.LandscapeGrassType", "LG_");
			Add("/Script/Landscape.LandscapeLayerInfoObject", "LL_");
			Add("/Script/Paper2D.PaperSprite", "SPR_");
			Add("/Script/Paper2D.PaperFlipbook", "PFB_");
			Add("/Script/Paper2D.PaperTileMap", "TM_");
			Add("/Script/Paper2D.PaperTileSet", "TS_");

			// UI and misc
			Add("/Script/Engine.Font", "Font_");
			Add("/Script/Engine.SlateBrushAsset", "Brush_");
			Add("/Script/SlateCore.SlateWidgetStyleAsset", "Style_");
			Add("/Script/Engine.ForceFeedbackEffect", "FFE_");
			Add("/Script/Engine.TouchInterface", "TI_");
			Add("/Script/OpenColorIO.OpenColorIOConfiguration", "OCIO_");
			Add("/Script/LevelSnapshots.LevelSnapshot", "SNAP_");
			Add("/Script/RemoteControl.RemoteControlPreset", "RCP_");

			return R;
		}();
		return Rows;
	}

	/**
	 * The table the Naming scheme "Epic" (the default) stands for: Epic's "Recommended Asset Naming Conventions" page (UE 5.9
	 * documentation, checked 2026-12-12) row by row, nothing added. Types the page does not list have no row, so their prefix is
	 * not checked. "Sequencer Edits" (EDIT_) are level sequences that cut shots together, so EDIT_ is a second Level Sequence prefix.
	 */
	inline const std::vector<FNameRow>& EpicNameRows()
	{
		static const std::vector<FNameRow> Rows = []
		{
			std::vector<FNameRow> R;
			auto Add = [&R](const char* Class, const char* Prefix, const char* Parent = "")
			{
				R.push_back({ Class, Parent, Prefix, "" });
			};
			const char* Blueprint = "/Script/Engine.Blueprint";

			// General
			Add("/Script/Engine.TextureCube", "HDR_"); // HDRI
			Add("/Script/Engine.Material", "M_");
			Add("/Script/Engine.Material", "PPM_"); // post process material
			Add("/Script/Engine.MaterialInstanceConstant", "MI_");
			Add("/Script/Engine.PhysicsAsset", "PHYS_");
			Add("/Script/PhysicsCore.PhysicalMaterial", "PM_");
			Add("/Script/Engine.SkeletalMesh", "SK_");
			Add("/Script/Engine.StaticMesh", "SM_");
			Add("/Script/Engine.Texture2D", "T_");
			Add("/Script/OpenColorIO.OpenColorIOConfiguration", "OCIO_");

			// Blueprints
			Add(Blueprint, "BP_");
			Add(Blueprint, "AC_", "/Script/Engine.ActorComponent");
			Add(Blueprint, "BI_", "/Script/CoreUObject.Interface");
			Add("/Script/Engine.AnimBlueprint", "ABP_");
			Add("/Script/Engine.CurveTable", "CT_");
			Add("/Script/Engine.DataTable", "DT_");
			Add("/Script/Engine.UserDefinedEnum", "E_");
			Add("/Script/Engine.UserDefinedStruct", "F_");
			Add("/Script/CoreUObject.UserDefinedStruct", "F_"); // the class moved out of Engine in newer 5.x versions
			Add("/Script/UMGEditor.WidgetBlueprint", "WBP_");

			// Particle effects
			Add("/Script/Niagara.NiagaraEmitter", "FXE_");
			Add("/Script/Niagara.NiagaraSystem", "FXS_");
			Add("/Script/Niagara.NiagaraScript", "FXF_");

			// Skeletal mesh animations
			Add("/Script/ControlRigDeveloper.ControlRigBlueprint", "Rig_");
			Add("/Script/ControlRig.ControlRigRuntimeAsset", "Rig_"); // the Control Rig asset class from UE 5.8 on
			Add("/Script/Engine.Skeleton", "SKEL_");
			Add("/Script/Engine.AnimMontage", "AM_");
			Add("/Script/Engine.AnimSequence", "AS_");
			Add("/Script/Engine.BlendSpace", "BS_");

			// ICVFX
			Add("/Script/DisplayCluster.DisplayClusterBlueprint", "NDC_"); // nDisplay configuration

			// Animation
			Add("/Script/LevelSequence.LevelSequence", "LS_");
			Add("/Script/LevelSequence.LevelSequence", "EDIT_"); // Sequencer Edits

			// Media
			Add("/Script/MediaAssets.MediaSource", "MS_");
			Add("/Script/MediaIOCore.MediaOutput", "MO_");
			Add("/Script/MediaAssets.MediaPlayer", "MP_");
			Add("/Script/MediaFrameworkUtilities.MediaProfile", "MPR_");
			Add("/Script/MediaProfile.MediaProfile", "MPR_"); // moved to its own plugin in UE 5.8

			// Other
			Add("/Script/LevelSnapshots.LevelSnapshot", "SNAP_");
			Add("/Script/RemoteControl.RemoteControlPreset", "RCP_");

			return R;
		}();
		return Rows;
	}

	/** The table of a built-in scheme ("Epic", "EpicAllar"). Anything else is the default scheme's table, Epic's. */
	inline const std::vector<FNameRow>& SchemeNameRows(const std::string& Scheme)
	{
		return Scheme == "EpicAllar" ? EpicAllarNameRows() : EpicNameRows();
	}

	/** The table a Naming plan stands for: the project's own table for "custom", otherwise the table of the chosen scheme. */
	inline const std::vector<FNameRow>& NameRowsOf(const FStandardPlan& Naming)
	{
		return Naming.IsCustom("scheme") ? Naming.NameTable() : SchemeNameRows(Naming.Text("scheme"));
	}
}
