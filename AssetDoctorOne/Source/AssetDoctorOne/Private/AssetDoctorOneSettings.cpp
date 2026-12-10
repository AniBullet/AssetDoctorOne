// Copyright Bullet.S. MIT License.

#include "AssetDoctorOneSettings.h"

UAssetDoctorOneSettings::UAssetDoctorOneSettings()
{
	NamingRules = MakeDefaultRules();
	LegacyPrefixes = { TEXT("S_"), TEXT("SKM_"), TEXT("BPI_"), TEXT("TBP_"), TEXT("NS_"), TEXT("NE_"), TEXT("SW_"), TEXT("TEX_"), TEXT("MAT_") };
	DisallowedFolderNames = { TEXT("Assets"), TEXT("Asset") };
	AllowedSampleRates = { 22050, 44100, 48000 };
	// Personal sandboxes are not held to the project's conventions.
	ExcludedFolders.AddDefaulted_GetRef().Path = TEXT("/Game/Developers");
	// Localized variants mirror the path and name of their source asset, and culture folders ("zh-Hans") are not ours to rename.
	ExcludedFolders.AddDefaulted_GetRef().Path = TEXT("/Game/L10N");
	NormalMapSuffixes = { TEXT("_N"), TEXT("_Normal") };
	LinearTextureSuffixes = { TEXT("_ORM"), TEXT("_ARM"), TEXT("_MRA"), TEXT("_RMA"), TEXT("_R"), TEXT("_AO"), TEXT("_Mask"), TEXT("_Roughness"), TEXT("_Metallic"), TEXT("_Height") };
}

TArray<FAssetDoctorNamingRule> UAssetDoctorOneSettings::MakeDefaultRules()
{
	// Class paths are plain strings, so rules for plugin types (Niagara, Enhanced Input, ...) cost nothing
	// when that plugin is disabled. Sources and reasoning per row: docs/NAMING_RULES.md
	TArray<FAssetDoctorNamingRule> R;
	auto Add = [&R](const TCHAR* Class, const TCHAR* Prefix, const TCHAR* Suffix = TEXT(""), const TCHAR* Parent = TEXT(""))
	{
		R.Emplace(Class, Prefix, Suffix, Parent);
	};
	const TCHAR* Blueprint = TEXT("/Script/Engine.Blueprint");

	// Meshes and physics
	Add(TEXT("/Script/Engine.StaticMesh"), TEXT("SM_"));
	Add(TEXT("/Script/Engine.SkeletalMesh"), TEXT("SK_"));
	Add(TEXT("/Script/Engine.Skeleton"), TEXT("SKEL_"));
	Add(TEXT("/Script/Engine.PhysicsAsset"), TEXT("PHYS_"));
	Add(TEXT("/Script/PhysicsCore.PhysicalMaterial"), TEXT("PM_"));

	// Materials
	Add(TEXT("/Script/Engine.Material"), TEXT("M_"));
	Add(TEXT("/Script/Engine.Material"), TEXT("PPM_")); // post process materials, accepted as an alternative
	Add(TEXT("/Script/Engine.MaterialInstanceConstant"), TEXT("MI_"));
	Add(TEXT("/Script/Engine.MaterialFunction"), TEXT("MF_"));
	Add(TEXT("/Script/Engine.MaterialFunctionInstance"), TEXT("MFI_"));
	Add(TEXT("/Script/Engine.MaterialParameterCollection"), TEXT("MPC_"));
	Add(TEXT("/Script/Engine.SubsurfaceProfile"), TEXT("SP_"));

	// Textures
	Add(TEXT("/Script/Engine.Texture2D"), TEXT("T_"));
	Add(TEXT("/Script/Engine.TextureCube"), TEXT("TC_"));
	Add(TEXT("/Script/Engine.TextureCube"), TEXT("HDR_"));
	Add(TEXT("/Script/Engine.TextureRenderTarget2D"), TEXT("RT_"));
	Add(TEXT("/Script/Engine.TextureRenderTargetCube"), TEXT("RTC_"));
	Add(TEXT("/Script/Engine.TextureLightProfile"), TEXT("TLP_"));

	// Animation
	Add(TEXT("/Script/Engine.AnimSequence"), TEXT("AS_"));
	Add(TEXT("/Script/Engine.AnimMontage"), TEXT("AM_"));
	Add(TEXT("/Script/Engine.AnimComposite"), TEXT("AC_"));
	Add(TEXT("/Script/Engine.BlendSpace"), TEXT("BS_"));
	Add(TEXT("/Script/Engine.AimOffsetBlendSpace"), TEXT("AO_"));
	Add(TEXT("/Script/Engine.AimOffsetBlendSpace1D"), TEXT("AO_"));
	Add(TEXT("/Script/Engine.AnimBlueprint"), TEXT("ABP_"));
	Add(TEXT("/Script/ControlRigDeveloper.ControlRigBlueprint"), TEXT("Rig_"));
	Add(TEXT("/Script/ControlRigDeveloper.ControlRigBlueprint"), TEXT("CR_")); // widely used, accepted as an alternative
	Add(TEXT("/Script/IKRig.IKRigDefinition"), TEXT("IK_"));
	Add(TEXT("/Script/IKRig.IKRetargeter"), TEXT("RTG_"));
	Add(TEXT("/Script/LevelSequence.LevelSequence"), TEXT("LS_"));

	// Blueprints
	Add(Blueprint, TEXT("BP_"));
	Add(Blueprint, TEXT("AC_"), TEXT(""), TEXT("/Script/Engine.ActorComponent"));
	Add(Blueprint, TEXT("BI_"), TEXT(""), TEXT("/Script/CoreUObject.Interface"));
	Add(Blueprint, TEXT("BPFL_"), TEXT(""), TEXT("/Script/Engine.BlueprintFunctionLibrary"));
	Add(TEXT("/Script/UMGEditor.WidgetBlueprint"), TEXT("WBP_"));
	Add(TEXT("/Script/Blutility.EditorUtilityWidgetBlueprint"), TEXT("EUW_"));
	Add(TEXT("/Script/Blutility.EditorUtilityBlueprint"), TEXT("EUB_"));
	Add(TEXT("/Script/Engine.UserDefinedEnum"), TEXT("E_"));
	Add(TEXT("/Script/Engine.UserDefinedStruct"), TEXT("F_"));
	Add(TEXT("/Script/CoreUObject.UserDefinedStruct"), TEXT("F_")); // the class moved out of Engine in newer 5.x versions

	// AI
	Add(Blueprint, TEXT("AIC_"), TEXT(""), TEXT("/Script/AIModule.AIController"));
	Add(Blueprint, TEXT("BTTask_"), TEXT(""), TEXT("/Script/AIModule.BTTask_BlueprintBase"));
	Add(Blueprint, TEXT("BTDecorator_"), TEXT(""), TEXT("/Script/AIModule.BTDecorator_BlueprintBase"));
	Add(Blueprint, TEXT("BTService_"), TEXT(""), TEXT("/Script/AIModule.BTService_BlueprintBase"));
	Add(TEXT("/Script/AIModule.BehaviorTree"), TEXT("BT_"));
	Add(TEXT("/Script/AIModule.BlackboardData"), TEXT("BB_"));
	Add(TEXT("/Script/AIModule.EnvQuery"), TEXT("EQS_"));

	// Gameplay Ability System
	Add(Blueprint, TEXT("GA_"), TEXT(""), TEXT("/Script/GameplayAbilities.GameplayAbility"));
	Add(Blueprint, TEXT("GE_"), TEXT(""), TEXT("/Script/GameplayAbilities.GameplayEffect"));
	Add(Blueprint, TEXT("GC_"), TEXT(""), TEXT("/Script/GameplayAbilities.GameplayCueNotify_Static"));
	Add(Blueprint, TEXT("GC_"), TEXT(""), TEXT("/Script/GameplayAbilities.GameplayCueNotify_Actor"));

	// Data and input
	Add(TEXT("/Script/Engine.DataTable"), TEXT("DT_"));
	Add(TEXT("/Script/Engine.CurveTable"), TEXT("CT_"));
	Add(TEXT("/Script/Engine.CurveBase"), TEXT("Curve_"));
	Add(TEXT("/Script/Engine.PrimaryDataAsset"), TEXT("DA_"));
	Add(TEXT("/Script/Engine.StringTable"), TEXT("ST_"));
	Add(TEXT("/Script/EnhancedInput.InputAction"), TEXT("IA_"));
	Add(TEXT("/Script/EnhancedInput.InputMappingContext"), TEXT("IMC_"));

	// Effects
	Add(TEXT("/Script/Niagara.NiagaraSystem"), TEXT("FXS_"));
	Add(TEXT("/Script/Niagara.NiagaraEmitter"), TEXT("FXE_"));
	Add(TEXT("/Script/Niagara.NiagaraScript"), TEXT("FXF_"));
	Add(TEXT("/Script/Engine.ParticleSystem"), TEXT("PS_"));

	// Audio
	Add(TEXT("/Script/Engine.SoundWave"), TEXT("A_"));
	Add(TEXT("/Script/Engine.SoundCue"), TEXT("A_"), TEXT("_Cue"));
	Add(TEXT("/Script/Engine.SoundAttenuation"), TEXT("ATT_"));
	Add(TEXT("/Script/Engine.SoundMix"), TEXT("Mix_"));
	Add(TEXT("/Script/Engine.ReverbEffect"), TEXT("Reverb_"));
	Add(TEXT("/Script/Engine.DialogueVoice"), TEXT("DV_"));
	Add(TEXT("/Script/Engine.DialogueWave"), TEXT("DW_"));
	Add(TEXT("/Script/MetasoundEngine.MetaSoundSource"), TEXT("MSS_"));

	// Media
	Add(TEXT("/Script/MediaAssets.MediaPlayer"), TEXT("MP_"));
	Add(TEXT("/Script/MediaAssets.MediaSource"), TEXT("MS_"));
	Add(TEXT("/Script/MediaAssets.MediaTexture"), TEXT("MT_"));
	Add(TEXT("/Script/MediaIOCore.MediaOutput"), TEXT("MO_"));
	Add(TEXT("/Script/MediaFrameworkUtilities.MediaProfile"), TEXT("MPR_"));

	// Foliage, landscape, 2D
	Add(TEXT("/Script/Foliage.FoliageType"), TEXT("FT_"));
	Add(TEXT("/Script/Landscape.LandscapeGrassType"), TEXT("LG_"));
	Add(TEXT("/Script/Landscape.LandscapeLayerInfoObject"), TEXT("LL_"));
	Add(TEXT("/Script/Paper2D.PaperSprite"), TEXT("SPR_"));
	Add(TEXT("/Script/Paper2D.PaperFlipbook"), TEXT("PFB_"));
	Add(TEXT("/Script/Paper2D.PaperTileMap"), TEXT("TM_"));
	Add(TEXT("/Script/Paper2D.PaperTileSet"), TEXT("TS_"));

	// UI and misc
	Add(TEXT("/Script/Engine.Font"), TEXT("Font_"));
	Add(TEXT("/Script/Engine.SlateBrushAsset"), TEXT("Brush_"));
	Add(TEXT("/Script/SlateCore.SlateWidgetStyleAsset"), TEXT("Style_"));
	Add(TEXT("/Script/Engine.ForceFeedbackEffect"), TEXT("FFE_"));
	Add(TEXT("/Script/Engine.TouchInterface"), TEXT("TI_"));
	Add(TEXT("/Script/OpenColorIO.OpenColorIOConfiguration"), TEXT("OCIO_"));
	Add(TEXT("/Script/LevelSnapshots.LevelSnapshot"), TEXT("SNAP_"));
	Add(TEXT("/Script/RemoteControl.RemoteControlPreset"), TEXT("RCP_"));

	return R;
}
