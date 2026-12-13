#pragma once

#include "CoreMinimal.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "TextureResource.h"

namespace LBHudPaint
{
constexpr float ReferenceWidth = 1024.f;
constexpr float ReferenceHeight = 576.f;
inline const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(241, 236, 218));
inline const FLinearColor Amber = FLinearColor::FromSRGBColor(FColor(233, 196, 134));
inline const FLinearColor Urgent = FLinearColor::FromSRGBColor(FColor(255, 154, 134));

inline FLinearColor Color(uint32 RGB, float Opacity = 1.f)
{
    FLinearColor Result = FLinearColor::FromSRGBColor(FColor((RGB >> 16) & 255, (RGB >> 8) & 255, RGB & 255));
    Result.A = Opacity;
    return Result;
}

enum class EFont { Regular, Bold, Mono, Batang, Pixel };
enum class EAlign { Left, Center, Right };

inline TSharedPtr<const FCompositeFont> ReadInstalledFont(const TCHAR* Filename)
{
#if PLATFORM_WINDOWS
    const FString WindowsPath = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR"));
    const FString FontPath = WindowsPath / TEXT("Fonts") / Filename;
    if (!WindowsPath.IsEmpty() && FPaths::FileExists(FontPath))
    {
        return MakeShared<FStandaloneCompositeFont>(FName(Filename), FontPath, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    }
#endif
    return nullptr;
}

inline FSlateFontInfo HudFont(const UFont* Fallback, EFont Face, float PixelSize)
{
    // System faces stay on the user's machine. Packaged builds retain the game's Korean fallback.
    static const TSharedPtr<const FCompositeFont> Regular = ReadInstalledFont(TEXT("malgun.ttf"));
    static const TSharedPtr<const FCompositeFont> Bold = ReadInstalledFont(TEXT("malgunbd.ttf"));
    static const TSharedPtr<const FCompositeFont> Mono = []() {
        TSharedPtr<const FCompositeFont> Cascadia = ReadInstalledFont(TEXT("CascadiaMono.ttf"));
        return Cascadia ? Cascadia : ReadInstalledFont(TEXT("consola.ttf"));
    }();
    static const TSharedPtr<const FCompositeFont> Serif = ReadInstalledFont(TEXT("batang.ttc"));
    static const TSharedPtr<const FCompositeFont> Pixel = []() -> TSharedPtr<const FCompositeFont> {
        const FString File = FPaths::ProjectContentDir() / TEXT("LastBroadcast/Fonts/Galmuri11-Bold.ttf");
        if (!FPaths::FileExists(File)) return nullptr;
        return MakeShared<FStandaloneCompositeFont>(TEXT("Galmuri11Bold"), File, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    }();
    const TSharedPtr<const FCompositeFont>& Composite = Face == EFont::Pixel && Pixel ? Pixel
        : Face == EFont::Batang && Serif ? Serif
        : Face == EFont::Mono ? Mono : Face == EFont::Regular ? Regular : Bold;
    constexpr float PixelsToPoints = .75f;
    return Composite
        ? FSlateFontInfo(Composite.ToSharedRef(), PixelSize * PixelsToPoints)
        : FSlateFontInfo(Fallback, PixelSize * PixelsToPoints);
}

class FHudPainter
{
    UCanvas& Canvas;
    const UFont* Fallback;
    const TSharedRef<FSlateFontMeasure> FontMeasure;
    const TSharedRef<FSlateFontCache> FontCache;

public:
    FHudPainter(UCanvas& InCanvas, const UFont* InFallback, float MinWidth = ReferenceWidth, float MinHeight = ReferenceHeight)
        : Canvas(InCanvas), Fallback(InFallback),
          FontMeasure(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()),
          FontCache(FSlateApplication::Get().GetRenderer()->GetFontCache()),
          Scale(FMath::Min(Canvas.ClipX / MinWidth, Canvas.ClipY / MinHeight)),
          W(Canvas.ClipX / Scale), H(Canvas.ClipY / Scale)
    {
    }

    void Rect(float X, float Y, float Width, float Height, const FLinearColor& Tint) const
    {
        FCanvasTileItem Tile(FVector2D(X, Y) * Scale, FVector2D(Width, Height) * Scale, Tint);
        Tile.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Tile);
    }

    void BeveledRect(float X, float Y, float Width, float Height, const FLinearColor& Tint, float Corner = 1.f) const
    {
        Rect(X, Y + Corner, Width, Height - 2 * Corner, Tint);
        Rect(X + Corner, Y, Width - 2 * Corner, Corner, Tint);
        Rect(X + Corner, Y + Height - Corner, Width - 2 * Corner, Corner, Tint);
    }

    void Dot(float X, float Y, float Diameter, const FLinearColor& Tint, bool bGlow = false) const
    {
        if (bGlow)
        {
            Dot(X, Y, Diameter + 6, Tint.CopyWithNewOpacity(.07f));
            Dot(X, Y, Diameter + 2, Tint.CopyWithNewOpacity(.2f));
        }
        FCanvasNGonItem Circle(FVector2D(X, Y) * Scale, FVector2D(Diameter * Scale * .5f), 16, Tint);
        Circle.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Circle);
    }

    void Texture(const UTexture2D* Layer, const FVector2D& UVEnd) const
    {
        if (!Layer || !Layer->GetResource()) return;
        FCanvasTileItem Tile(FVector2D::ZeroVector, Layer->GetResource(), FVector2D(W, H) * Scale,
            FVector2D::ZeroVector, UVEnd, FLinearColor::White);
        Tile.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Tile);
    }

    void Line(float X0, float Y0, float X1, float Y1, float Weight, const FLinearColor& Tint) const
    {
        FCanvasLineItem Stroke(FVector2D(X0, Y0) * Scale, FVector2D(X1, Y1) * Scale);
        Stroke.LineThickness = FMath::Max(1.f, Weight * Scale);
        Stroke.SetColor(Tint);
        Canvas.DrawItem(Stroke);
    }

    float Width(const FString& Value, float Size, EFont Face = EFont::Regular, float HorizontalScale = 1.f) const
    {
        return FontMeasure->Measure(FStringView(Value), HudFont(Fallback, Face, Size * Scale)).X * HorizontalScale / Scale;
    }

    void Text(const FString& Value, float X, float CenterY, float Size, const FLinearColor& Tint,
        EFont Face = EFont::Regular, EAlign Align = EAlign::Left, bool bShadow = false, float HorizontalScale = 1.f) const
    {
        if (Value.IsEmpty()) return;
        const FSlateFontInfo Font = HudFont(Fallback, Face, Size * Scale);
        const FShapedGlyphSequenceRef Glyphs = FontCache->ShapeUnidirectionalText(
            Value, Font, 1.f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
        FCanvasShapedTextItem Item(FVector2D(X, CenterY) * Scale, Glyphs, Tint);
        Item.Scale.X = HorizontalScale;
        Item.Position.Y -= Glyphs->GetMaxTextHeight() * .5f;
        if (Align == EAlign::Center) Item.Position.X -= Glyphs->GetMeasuredWidth() * HorizontalScale * .5f;
        if (Align == EAlign::Right) Item.Position.X -= Glyphs->GetMeasuredWidth() * HorizontalScale;
        Item.Position.X = FMath::RoundToFloat(Item.Position.X);
        Item.Position.Y = FMath::RoundToFloat(Item.Position.Y);
        if (bShadow) Item.EnableShadow(Color(0x0b0c08, .88f), FVector2D(Scale, 2.f * Scale));
        Canvas.DrawItem(Item);
    }

    const float Scale;
    const float W;
    const float H;

};

inline UTexture2D* MakeOverlay(int32 Width, int32 Height, TArrayView<const FColor> Pixels, TextureFilter Filter, bool bRepeat)
{
    const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Pixels.GetData()),
        static_cast<int64>(Pixels.Num()) * sizeof(FColor));
    UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8, NAME_None, Bytes);
    if (Texture)
    {
        Texture->AddressX = TA_Clamp;
        Texture->AddressY = bRepeat ? TA_Wrap : TA_Clamp;
        Texture->Filter = Filter;
        Texture->SRGB = true;
        Texture->UpdateResource();
    }
    return Texture;
}
}
