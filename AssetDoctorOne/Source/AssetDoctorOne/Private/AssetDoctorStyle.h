// Copyright Bullet.S. MIT License.
//
// The look of the panel and the rules page, taken from the prototype (docs/design/ui-v2.html): its accent colours and greys,
// and the few brushes and bits both pages draw with. Colours are written as the prototype's sRGB hex values and converted
// once, so the editor shows the same colour the prototype does (FLinearColor(0.37f, ...) would be read as linear and look pale).

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace AssetDoctorStyle
{
	/** A prototype colour (sRGB hex) as Slate wants it, with an optional opacity. */
	inline FLinearColor Hex(uint8 R, uint8 G, uint8 B, float Alpha = 1.f)
	{
		FLinearColor Color = FLinearColor::FromSRGBColor(FColor(R, G, B));
		Color.A = Alpha;
		return Color;
	}

	// The accents: --green, --orange, --red, --info, --blue.
	inline const FLinearColor& Green() { static const FLinearColor Color = Hex(0x5f, 0xd9, 0x7a); return Color; }
	inline const FLinearColor& Orange() { static const FLinearColor Color = Hex(0xff, 0x9a, 0x4d); return Color; }
	inline const FLinearColor& Red() { static const FLinearColor Color = Hex(0xff, 0x5f, 0x5f); return Color; }
	inline const FLinearColor& Info() { static const FLinearColor Color = Hex(0x6f, 0xb3, 0xff); return Color; }
	inline const FLinearColor& Accent() { static const FLinearColor Color = Hex(0x00, 0x70, 0xe0); return Color; }
	// Highlighted characters of a new name: light text on a tinted background.
	inline const FLinearColor& GreenText() { static const FLinearColor Color = Hex(0xb9, 0xf5, 0xc6); return Color; }
	inline const FLinearColor& OrangeText() { static const FLinearColor Color = Hex(0xff, 0xd0, 0xa8); return Color; }

	// The greys, as sRGB.
	const FColor GreyField(0x0f, 0x0f, 0x0f);    // chips and fields
	const FColor GreyTabs(0x1b, 0x1b, 0x1b);     // the page tab strip
	const FColor GreyRow(0x1f, 0x1f, 0x1f);      // list background
	const FColor GreyStrip(0x20, 0x20, 0x20);    // health header, bulk bar
	const FColor GreyRowHover(0x26, 0x26, 0x26);
	const FColor GreyRowLine(0x2a, 0x2a, 0x2a);  // between rows
	const FColor GreyHeader(0x2f, 0x2f, 0x2f);   // group headers, the active pill
	const FColor GreySelected(0x2f, 0x3b, 0x4a);
	const FColor GreyLine(0x3a, 0x3a, 0x3a);     // borders and separators
	const FColor GreyOutline(0x88, 0x88, 0x88);  // the outline of an active pill

	/** A flat colour fill. */
	inline const FSlateBrush* Flat(const FColor& Color)
	{
		static TMap<uint32, TUniquePtr<FSlateColorBrush>> Brushes;
		TUniquePtr<FSlateColorBrush>& Brush = Brushes.FindOrAdd(Color.DWColor());
		if (!Brush)
		{
			Brush = MakeUnique<FSlateColorBrush>(FLinearColor::FromSRGBColor(Color));
		}
		return Brush.Get();
	}

	/** A rounded box: fill, corner radius, and an outline when OutlineWidth > 0. Cached, so it can be returned every frame. */
	inline const FSlateBrush* Rounded(const FLinearColor& Fill, float Radius, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.f)
	{
		static TMap<FString, TUniquePtr<FSlateRoundedBoxBrush>> Brushes;
		const FString Key = FString::Printf(TEXT("%s|%.2f|%s|%.2f"), *Fill.ToString(), Radius, *Outline.ToString(), OutlineWidth);
		TUniquePtr<FSlateRoundedBoxBrush>& Brush = Brushes.FindOrAdd(Key);
		if (!Brush)
		{
			Brush = OutlineWidth > 0.f ? MakeUnique<FSlateRoundedBoxBrush>(Fill, Radius, Outline, OutlineWidth) : MakeUnique<FSlateRoundedBoxBrush>(Fill, Radius);
		}
		return Brush.Get();
	}

	/** A tinted pill behind a tag or a highlight: the accent at a low opacity. */
	inline const FSlateBrush* Pill(const FLinearColor& Accent, float Alpha, float Radius)
	{
		FLinearColor Fill = Accent;
		Fill.A = Alpha;
		return Rounded(Fill, Radius);
	}

	/** The prototype's .chip: darker than the panel, with a thin outline. */
	inline const FSlateBrush* ChipBrush()
	{
		return Rounded(FLinearColor::FromSRGBColor(GreyField), 10.f, FLinearColor::FromSRGBColor(GreyLine), 1.f);
	}

	inline const FSlateBrush* Nothing()
	{
		return FAppStyle::GetBrush("NoBorder");
	}

	/** A one pixel horizontal line. */
	inline TSharedRef<SWidget> Line(const FColor& Color)
	{
		return SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Flat(Color)) ];
	}

	/** The 8 px round severity dot. */
	inline TSharedRef<SWidget> Dot(const FLinearColor& Color)
	{
		return SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)[ SNew(SImage).Image(Rounded(Color, 4.f)) ];
	}

	/** A small tag: tinted pill, coloured text (prototype .tag). */
	inline TSharedRef<SWidget> Tag(const FText& Text, const FLinearColor& Color, const FText& ToolTip = FText::GetEmpty())
	{
		return SNew(SBorder)
			.BorderImage(Pill(Color, 0.15f, 3.f))
			.Padding(FMargin(6.f, 1.f))
			.ToolTipText(ToolTip)
			[
				SNew(STextBlock).Text(Text).ColorAndOpacity(Color).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			];
	}
}
