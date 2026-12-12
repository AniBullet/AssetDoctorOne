// Copyright Bullet.S. MIT License.
// Editor: Tools > Session Frontend > Automation > AssetDoctorOne.

#include "CoreMinimal.h"
#include "AssetDoctorText.h"
#include "Core/NamingTable.h"
#include "Misc/AutomationTest.h"
#include "Core/NameSolver.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAssetDoctorNameSolverTest, "AssetDoctorOne.Naming.NameSolver", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAssetDoctorNameSolverTest::RunTest(const FString& Parameters)
{
	using FCoreString = std::basic_string<TCHAR>;
	const std::vector<FCoreString> KnownPrefixes = { TEXT("S_"), TEXT("T_"), TEXT("SM_"), TEXT("SK_"), TEXT("SKEL_"), TEXT("M_"), TEXT("MI_"), TEXT("BP_"), TEXT("A_"), TEXT("E_") };
	const std::vector<FCoreString> KnownSuffixes = { TEXT("_Cue"), TEXT("_Inst") };

	auto RunCase = [&](const TCHAR* Name, const TCHAR* Prefix, const TCHAR* Suffix, bool bCompliant, const TCHAR* Suggested)
	{
		const std::vector<AssetDoctor::TRule<TCHAR>> Rules = { { TEXT("/Script/Test.Asset"), TEXT(""), Prefix, Suffix } };
		const AssetDoctor::TNameCheck<TCHAR> Result = AssetDoctor::CheckName<TCHAR>(Name, Rules, { 0 }, KnownPrefixes, KnownSuffixes);
		TestTrue(*FString::Printf(TEXT("%s compliant"), Name), Result.bCompliant == bCompliant);
		TestTrue(*FString::Printf(TEXT("%s suggested"), Name), FString(Result.Suggested.c_str()).Equals(Suggested, ESearchCase::CaseSensitive));
	};

	auto RunBodyCase = [&](const TCHAR* Name, const TCHAR* Prefix, const TCHAR* Suffix, const TCHAR* Suggested)
	{
		const std::vector<AssetDoctor::TRule<TCHAR>> Rules = { { TEXT("/Script/Test.Asset"), TEXT(""), Prefix, Suffix } };
		AssetDoctor::FBodyOptions Options;
		Options.bPascalCase = true;
		Options.bCleanSeparators = true;
		const AssetDoctor::TNameCheck<TCHAR> Result = AssetDoctor::CheckName<TCHAR>(Name, Rules, { 0 }, KnownPrefixes, KnownSuffixes, Options);
		TestTrue(*FString::Printf(TEXT("%s body"), Name), FString(Result.Suggested.c_str()).Equals(Suggested, ESearchCase::CaseSensitive));
	};

#define ADO_NAME_CASE(Name, Prefix, Suffix, bCompliant, Suggested) RunCase(TEXT(Name), TEXT(Prefix), TEXT(Suffix), bCompliant, TEXT(Suggested));
#define ADO_BODY_CASE(Name, Prefix, Suffix, Suggested) RunBodyCase(TEXT(Name), TEXT(Prefix), TEXT(Suffix), TEXT(Suggested));
#include "NameSolverCases.inl"
#undef ADO_NAME_CASE
#undef ADO_BODY_CASE

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAssetDoctorDefaultRulesTest, "AssetDoctorOne.Naming.DefaultRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAssetDoctorDefaultRulesTest::RunTest(const FString& Parameters)
{
	for (const std::vector<AssetDoctor::FNameRow>* Table : { &AssetDoctor::EpicNameRows(), &AssetDoctor::EpicAllarNameRows() })
	{
		TSet<FString> Seen;
		for (const AssetDoctor::FNameRow& Row : *Table)
		{
			const FString Class = AssetDoctor::FromUtf8(Row.AssetClass);
			const FString Parent = AssetDoctor::FromUtf8(Row.ParentClass);
			TestTrue(TEXT("Rule has an asset class"), !Class.IsEmpty());

			bool bDuplicate = false;
			Seen.Add(Class + TEXT("|") + Parent + TEXT("|") + AssetDoctor::FromUtf8(Row.Prefix) + TEXT("|") + AssetDoctor::FromUtf8(Row.Suffix), &bDuplicate);
			TestFalse(*FString::Printf(TEXT("Duplicate rule for %s"), *Class), bDuplicate);

			// Core engine classes must resolve; a typo here would silently disable the rule. Plugin classes may be absent.
			// UserDefinedStruct and ParticleSystem are listed under both modules because they moved between engine versions.
			if ((Class.StartsWith(TEXT("/Script/Engine.")) || Class.StartsWith(TEXT("/Script/CoreUObject.")))
				&& !Class.EndsWith(TEXT(".UserDefinedStruct")) && !Class.EndsWith(TEXT(".ParticleSystem")))
			{
				TestNotNull(*FString::Printf(TEXT("Class exists: %s"), *Class), FindObject<UClass>(nullptr, *Class));
			}
			if (Parent.StartsWith(TEXT("/Script/Engine.")) || Parent.StartsWith(TEXT("/Script/CoreUObject.")))
			{
				TestNotNull(*FString::Printf(TEXT("Parent class exists: %s"), *Parent), FindObject<UClass>(nullptr, *Parent));
			}
		}
	}
	return true;
}

#endif
