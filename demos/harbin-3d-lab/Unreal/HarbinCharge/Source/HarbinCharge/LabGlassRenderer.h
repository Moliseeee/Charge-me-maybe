#pragma once
#include "CoreMinimal.h"
#include "Rendering/RenderingCommon.h"

/** Immutable paint packet, transferred to the render thread before Slate draws. */
struct FLabGlassPaint {
    FVector4f Rect,Clip;
    FVector2f Pointer;
    float Scale=1,Hover=0,Press=0,Selected=0,Opacity=1;
    bool Panel=false,Refraction=true;
};
TSharedRef<ICustomSlateElement,ESPMode::ThreadSafe> MakeLabGlassDrawer();
void UpdateLabGlassDrawer(const TSharedRef<ICustomSlateElement,ESPMode::ThreadSafe>& Drawer,const FLabGlassPaint& Paint);
