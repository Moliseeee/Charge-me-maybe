#pragma once
#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "LabBackdropComponent.generated.h"

/** Flat cartographic background, never a delayed hardware-occlusion candidate. */
UCLASS()
class HARBINCHARGE_API ULabBackdropComponent : public UStaticMeshComponent {
    GENERATED_BODY()
public:
    virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
};
