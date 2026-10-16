#pragma once
#include "CoreMinimal.h"

// Presentation only. Scenario keys, source identifiers and simulation state
// remain in their original form when the user changes language.
void LoadLabLanguage();
void ToggleLabLanguage();
bool LabEnglish();
FString LabTranslate(const FString& Source);
bool LabHasChinese(const FString& Text);
