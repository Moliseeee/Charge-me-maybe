#pragma once
#include "CoreMinimal.h"
class SWidget;
class UWorld;
TSharedRef<SWidget> MakeLabInterface(UWorld* World);
// Opt-in packaged acceptance exercises the real Slate hit path and handlers.
bool ClickLabInterface(UWorld* World,const FString& Key);
bool HoverLabInterface(UWorld* World,const FString& Key);
bool DragLabInterface(UWorld* World,const FString& Key,float Normalized);
