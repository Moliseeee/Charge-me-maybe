#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

// The native labels, station screens and statistics all consume these exact
// event segments. Half-open intervals match the continuous backend engine.
inline double LabVehiclePower(const TSharedPtr<FJsonObject>& Row,double Minute){
    if(!Row)return 0;
    const TArray<TSharedPtr<FJsonValue>>* Segments=nullptr;
    if(Row->TryGetArrayField(TEXT("segments"),Segments)){
        for(const auto& V:*Segments){const auto&A=V->AsArray();if(A.Num()>=5&&Minute>=A[0]->AsNumber()&&Minute<A[1]->AsNumber())return A[2]->AsNumber();}
        return 0;
    }
    return Minute>=Row->GetNumberField(TEXT("start_min"))&&Minute<Row->GetNumberField(TEXT("end_min"))?Row->GetNumberField(TEXT("power_kw")):0;
}
inline double LabVehicleEnergy(const TSharedPtr<FJsonObject>& Row,double Minute){
    if(!Row)return 0;
    const TArray<TSharedPtr<FJsonValue>>* Segments=nullptr;
    if(Row->TryGetArrayField(TEXT("segments"),Segments)){
        double Energy=Row->GetNumberField(TEXT("initial_kwh"));
        for(const auto& V:*Segments){const auto&A=V->AsArray();if(A.Num()<5)continue;double Start=A[0]->AsNumber(),End=A[1]->AsNumber();
            if(Minute<Start)break;
            const double T=FMath::Clamp((Minute-Start)/FMath::Max(1.e-9,End-Start),0.,1.);
            Energy=(A[3]->AsNumber()+(A[4]->AsNumber()-A[3]->AsNumber())*T)*Row->GetNumberField(TEXT("battery_kwh"));
            if(Minute<End)break;
        }
        return Energy;
    }
    const double Start=Row->GetNumberField(TEXT("start_min")),End=Row->GetNumberField(TEXT("end_min"));
    return Row->GetNumberField(TEXT("initial_kwh"))+Row->GetNumberField(TEXT("delivered_kwh"))*(End>Start?FMath::Clamp((Minute-Start)/(End-Start),0.,1.):(Minute>=End?1.:0.));
}
inline bool LabVehicleUnserved(const TSharedPtr<FJsonObject>& Row){bool V=false;return Row&&Row->TryGetBoolField(TEXT("unserved"),V)&&V;}

inline bool LabVehicleCompleted(const TSharedPtr<FJsonObject>& Row){FString Outcome;return !Row->TryGetStringField(TEXT("outcome"),Outcome)||Outcome==TEXT("completed");}
