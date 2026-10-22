#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Dom/JsonObject.h"
#include "LabStationInterior.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

struct FLabInteriorBay {
    FString Id, Label, Kind;
    FVector Center=FVector::ZeroVector;
    FVector Charger=FVector::ZeroVector;
    float Facing=90.f;
    float PowerKW=30.f;
    int32 Connectors=1;
    UMaterialInstanceDynamic* LampMaterial=nullptr;
    UTextRenderComponent* ScreenText=nullptr;
    UPrimitiveComponent* ConnectedCable=nullptr;
    USceneComponent* ConnectedGun=nullptr;
    USceneComponent* DockedGun=nullptr;
    TArray<UPrimitiveComponent*> RestingCables;
    bool Connected=false;
};

struct FLabInteriorSession {
    FString Id, BayId;
    TSharedPtr<FJsonObject> Record;
    bool WaitingOnly=false;
    float Arrive=0.f, Enter=0.f, ChargeStart=0.f, ChargeEnd=0.f, Depart=0.f, Exit=0.f;
    float InitialKWh=0.f, BatteryKWh=60.f, DeliveredKWh=0.f, PowerKW=0.f;
    FLinearColor Color=FLinearColor(.65f,.72f,.8f);
};

struct FLabInteriorVehicle {
    FString Id;
    USceneComponent* Root=nullptr;
    UPrimitiveComponent* PickingSurface=nullptr;
    UMaterialInstanceDynamic* BodyMaterial=nullptr;
    TArray<UPrimitiveComponent*> Parts;
    bool Visible=false;
};

/** Object labels and screen-picking targets derived from the actual scene. */
struct FLabInteriorMarker {
    FString Key, Id, Label;
    bool Vehicle=false;
    FVector Anchor=FVector::ZeroVector;
    FVector HitPoint=FVector::ZeroVector;
};
struct FLabRevealInstance { UInstancedStaticMeshComponent* Mesh=nullptr; int32 Index=0; FTransform Transform; };
struct FLabEquipmentGroup { TArray<USceneComponent*> Parts; TArray<bool> Visible; TArray<FLabRevealInstance> Instances; };

/** A centimetre-scale station scene; the owner controls its camera and time. */
UCLASS()
class HARBINCHARGE_API ALabStationInterior : public AActor {
    GENERATED_BODY()
public:
    ALabStationInterior();
    /** Preserve the caller's location/yaw; all station geometry remains in cm. */
    void Configure(TSharedPtr<FJsonObject> Station);
    /** Placement translation is the WORLD footprint centre at ground level. */
    void Configure(TSharedPtr<FJsonObject> Station,const FTransform& Placement,bool Embedded=true);
    void UpdateSimulation(float Minute);
    FVector OverviewFocus() const;
    FVector EntryFocus() const;
    float EntryDistance() const;
    /** Local ground-plane centre and half extents, including the outer kerbs. */
    FVector FootprintCenter() const;
    FVector2D FootprintExtent() const;
    bool IsEmbedded() const { return EmbeddedMode; }
    FVector QueueFocus() const;
    FVector BayFocus(const FString& Id) const;
    FVector ChargerFocus(const FString& Id) const;
    FVector VehicleFocus(const FString& Id) const;
    /** World-space markers; hidden or unassigned vehicle slots are excluded. */
    TArray<FLabInteriorMarker> ObjectMarkers() const;
    void SetCanopyVisible(bool Visible);
    void SetSelection(const FString& Selection);
    void SetEquipmentReveal(int32 Count);
    int32 EquipmentVisible()const{return RevealedEquipment;}
    TSharedPtr<FJsonObject> EquipmentEvidence()const;
    TSharedPtr<FJsonObject> MotionEvidence()const;

private:
    bool VisualMotion=false;
    float VisualMinute=0;
    UPROPERTY() UInstancedStaticMeshComponent* VisualSOCBars=nullptr;
    TMap<FString,FVector> VisualGunBase;
    mutable TSharedPtr<FJsonObject> VisualMotionAudit;
    FVector VisualQueuePoint(const FLabInteriorSession& Session,float Minute)const;
    FTransform VisualVehiclePose(const FLabInteriorSession& Session,float Minute)const;
    FString VisualVehicleStage(const FLabInteriorSession& Session,float Minute)const;
    void UpdateVisualSimulation(float Minute);
    static constexpr int32 MaxBays=32;
    static constexpr int32 MaxVehicles=48;
    UPROPERTY() TArray<USceneComponent*> OwnedComponents;
    UPROPERTY() TArray<UMaterialInstanceDynamic*> Materials;
    UPROPERTY() UStaticMesh* Cube=nullptr;
    UPROPERTY() UStaticMesh* Cylinder=nullptr;
    UPROPERTY() UStaticMesh* Sphere=nullptr;
    UPROPERTY() UMaterialInterface* BaseMaterial=nullptr;
    UPROPERTY() UMaterialInterface* GroundMaterial=nullptr;
    TMap<FString,UInstancedStaticMeshComponent*> Batches;
    TMap<FString,UMaterialInstanceDynamic*> MaterialCache;
    TArray<USceneComponent*> CanopyComponents;
    TArray<FLabInteriorBay> Bays;
    TSharedPtr<FJsonObject> StationData;
    TArray<FLabInteriorSession> Sessions;
    TArray<FLabInteriorVehicle> Vehicles;
    TArray<FVector> QueuePositions;
    UTextRenderComponent* OverflowLabel=nullptr;
    UInstancedStaticMeshComponent* SelectionOutline=nullptr;
    FString Selected;
    float BayWidth=280.f, BayLength=540.f, AisleWidth=600.f;
    float SiteWidth=4600.f, SiteDepth=3300.f, AccessCorridor=1500.f;
    float SiteCenterY=-250.f;
    bool SingleBank=true;
    bool PairedCabinets=false;
    int32 RevealedEquipment=-1;
    TArray<FLabEquipmentGroup> EquipmentGroups;
    void BuildPairedBay(FLabInteriorBay& Bay,int32 Index);
    bool EmbeddedMode=true;
    bool CanopyVisible=true;
    int32 Serial=0;

    void ClearScene();
    void BuildGround(int32 Columns,int32 QueueCapacity);
    void BuildBay(FLabInteriorBay& Bay, int32 Index);
    void BuildCanopy(int32 Columns);
    void BuildVehicle(int32 Slot);
    void ReadSessions(const TSharedPtr<FJsonObject>& Station);
    int32 FindBay(const FString& Id) const;
    FName NextName(const TCHAR* Prefix);
    UMaterialInstanceDynamic* Material(const FString& Key,FLinearColor Color);
    UInstancedStaticMeshComponent* Batch(const FString& Key,UStaticMesh* Mesh,FLinearColor Color,bool Canopy=false);
    void StaticBox(const FString& Key,FVector Position,FVector Size,FLinearColor Color,FRotator Rotation=FRotator::ZeroRotator,bool Canopy=false);
    void StaticCylinder(const FString& Key,FVector Start,FVector End,float Radius,FLinearColor Color,bool Canopy=false);
    UStaticMeshComponent* Part(USceneComponent* Parent,UStaticMesh* Mesh,FVector Position,FVector Size,FLinearColor Color,const FString& Tag=FString(),FRotator Rotation=FRotator::ZeroRotator,UMaterialInstanceDynamic* Override=nullptr,const FString& MaterialKey=FString());
    UProceduralMeshComponent* RoundedBox(USceneComponent* Parent,const FString& Key,FVector Position,FVector Size,float Radius,FLinearColor Color,const FString& Tag=FString(),FRotator Rotation=FRotator::ZeroRotator);
    USceneComponent* Gun(FVector Position,FRotator Rotation,const FString& Tag);
    UTextRenderComponent* Label(const FString& Text,FVector Position,FRotator Rotation,float Size,FColor Color);
    UProceduralMeshComponent* Cable(FVector Start,FVector End,FVector StartTangent,FVector EndTangent,float Radius);
    void Arrow(FVector Position,float Yaw,FLinearColor Color);
    void SetBayState(FLabInteriorBay& Bay,const FString& State,float SOC,float PowerKW);
    void PlaceVehicle(FLabInteriorVehicle& Vehicle,const FLabInteriorSession& Session,float Minute,int32 QueueSlot);
    void UpdateSelectionFrame();
};
