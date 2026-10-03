#include "LabWorld.h"
#include "LabInterface.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"

void ALabHUD::BeginPlay() {
    Super::BeginPlay();
    if(GetWorld()->GetGameViewport()) {
        Interface=MakeLabInterface(GetWorld());
        GetWorld()->GetGameViewport()->AddViewportWidgetContent(Interface.ToSharedRef(),20);
    }
}
void ALabHUD::EndPlay(const EEndPlayReason::Type Reason) {
    if(Interface.IsValid() && GetWorld()->GetGameViewport())
        GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Interface.ToSharedRef());
    Interface.Reset();
    Super::EndPlay(Reason);
}
void ALabHUD::DrawHUD() { Super::DrawHUD(); }
void ALabHUD::NotifyHitBoxClick(FName Name) { Super::NotifyHitBoxClick(Name); }
