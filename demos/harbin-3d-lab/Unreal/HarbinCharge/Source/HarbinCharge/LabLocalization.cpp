#include "LabLocalization.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace {
bool English=false;
struct FTranslation { FString Source,Target; };
TMap<TCHAR,TArray<FTranslation>> Phrases;
TMap<FString,FString> Cache;
}
bool LabEnglish(){return English;}
bool LabHasChinese(const FString& Text){for(TCHAR C:Text)if(C>=0x3400&&C<=0x9fff)return true;return false;}
void LoadLabLanguage(){
    FString Language;GConfig->GetString(TEXT("LabInterface"),TEXT("Language"),Language,GGameUserSettingsIni);English=Language==TEXT("en");
    if(!Phrases.IsEmpty())return;
    FString Data;TSharedPtr<FJsonObject> Root;
    if(!FFileHelper::LoadFileToString(Data,*(FPaths::ProjectContentDir()/TEXT("Localization/en.json")))||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),Root)||!Root){
        UE_LOG(LogTemp,Error,TEXT("UI translation catalog missing or invalid"));return;
    }
    for(const auto& Pair:Root->Values)if(!Pair.Key.IsEmpty())Phrases.FindOrAdd(Pair.Key[0]).Add({Pair.Key,Pair.Value->AsString()});
    // Longest phrase wins; single-character units cannot alter longer labels.
    for(auto& Bucket:Phrases)Bucket.Value.Sort([](const FTranslation&A,const FTranslation&B){return A.Source.Len()>B.Source.Len();});
}
void ToggleLabLanguage(){
    English=!English;GConfig->SetString(TEXT("LabInterface"),TEXT("Language"),English?TEXT("en"):TEXT("zh"),GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
}
FString LabTranslate(const FString& Source){
    if(!English||!LabHasChinese(Source))return Source;
    if(const auto* Found=Cache.Find(Source))return *Found;
    FString Result;Result.Reserve(Source.Len()*2);
    for(int32 Position=0;Position<Source.Len();){
        bool Matched=false;
        if(const auto* Bucket=Phrases.Find(Source[Position]))for(const auto& Pair:*Bucket){
            if(Source.Len()-Position>=Pair.Source.Len()&&FCString::Strncmp(*Source+Position,*Pair.Source,Pair.Source.Len())==0){Result+=Pair.Target;Position+=Pair.Source.Len();Matched=true;break;}
        }
        if(!Matched)Result+=Source[Position++];
    }
    // Replay values change continuously. Keep the presentation cache bounded.
    if(Cache.Num()>=4096)Cache.Reset();Cache.Add(Source,Result);return Result;
}
