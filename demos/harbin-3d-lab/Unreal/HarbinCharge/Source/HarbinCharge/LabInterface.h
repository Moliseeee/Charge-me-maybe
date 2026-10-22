#pragma once
#include "CoreMinimal.h"
class SWidget;
class UWorld;
TSharedRef<SWidget> MakeLabInterface(UWorld* World);
// Opt-in packaged acceptance exercises the real Slate hit path and handlers.
bool ClickLabInterface(UWorld* World,const FString& Key);
bool HoverLabInterface(UWorld* World,const FString& Key);
bool DragLabInterface(UWorld* World,const FString& Key,float Normalized);
bool ClickPlanningInterface(UWorld* World,const FString& Key);
bool ClickFiveInterface(UWorld* World,int32 Step);
bool ClickExploreInterface(UWorld* World,const FString& Key);
bool ClickVisualInterface(UWorld* World,const FString& Key);
bool DragPlanningInterface(UWorld* World,float Normalized);
