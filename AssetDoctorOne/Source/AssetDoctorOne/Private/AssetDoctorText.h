// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Core/Standards.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"

#include <string>

namespace AssetDoctor
{
	/**
	 * UI text in the editor's current language: Chinese when the editor runs in Chinese, English otherwise.
	 * Two inline strings instead of LOCTEXT so the plugin ships both languages without compiled .locres files.
	 */
	inline bool IsChinese()
	{
		return FInternationalization::Get().GetCurrentLanguage()->GetName().StartsWith(TEXT("zh"));
	}

	inline FText Tr(const TCHAR* English, const TCHAR* Chinese)
	{
		return FText::FromString(IsChinese() ? Chinese : English);
	}

	/** Core code speaks UTF-8 std::string. */
	inline std::string ToUtf8(const FString& In)
	{
		return std::string(TCHAR_TO_UTF8(*In));
	}

	inline FString FromUtf8(const std::string& In)
	{
		return FString(UTF8_TO_TCHAR(In.c_str()));
	}

	/** The same for a text from the standard descriptions (UTF-8 literals). */
	inline FText Tr(const FLabel& Label)
	{
		return Tr(*FString(UTF8_TO_TCHAR(Label.En)), *FString(UTF8_TO_TCHAR(Label.Zh)));
	}
}
