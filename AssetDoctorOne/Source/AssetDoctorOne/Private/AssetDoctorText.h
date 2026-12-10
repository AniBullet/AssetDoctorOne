// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"

namespace AssetDoctor
{
	/**
	 * UI text in the editor's current language: Chinese when the editor runs in Chinese, English otherwise.
	 * Two inline strings instead of LOCTEXT so the plugin ships both languages without compiled .locres files.
	 */
	inline FText Tr(const TCHAR* English, const TCHAR* Chinese)
	{
		const bool bChinese = FInternationalization::Get().GetCurrentLanguage()->GetName().StartsWith(TEXT("zh"));
		return FText::FromString(bChinese ? Chinese : English);
	}
}
