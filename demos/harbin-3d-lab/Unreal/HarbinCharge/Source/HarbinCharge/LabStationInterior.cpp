#include "LabStationInterior.h"
#include "LabEvent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Algo/Reverse.h"

namespace {
const FLinearColor Concrete(.55f,.59f,.62f);
const FLinearColor Asphalt(.21f,.25f,.28f);
const FLinearColor White(.87f,.89f,.88f);
const FLinearColor Steel(.42f,.49f,.54f);
const FLinearColor Blue(.12f,.42f,.66f);
const FLinearColor Rubber(.045f,.055f,.065f);
const FLinearColor Glass(.11f,.24f,.31f);
const FLinearColor Yellow(.95f,.66f,.13f);

float Number(const TSharedPtr<FJsonObject>& Object,const TCHAR* Key,float Fallback) {
    double Value=Fallback;
    if(Object.IsValid()) Object->TryGetNumberField(Key,Value);
    return FMath::IsFinite(Value)?float(Value):Fallback;
}
FString String(const TSharedPtr<FJsonObject>& Object,const TCHAR* Key,const FString& Fallback=FString()) {
    FString Value;
    return Object.IsValid() && Object->TryGetStringField(Key,Value)?Value:Fallback;
}
const TArray<TSharedPtr<FJsonValue>>* Array(const TSharedPtr<FJsonObject>& Object,const TCHAR* Key) {
    const TArray<TSharedPtr<FJsonValue>>* Result=nullptr;
    if(Object.IsValid()) Object->TryGetArrayField(Key,Result);
    return Result;
}
FVector FollowPath(const TArray<FVector>& Points,float Alpha,FRotator& Rotation) {
    if(Points.Num()<2) return Points.Num()?Points[0]:FVector::ZeroVector;
    float Total=0.f;
    for(int32 I=1;I<Points.Num();++I) Total+=FVector::Distance(Points[I-1],Points[I]);
    float Remaining=FMath::Clamp(Alpha,0.f,1.f)*Total;
    for(int32 I=1;I<Points.Num();++I) {
        const FVector Delta=Points[I]-Points[I-1];
        const float Length=Delta.Size();
        if(Remaining<=Length || I==Points.Num()-1) {
            if(Length>1.f) Rotation=Delta.Rotation();
            return FMath::Lerp(Points[I-1],Points[I],FMath::Clamp(Remaining/FMath::Max(1.f,Length),0.f,1.f));
        }
        Remaining-=Length;
    }
    return Points.Last();
}
void GunVisibility(USceneComponent* Root,bool Visible) {
    if(!Root) return;
    Root->SetVisibility(Visible,true);
    TArray<USceneComponent*> Children;
    Root->GetChildrenComponents(true,Children);
    for(auto* Child:Children) if(auto* Mesh=Cast<UPrimitiveComponent>(Child)) Mesh->SetCollisionEnabled(Visible?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
}
}

ALabStationInterior::ALabStationInterior() {
    PrimaryActorTick.bCanEverTick=false;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("InteriorRoot"));
    RootComponent->SetMobility(EComponentMobility::Movable);
}

FName ALabStationInterior::NextName(const TCHAR* Prefix) {
    return FName(*FString::Printf(TEXT("%s_%d"),Prefix,++Serial));
}

UMaterialInstanceDynamic* ALabStationInterior::Material(const FString& Key,FLinearColor Color) {
    if(auto* Found=MaterialCache.Find(Key)) return *Found;
    const FString Semantic=Key.ToLower();
    const bool Ground=Semantic.Contains(TEXT("pavement")) || Semantic.Contains(TEXT("asphalt")) || Semantic.Contains(TEXT("paver")) || Semantic.Contains(TEXT("foundation")) || Semantic.Contains(TEXT("concrete"));
    UMaterialInterface* Parent=Ground && GroundMaterial?GroundMaterial:BaseMaterial;
    if(!Parent) return nullptr;
    auto* Result=UMaterialInstanceDynamic::Create(Parent,this);
    float Roughness=.58f, Metallic=.02f, Glow=0.f;
    if(Semantic.Contains(TEXT("glass")) || Semantic.Contains(TEXT("screen"))) { Roughness=.18f; Metallic=.08f; }
    if(Semantic.Contains(TEXT("metal")) || Semantic.Contains(TEXT("steel")) || Semantic.Contains(TEXT("chrome")) || Semantic.Contains(TEXT("bollard")) || Semantic.Contains(TEXT("canopy"))) { Roughness=.38f; Metallic=.72f; }
    if(Semantic.Contains(TEXT("body")) || Semantic.Contains(TEXT("paint")) || Semantic.Contains(TEXT("casing"))) { Roughness=.30f; Metallic=.24f; }
    if((Semantic.Contains(TEXT("lamp")) || Semantic.Contains(TEXT("light_lens"))) && !Semantic.Contains(TEXT("metal")) && !Semantic.Contains(TEXT("casing"))) { Roughness=.24f; Metallic=.05f; Glow=.025f; }
    if(Semantic.Contains(TEXT("rubber")) || Semantic.Contains(TEXT("cable"))) { Roughness=.88f; Metallic=0.f; Glow=0.f; }
    if(Ground) { Roughness=.92f; Metallic=0.f; Glow=0.f; }
    Result->SetVectorParameterValue(TEXT("Tint"),Color);
    Result->SetScalarParameterValue(TEXT("Roughness"),Roughness);
    Result->SetScalarParameterValue(TEXT("Metallic"),Metallic);
    Result->SetScalarParameterValue(TEXT("Glow"),Glow);
    if(Ground) Result->SetScalarParameterValue(TEXT("GrainAmount"),.35f);
    Materials.Add(Result);
    MaterialCache.Add(Key,Result);
    return Result;
}

UInstancedStaticMeshComponent* ALabStationInterior::Batch(const FString& Key,UStaticMesh* Mesh,FLinearColor Color,bool Canopy) {
    if(auto* Found=Batches.Find(Key)) return *Found;
    auto* Result=NewObject<UInstancedStaticMeshComponent>(this,NextName(TEXT("InteriorBatch")));
    Result->SetupAttachment(RootComponent);
    Result->SetMobility(EComponentMobility::Movable);
    Result->SetStaticMesh(Mesh);
    if(auto* Mat=Material(Key,Color)) Result->SetMaterial(0,Mat);
    Result->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Result->SetGenerateOverlapEvents(false);
    Result->SetCastShadow(true);
    Result->RegisterComponent();
    AddInstanceComponent(Result);
    OwnedComponents.Add(Result);
    Batches.Add(Key,Result);
    if(Canopy) {
        CanopyComponents.Add(Result);
        Result->ComponentTags.Add(TEXT("interior:canopy"));
    }
    return Result;
}

void ALabStationInterior::StaticBox(const FString& Key,FVector Position,FVector Size,FLinearColor Color,FRotator Rotation,bool Canopy) {
    Batch(Key,Cube,Color,Canopy)->AddInstance(FTransform(Rotation,Position,Size/100.f));
}

void ALabStationInterior::StaticCylinder(const FString& Key,FVector Start,FVector End,float Radius,FLinearColor Color,bool Canopy) {
    const FVector Delta=End-Start;
    const FQuat Rotation=FQuat::FindBetweenNormals(FVector::UpVector,Delta.GetSafeNormal());
    Batch(Key,Cylinder,Color,Canopy)->AddInstance(FTransform(Rotation,(Start+End)*.5f,FVector(Radius/50.f,Radius/50.f,Delta.Size()/100.f)));
}

UStaticMeshComponent* ALabStationInterior::Part(USceneComponent* Parent,UStaticMesh* Mesh,FVector Position,FVector Size,FLinearColor Color,const FString& Tag,FRotator Rotation,UMaterialInstanceDynamic* Override,const FString& MaterialKey) {
    auto* Result=NewObject<UStaticMeshComponent>(this,NextName(TEXT("InteriorPart")));
    Result->SetupAttachment(Parent);
    Result->SetMobility(EComponentMobility::Movable);
    Result->SetStaticMesh(Mesh);
    const FString ColorKey=MaterialKey.IsEmpty()?FString::Printf(TEXT("part_%s"),*Color.ToString()):MaterialKey;
    if(auto* Mat=Override?Override:Material(ColorKey,Color)) Result->SetMaterial(0,Mat);
    Result->SetRelativeLocation(Position);
    Result->SetRelativeRotation(Rotation);
    Result->SetRelativeScale3D(Size/100.f);
    Result->SetGenerateOverlapEvents(false);
    Result->SetCollisionEnabled(Tag.IsEmpty()?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
    Result->SetCollisionResponseToAllChannels(ECR_Ignore);
    if(!Tag.IsEmpty()) {
        Result->ComponentTags.Add(FName(*Tag));
        Result->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    }
    Result->RegisterComponent();
    AddInstanceComponent(Result);
    OwnedComponents.Add(Result);
    return Result;
}

UProceduralMeshComponent* ALabStationInterior::RoundedBox(USceneComponent* Parent,const FString& Key,FVector Position,FVector Size,float Radius,FLinearColor Color,const FString& Tag,FRotator Rotation) {
    // Four rounded rectangular rings form one continuous casing with rolled
    // edges. Detail panels sit on it; they do not replace the main silhouette.
    const FVector Half=Size*.5f;
    const float R=FMath::Clamp(Radius,.1f,FMath::Min3(float(Half.X),float(Half.Y),float(Half.Z))*.8f);
    TArray<FVector> Rings,Vertices,Normals;
    TArray<FVector2D> UV;
    TArray<int32> Triangles;
    TArray<FProcMeshTangent> Tangents;
    constexpr int32 Points=20;
    for(int32 Ring=0;Ring<4;++Ring) {
        const bool Cap=Ring==0 || Ring==3;
        const float Inset=Cap?R*.45f:0.f;
        const float Corner=R-Inset;
        const float Z=Ring==0?-Half.Z:Ring==1?-Half.Z+R:Ring==2?Half.Z-R:Half.Z;
        for(int32 CornerIndex=0;CornerIndex<4;++CornerIndex) {
            const float SX=CornerIndex==0 || CornerIndex==3?1.f:-1.f;
            const float SY=CornerIndex<2?1.f:-1.f;
            const FVector Center(SX*(Half.X-R),SY*(Half.Y-R),Z);
            for(int32 Step=0;Step<5;++Step) {
                const float Angle=FMath::DegreesToRadians(float(CornerIndex*90+Step*22.5f));
                Rings.Add(Center+FVector(FMath::Cos(Angle)*Corner,FMath::Sin(Angle)*Corner,0));
            }
        }
    }
    auto Face=[&](TArray<FVector> FacePoints) {
        FVector Normal=FVector::CrossProduct(FacePoints[1]-FacePoints[0],FacePoints[2]-FacePoints[0]).GetSafeNormal();
        FVector Center=FVector::ZeroVector;
        for(const FVector& P:FacePoints) Center+=P;
        if(FVector::DotProduct(Normal,Center)<0.f) { Algo::Reverse(FacePoints); Normal=-Normal; }
        const FVector Tangent=(FacePoints[1]-FacePoints[0]).GetSafeNormal();
        const int32 First=Vertices.Num();
        for(int32 I=0;I<FacePoints.Num();++I) {
            Vertices.Add(FacePoints[I]); Normals.Add(Normal);
            UV.Add(FVector2D(I==1 || I==2?1.f:0.f,I>=2?1.f:0.f));
            Tangents.Add(FProcMeshTangent(Tangent,false));
        }
        // Unreal's procedural sections use clockwise front faces. The supplied
        // normals remain outward while the index order uses C-A cross B-A.
        for(int32 I=1;I+1<FacePoints.Num();++I) Triangles.Append({First,First+I+1,First+I});
    };
    for(int32 Ring=0;Ring<3;++Ring) for(int32 I=0;I<Points;++I) {
        const int32 Next=(I+1)%Points;
        Face({Rings[Ring*Points+I],Rings[Ring*Points+Next],Rings[(Ring+1)*Points+Next],Rings[(Ring+1)*Points+I]});
    }
    TArray<FVector> Cap;
    for(int32 I=0;I<Points;++I) Cap.Add(Rings[I]);
    Face(Cap); Cap.Reset();
    for(int32 I=0;I<Points;++I) Cap.Add(Rings[3*Points+I]);
    Face(Cap);
    auto* Result=NewObject<UProceduralMeshComponent>(this,NextName(TEXT("InteriorCasing")));
    Result->SetupAttachment(Parent);
    Result->SetMobility(EComponentMobility::Movable);
    Result->bUseAsyncCooking=true;
    Result->bUseComplexAsSimpleCollision=true;
    Result->CreateMeshSection_LinearColor(0,Vertices,Triangles,Normals,UV,TArray<FLinearColor>(),Tangents,!Tag.IsEmpty());
    Result->SetMaterial(0,Material(Key,Color));
    Result->SetRelativeLocationAndRotation(Position,Rotation);
    Result->SetCollisionEnabled(Tag.IsEmpty()?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
    Result->SetCollisionResponseToAllChannels(ECR_Ignore);
    Result->SetGenerateOverlapEvents(false);
    if(!Tag.IsEmpty()) { Result->ComponentTags.Add(FName(*Tag)); Result->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); }
    Result->RegisterComponent(); AddInstanceComponent(Result); OwnedComponents.Add(Result);
    return Result;
}

USceneComponent* ALabStationInterior::Gun(FVector Position,FRotator Rotation,const FString& Tag) {
    auto* Result=NewObject<USceneComponent>(this,NextName(TEXT("InteriorGun")));
    Result->SetupAttachment(RootComponent); Result->SetMobility(EComponentMobility::Movable);
    Result->SetRelativeLocationAndRotation(Position,Rotation);
    Result->RegisterComponent(); AddInstanceComponent(Result); OwnedComponents.Add(Result);
    // Local +X points into the socket. A rounded handle, trigger and separate
    // nozzle collar remain visible both on the holster and on the car port.
    RoundedBox(Result,TEXT("gun_rubber"),FVector(-10,0,-1),FVector(24,10,11),2.3f,Rubber,Tag,FRotator(0,0,0));
    RoundedBox(Result,TEXT("gun_casing"),FVector(-16,0,-9),FVector(10,9,19),1.8f,FLinearColor(.30f,.34f,.36f),Tag,FRotator(0,0,-22));
    Part(Result,Cylinder,FVector(-3,0,0),FVector(12,12,9),FLinearColor(.28f,.32f,.35f),Tag,FRotator(-90,0,0),nullptr,TEXT("gun_collar"));
    Part(Result,Cylinder,FVector(3,0,0),FVector(8,8,7),Steel,Tag,FRotator(-90,0,0),nullptr,TEXT("gun_nozzle_metal"));
    RoundedBox(Result,TEXT("gun_trigger_rubber"),FVector(-8,0,-7),FVector(12,3,3),.7f,FLinearColor(.075f,.085f,.09f),Tag);
    RoundedBox(Result,TEXT("gun_latch_metal"),FVector(-4,0,6.4f),FVector(11,3.5f,2.2f),.5f,Steel,Tag);
    Part(Result,Cylinder,FVector(-23,0,-5),FVector(7,7,10),Rubber,Tag,FRotator(-90,0,0),nullptr,TEXT("cable_boot_rubber"));
    for(int32 I=0;I<4;++I) Part(Result,Cylinder,FVector(-22-I*2.f,0,-5),FVector(8,8,.9f),Rubber,Tag,FRotator(-90,0,0),nullptr,TEXT("cable_boot_rubber"));
    return Result;
}

UTextRenderComponent* ALabStationInterior::Label(const FString& Text,FVector Position,FRotator Rotation,float Size,FColor Color) {
    auto* Result=NewObject<UTextRenderComponent>(this,NextName(TEXT("InteriorLabel")));
    Result->SetupAttachment(RootComponent);
    Result->SetMobility(EComponentMobility::Movable);
    Result->SetText(FText::FromString(Text));
    Result->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
    Result->SetVerticalAlignment(EVerticalTextAligment::EVRTA_TextCenter);
    Result->SetWorldSize(Size);
    Result->SetTextRenderColor(Color);
    if(VisualMotion)Result->SetVisibility(false);
    if(auto* TextMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_InteriorText.M_InteriorText")))Result->SetTextMaterial(TextMaterial);
    Result->SetRelativeLocation(Position);
    Result->SetRelativeRotation(Rotation);
    Result->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Result->SetCastShadow(false);
    Result->RegisterComponent();
    AddInstanceComponent(Result);
    OwnedComponents.Add(Result);
    return Result;
}

UProceduralMeshComponent* ALabStationInterior::Cable(FVector Start,FVector End,FVector StartTangent,FVector EndTangent,float Radius) {
    // Explicit longitudinal rings preserve the sag even when the engine's
    // primitive cylinder has no vertices between its end caps.
    constexpr int32 Steps=24, Sides=12;
    TArray<FVector> Vertices,Normals;
    TArray<FVector2D> UV;
    TArray<int32> Triangles;
    TArray<FProcMeshTangent> Tangents;
    FVector PreviousU=FVector::ZeroVector;
    for(int32 I=0;I<=Steps;++I) {
        const float T=float(I)/Steps,T2=T*T,T3=T2*T;
        const FVector P=Start*(2*T3-3*T2+1)+StartTangent*(T3-2*T2+T)+End*(-2*T3+3*T2)+EndTangent*(T3-T2);
        const FVector Axis=(Start*(6*T2-6*T)+StartTangent*(3*T2-4*T+1)+End*(-6*T2+6*T)+EndTangent*(3*T2-2*T)).GetSafeNormal();
        FVector U;
        if(I==0) U=FVector::CrossProduct(Axis,FMath::Abs(Axis.Z)<.9f?FVector::UpVector:FVector::ForwardVector).GetSafeNormal();
        else U=(PreviousU-Axis*FVector::DotProduct(PreviousU,Axis)).GetSafeNormal();
        if(U.IsNearlyZero()) U=FVector::CrossProduct(Axis,FVector::RightVector).GetSafeNormal();
        const FVector V=FVector::CrossProduct(Axis,U).GetSafeNormal();
        PreviousU=U;
        for(int32 J=0;J<Sides;++J) {
            const float Angle=2.f*PI*J/Sides;
            const FVector Radial=U*FMath::Cos(Angle)+V*FMath::Sin(Angle);
            Vertices.Add(P+Radial*Radius); Normals.Add(Radial);
            UV.Add(FVector2D(T,float(J)/Sides)); Tangents.Add(FProcMeshTangent(Axis,false));
        }
    }
    auto AddTriangle=[&](int32 A,int32 B,int32 C) {
        const FVector Outward=Normals[A]+Normals[B]+Normals[C];
        if(FVector::DotProduct(FVector::CrossProduct(Vertices[C]-Vertices[A],Vertices[B]-Vertices[A]),Outward)<0.f) Swap(B,C);
        Triangles.Append({A,B,C});
    };
    for(int32 I=0;I<Steps;++I) for(int32 J=0;J<Sides;++J) {
        const int32 A=I*Sides+J,B=(I+1)*Sides+J,C=(I+1)*Sides+(J+1)%Sides,D=I*Sides+(J+1)%Sides;
        AddTriangle(A,B,C); AddTriangle(A,C,D);
    }
    auto* Result=NewObject<UProceduralMeshComponent>(this,NextName(TEXT("InteriorCable")));
    Result->SetupAttachment(RootComponent);
    Result->SetMobility(EComponentMobility::Movable);
    Result->CreateMeshSection_LinearColor(0,Vertices,Triangles,Normals,UV,TArray<FLinearColor>(),Tangents,false);
    if(auto* Mat=Material(TEXT("cable"),Rubber)) Result->SetMaterial(0,Mat);
    Result->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Result->SetGenerateOverlapEvents(false);
    Result->RegisterComponent();
    AddInstanceComponent(Result);
    OwnedComponents.Add(Result);
    return Result;
}

void ALabStationInterior::ClearScene() {
    EquipmentGroups.Reset();RevealedEquipment=-1;
    for(int32 I=OwnedComponents.Num()-1;I>=0;--I) if(OwnedComponents[I]) OwnedComponents[I]->DestroyComponent();
    OwnedComponents.Reset();
    Materials.Reset();
    Batches.Reset();
    MaterialCache.Reset();
    CanopyComponents.Reset();
    Bays.Reset();
    Sessions.Reset();
    Vehicles.Reset();
    QueuePositions.Reset();
    OverflowLabel=nullptr;
    SelectionOutline=nullptr;
}

void ALabStationInterior::Configure(TSharedPtr<FJsonObject> Station) {
    ClearScene();
    // The owner supplies geographic placement. A real centimetre scale keeps
    // vehicle, cable and equipment dimensions consistent with the city mesh.
    SetActorScale3D(FVector::OneVector);
    Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    BaseMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Station.M_Station"));
    GroundMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_StationGround.M_StationGround"));
    if(!BaseMaterial) BaseMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Studio.M_Studio"));
    if(!BaseMaterial) BaseMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if(!Cube || !Cylinder || !Sphere) return;
    const TSharedPtr<FJsonObject>* LayoutPointer=nullptr;
    if(Station.IsValid()) Station->TryGetObjectField(TEXT("layout"),LayoutPointer);
    const auto Layout=LayoutPointer?*LayoutPointer:Station;
    VisualMotion=false;VisualGunBase.Reset();VisualMotionAudit.Reset();VisualSOCBars=nullptr;if(Layout)Layout->TryGetBoolField(TEXT("visual_story"),VisualMotion);
    const auto* Rows=Array(Station,TEXT("bays"));
    const int32 Count=FMath::Clamp(Rows?Rows->Num():int32(Number(Layout,TEXT("fast_count"),0)+Number(Layout,TEXT("slow_count"),0)),0,MaxBays);
    PairedCabinets=false;if(Layout)Layout->TryGetBoolField(TEXT("paired_cabinets"),PairedCabinets);
    SingleBank=PairedCabinets||Count<=8;
    const int32 Columns=FMath::Clamp(SingleBank?Count:FMath::CeilToInt(Count/2.f),1,16);
    const int32 QueueCapacity=FMath::Clamp(int32(Number(Layout,TEXT("queue_capacity"),6)),0,16);
    BayWidth=FMath::Clamp(Number(Layout,TEXT("bay_width_m"),2.8f)*100.f,250.f,360.f);
    BayLength=FMath::Clamp(Number(Layout,TEXT("bay_length_m"),5.4f)*100.f,500.f,650.f);
    AisleWidth=FMath::Clamp(Number(Layout,TEXT("aisle_width_m"),6.f)*100.f,550.f,800.f);
    const int32 QueueColumns=FMath::CeilToInt(QueueCapacity/2.f);
    SiteWidth=FMath::Max(FMath::Max(2800.f,Columns*BayWidth+1500.f),QueueColumns*510.f+800.f);
    const float North=AisleWidth*.5f+BayLength+410.f;
    const float South=-(AisleWidth*.5f+BayLength+350.f)-(QueueCapacity>1?320.f:0.f)-250.f;
    SiteDepth=North-South;
    SiteCenterY=(North+South)*.5f;
    AccessCorridor=SiteWidth*.5f-300.f;
    BuildGround(Columns,QueueCapacity);
    int32 GroupStart=0;TMap<UInstancedStaticMeshComponent*,int32> GroupInstances;
    for(int32 I=0;I<Count;++I) {
        if(PairedCabinets&&I%2==0){GroupStart=OwnedComponents.Num();GroupInstances.Reset();for(auto& P:Batches)GroupInstances.Add(P.Value,P.Value->GetInstanceCount());}
        const auto Row=Rows && (*Rows)[I].IsValid()?(*Rows)[I]->AsObject():nullptr;
        FLabInteriorBay Bay;
        Bay.Id=String(Row,TEXT("id"),FString::Printf(TEXT("bay-%02d"),I+1));
        Bay.Label=String(Row,TEXT("label"),FString::Printf(TEXT("%02d"),I+1));
        Bay.Kind=String(Row,TEXT("kind"),TEXT("fast"));
        Bay.PowerKW=FMath::Max(.01f,Number(Row,TEXT("power_kw"),Bay.Kind==TEXT("slow")?7.f:30.f));
        // Each saved bay represents one installed gun. Additional physical
        // connectors require an explicit field rather than doubling inventory.
        Bay.Connectors=FMath::Clamp(int32(Number(Row,TEXT("connector_count"),1.f)),1,2);
        const int32 Column=I%Columns;
        const int32 Rank=I/Columns;
        const float Side=Rank%2==0?1.f:-1.f;
        Bay.Center=FVector((Column-(Columns-1)*.5f)*BayWidth,Side*(AisleWidth+BayLength)*.5f,0);
        Bay.Charger=FVector(Bay.Center.X,Side*(AisleWidth*.5f+BayLength+70.f),0);
        if(PairedCabinets)Bay.Charger.X=((I/2*2+.5f)-(Columns-1)*.5f)*BayWidth;
        Bay.Facing=Side*90.f;
        BuildBay(Bay,I);
        Bays.Add(MoveTemp(Bay));
        if(PairedCabinets&&(I%2==1||I==Count-1)){
            FLabEquipmentGroup Group;
            for(int32 C=GroupStart;C<OwnedComponents.Num();++C)if(!Cast<UInstancedStaticMeshComponent>(OwnedComponents[C])){Group.Parts.Add(OwnedComponents[C]);Group.Visible.Add(OwnedComponents[C]->IsVisible());}
            for(auto& P:Batches)for(int32 J=GroupInstances.FindRef(P.Value);J<P.Value->GetInstanceCount();++J){FLabRevealInstance R;R.Mesh=P.Value;R.Index=J;R.Mesh->GetInstanceTransform(J,R.Transform);Group.Instances.Add(R);}
            EquipmentGroups.Add(MoveTemp(Group));
        }
    }
    bool HasCanopy=true;
    if(Layout.IsValid()) Layout->TryGetBoolField(TEXT("canopy"),HasCanopy);
    if(HasCanopy) BuildCanopy(Columns);
    StationData=Station;ReadSessions(Station);
    const int32 VehicleCount=FMath::Min(FMath::Min(MaxVehicles,Count+QueueCapacity+4),Sessions.Num());
    for(int32 I=0;I<VehicleCount;++I) BuildVehicle(I);
    if(VisualMotion)VisualSOCBars=Batch(TEXT("visual_battery_fill"),Cube,FLinearColor(.22f,.8f,.55f));
    SelectionOutline=Batch(TEXT("selection_outline"),Cube,FLinearColor(.15f,.61f,.78f));
    SelectionOutline->SetCastShadow(false);
    SetCanopyVisible(CanopyVisible);
    UpdateSimulation(0.f);
}

void ALabStationInterior::Configure(TSharedPtr<FJsonObject> Station,const FTransform& Placement,bool Embedded) {
    EmbeddedMode=Embedded;
    SetActorTransform(FTransform(Placement.GetRotation(),Placement.GetLocation(),FVector::OneVector));
    Configure(Station);
    // Geometry is not symmetric about the circulation origin: align its actual
    // plot centre, while keeping every bay/vehicle position local to this actor.
    SetActorLocation(Placement.GetLocation()-Placement.GetRotation().RotateVector(FootprintCenter()));
}

void ALabStationInterior::Arrow(FVector Position,float Yaw,FLinearColor Color) {
    const FRotator Rotation(0,Yaw,0);
    auto Add=[&](FVector Offset,FVector Size,float Angle) {
        StaticBox(TEXT("direction_arrows"),Position+Rotation.RotateVector(Offset),Size,Color,FRotator(0,Yaw+Angle,0));
    };
    Add(FVector(-25,0,0),FVector(150,15,2),0);
    Add(FVector(45,27,0),FVector(78,15,2),-45);
    Add(FVector(45,-27,0),FVector(78,15,2),45);
}

void ALabStationInterior::BuildGround(int32 Columns,int32 QueueCapacity) {
    const float North=SiteCenterY+SiteDepth*.5f;
    const float South=SiteCenterY-SiteDepth*.5f;
    const float BankWidth=Columns*BayWidth;
    // A dark textured shoulder extends beyond the kerbs so a low camera has a
    // ground horizon instead of a black void. The operational site stays compact.
    if(!EmbeddedMode) StaticBox(TEXT("asphalt_outer"),FVector(0,SiteCenterY,-33),FVector(22000,22000,12),FLinearColor(.115f,.14f,.15f));
    StaticBox(TEXT("concrete_foundation"),FVector(0,SiteCenterY,-15),FVector(SiteWidth,SiteDepth,30),Concrete);
    StaticBox(TEXT("asphalt_lane"),FVector(0,SiteCenterY,1),FVector(SiteWidth-20,SiteDepth-20,3),FLinearColor(.23f,.27f,.28f));
    for(float Side:{-1.f,1.f}) {
        if(Side<0 && SingleBank) continue;
        const float ApronY=Side*(AisleWidth*.5f+BayLength+140.f);
        StaticBox(TEXT("concrete_service_apron"),FVector(0,ApronY,5),FVector(BankWidth+210,300,10),FLinearColor(.57f,.60f,.58f));
        // Offset masonry joints define scale without generating individual tiles.
        for(int32 Row=0;Row<10;++Row) {
            const float Y=ApronY-135+Row*30;
            StaticBox(TEXT("paver_joint"),FVector(0,Y,10.3f),FVector(BankWidth+204,1.4f,.6f),FLinearColor(.32f,.36f,.35f));
            const int32 TileCount=FMath::CeilToInt((BankWidth+210)/60.f);
            for(int32 Tile=0;Tile<TileCount;++Tile) {
                const float X=-BankWidth*.5f-90+Tile*60+(Row%2)*30;
                if(X<BankWidth*.5f+100) StaticBox(TEXT("paver_joint"),FVector(X,Y+15,10.3f),FVector(1.2f,28,.6f),FLinearColor(.32f,.36f,.35f));
            }
        }
        const float DrainY=Side*(AisleWidth*.5f+BayLength-27.f);
        StaticBox(TEXT("drain_rubber_channel"),FVector(0,DrainY,3.5f),FVector(BankWidth+160,18,3),FLinearColor(.055f,.07f,.07f));
        for(int32 I=0;I<FMath::CeilToInt((BankWidth+160)/18.f);++I) StaticBox(TEXT("drain_metal_grate"),FVector(-BankWidth*.5f-70+I*18,DrainY,5.1f),FVector(2.5f,17,1),Steel);
        const float TrenchY=ApronY+Side*97;
        for(int32 I=0;I<Columns*3;++I) {
            const FVector Cover((I-(Columns*3-1)*.5f)*BayWidth/3.f,TrenchY,10.7f);
            StaticBox(TEXT("trench_concrete_cover"),Cover,FVector(BayWidth/3.f-3,37,1.5f),FLinearColor(.43f,.47f,.45f));
            for(float X:{-18.f,18.f}) StaticBox(TEXT("trench_metal_lifting_slots"),Cover+FVector(X,0,1.1f),FVector(8,2,1),Rubber);
        }
    }
    // Two parallel lanes halve the queue footprint; all saved queue slots are
    // retained and their east ends connect to the open circulation corridor.
    const int32 QueueColumns=FMath::Max(1,FMath::CeilToInt(QueueCapacity/2.f));
    const float QueueY=-(AisleWidth*.5f+BayLength+350.f);
    for(int32 I=0;I<QueueCapacity;++I) {
        const int32 Lane=I%2, Column=I/2;
        const FVector Position((QueueColumns-1)*255.f-Column*510.f,QueueY-Lane*320.f,0);
        QueuePositions.Add(Position);
        for(float Y:{-126.f,126.f}) StaticBox(TEXT("queue_paint"),Position+FVector(0,Y,4),FVector(480,5,1.5f),FLinearColor(.81f,.65f,.28f));
        StaticBox(TEXT("queue_paint"),Position+FVector(-247,0,4),FVector(5,250,1.5f),FLinearColor(.81f,.65f,.28f));
        Label(FString::Printf(TEXT("Q%02d"),I+1),Position+FVector(-175,-100,5),FRotator(90,0,0),24,FColor(231,192,104));
    }
    for(int32 Lane=0;Lane<FMath::Min(2,QueueCapacity);++Lane) Arrow(FVector(-SiteWidth*.5f+330,QueueY-Lane*320,5),0,White);
    OverflowLabel=Label(TEXT(""),FVector(0,South+25,65),FRotator(0,-90,0),22,FColor(245,196,74));
    Arrow(FVector(-SiteWidth*.5f+300,0,5),180,White);
    for(int32 I=0;I<Columns;I+=2) Arrow(FVector((I-(Columns-1)*.5f)*BayWidth,0,5),180,White);
    Arrow(FVector(AccessCorridor,-540,5),90,White);
    for(float Y:{-AisleWidth*.5f+40,AisleWidth*.5f-40}) for(int32 I=0;I<Columns+2;++I) StaticBox(TEXT("lane_paint_dashes"),FVector((I-(Columns+1)*.5f)*BayWidth,Y,4.5f),FVector(90,5,1),FLinearColor(.64f,.69f,.67f));
    // Kerb joints and return sections leave the actual entry and exit clear.
    for(float Y:{North,South}) for(int32 I=0;I<FMath::CeilToInt(SiteWidth/100.f);++I) {
        const float SegmentWidth=FMath::Min(100.f,SiteWidth-I*100.f);
        StaticBox(TEXT("concrete_kerb"),FVector(-SiteWidth*.5f+I*100.f+SegmentWidth*.5f,Y,9),FVector(FMath::Max(1.f,SegmentWidth-2.f),18,18),FLinearColor(.63f,.65f,.61f));
    }
    for(float X:{-SiteWidth*.5f,SiteWidth*.5f}) {
        const float UpperLength=North-350;
        const float LowerLength=-South-350;
        StaticBox(TEXT("concrete_kerb"),FVector(X,350+UpperLength*.5f,9),FVector(18,UpperLength,18),Concrete);
        StaticBox(TEXT("concrete_kerb"),FVector(X,-350-LowerLength*.5f,9),FVector(18,LowerLength,18),Concrete);
        for(float Y:{-340.f,340.f}) {
            StaticCylinder(TEXT("gate_metal_posts"),FVector(X,Y,0),FVector(X,Y,106),6,FLinearColor(.45f,.50f,.48f));
            StaticCylinder(TEXT("gate_reflector"),FVector(X,Y,76),FVector(X,Y,91),6.4f,Yellow);
        }
        const FVector Totem(X>0?X-155:X+155,430,0);
        RoundedBox(RootComponent,TEXT("sign_casing"),Totem+FVector(0,0,135),FVector(110,26,270),5,FLinearColor(.15f,.21f,.23f));
        StaticBox(TEXT("sign_face"),Totem+FVector(0,-15,151),FVector(96,2,175),FLinearColor(.22f,.39f,.44f));
        Label(X>0?TEXT("EV\nENTRY"):TEXT("EV\nEXIT"),Totem+FVector(0,-17,163),FRotator(0,-90,0),22,FColor(227,235,230));
        Label(TEXT("CHARGING"),Totem+FVector(0,-17,71),FRotator(0,-90,0),11,FColor(182,202,202));
    }
    const FVector Utility(-SiteWidth*.5f+275,North-155,0);
    StaticBox(TEXT("utility_concrete_plinth"),Utility+FVector(0,0,9),FVector(340,180,18),Concrete);
    for(int32 I=0;I<2;++I) {
        const FVector Cabinet=Utility+FVector(I*140-70,0,104);
        RoundedBox(RootComponent,TEXT("utility_casing"),Cabinet,FVector(123,91,190),3,FLinearColor(.63f,.69f,.67f));
        RoundedBox(RootComponent,TEXT("utility_door_paint"),Cabinet+FVector(0,-47,0),FVector(110,3,169),1,FLinearColor(.54f,.60f,.59f));
        for(int32 Vent=0;Vent<6;++Vent) StaticBox(TEXT("utility_vent_rubber"),Cabinet+FVector(0,-49,55-Vent*7),FVector(66,2,2.5f),Rubber);
        StaticBox(TEXT("utility_metal_handle"),Cabinet+FVector(39,-51,-8),FVector(3,8,20),Steel);
        Label(TEXT("!"),Cabinet+FVector(-20,-50,-36),FRotator(0,-90,0),20,FColor(228,176,61));
        Label(TEXT("DISTRIBUTION"),Cabinet+FVector(0,-50,-68),FRotator(0,-90,0),7,FColor(47,67,64));
    }
    // Low planting pockets and practical furniture occupy the unused shoulders.
    for(float X:{-SiteWidth*.5f+240,SiteWidth*.5f-240}) {
        const FVector Planter(X,North-510,0);
        RoundedBox(RootComponent,TEXT("planter_concrete"),Planter+FVector(0,0,19),FVector(240,140,38),6,FLinearColor(.41f,.46f,.43f));
        StaticBox(TEXT("planter_soil"),Planter+FVector(0,0,39),FVector(218,118,2),FLinearColor(.19f,.23f,.18f));
        for(int32 I=0;I<9;++I) {
            const FVector Offset((I%3-1)*66.f,(I/3-1)*33.f,52+(I%2)*7);
            auto* Leaves=Batch(I%2?TEXT("leaves_dark"):TEXT("leaves_sage"),Sphere,I%2?FLinearColor(.14f,.27f,.18f):FLinearColor(.25f,.36f,.23f));
            Leaves->AddInstance(FTransform(FRotator(0,I*37,0),Planter+Offset,FVector(.68f,.60f,.44f)));
        }
        const FVector Pole(X,North-820,0);
        StaticCylinder(TEXT("area_light_metal"),Pole,Pole+FVector(0,0,340),4.5f,Steel);
        StaticBox(TEXT("area_light_metal"),Pole+FVector(0,-28,337),FVector(7,63,5),Steel);
        RoundedBox(RootComponent,TEXT("area_light_casing"),Pole+FVector(0,-58,334),FVector(32,46,8),3,FLinearColor(.34f,.40f,.42f));
        StaticBox(TEXT("area_light_lens"),Pole+FVector(0,-58,329),FVector(26,38,2),FLinearColor(.76f,.79f,.73f));
    }
    const FVector Bench(SiteWidth*.5f-245,North-160,0);
    for(float X:{-58.f,58.f}) StaticBox(TEXT("bench_metal"),Bench+FVector(X,0,26),FVector(6,55,48),Steel);
    for(int32 I=0;I<4;++I) StaticBox(TEXT("bench_slats"),Bench+FVector(0,-22+I*15,51),FVector(155,11,4),FLinearColor(.41f,.38f,.29f));
    RoundedBox(RootComponent,TEXT("bin_casing"),Bench+FVector(-135,0,45),FVector(44,45,82),4,FLinearColor(.28f,.34f,.32f));
    StaticBox(TEXT("bin_rubber_opening"),Bench+FVector(-135,-24,63),FVector(28,2,16),Rubber);
}

void ALabStationInterior::BuildBay(FLabInteriorBay& Bay,int32 Index) {
    if(PairedCabinets){BuildPairedBay(Bay,Index);return;}
    const float Side=Bay.Facing>0?1.f:-1.f;
    const bool Slow=Bay.Kind==TEXT("slow");
    const float Width=Slow?46.f:76.f, Depth=Slow?43.f:58.f, Height=Slow?154.f:172.f;
    const float Half=Width*.5f;
    const float Front=-Side*(Depth*.5f);
    const float ScreenZ=Slow?127.f:143.f;
    const float ScreenWidth=Slow?30.f:54.f;
    const FLinearColor CabinetColor=Slow?FLinearColor(.23f,.40f,.35f):FLinearColor(.19f,.34f,.41f);
    const FRotator Face(0,Side>0?-90:90,0);
    const FString Tag=TEXT("interior:charger:")+Bay.Id;
    const FString BayTag=TEXT("interior:bay:")+Bay.Id;
    Part(RootComponent,Cube,Bay.Center+FVector(0,0,2.6f),FVector(BayWidth-12,BayLength-8,1.2f),FLinearColor(.34f,.40f,.40f),BayTag,FRotator::ZeroRotator,nullptr,TEXT("pavement_bay"));
    for(float X:{-BayWidth*.5f,BayWidth*.5f}) StaticBox(TEXT("bay_paint_lines"),Bay.Center+FVector(X,0,4),FVector(6,BayLength,1),White);
    StaticBox(TEXT("bay_paint_lines"),Bay.Center+FVector(0,Side*BayLength*.5f,4),FVector(BayWidth,6,1),White);
    Label(Bay.Label,Bay.Center+FVector(0,-Side*(BayLength*.5f-40),5),FRotator(90,Side>0?180:0,0),34,FColor(219,235,235));
    Arrow(Bay.Center+FVector(0,-Side*160,4.5f),Bay.Facing,FLinearColor(.29f,.51f,.54f));
    for(float X:{-70.f,70.f}) {
        const FVector Stop=Bay.Center+FVector(X,Side*(BayLength*.5f-65),10);
        RoundedBox(RootComponent,TEXT("wheel_stop_rubber"),Stop,FVector(84,22,18),3,Rubber);
        for(float Stripe:{-22.f,22.f}) StaticBox(TEXT("wheel_stop_reflectors"),Stop+FVector(Stripe,-Side*11.2f,1),FVector(18,1,9),Yellow);
        for(float Bolt:{-28.f,28.f}) StaticCylinder(TEXT("wheel_stop_metal_bolts"),Stop+FVector(Bolt,0,8),Stop+FVector(Bolt,0,10),2.5f,Steel);
    }
    for(float X:{-92.f,92.f}) {
        const FVector Bottom=Bay.Charger+FVector(X,-Side*52,10);
        StaticBox(TEXT("bollard_metal_base"),Bottom+FVector(0,0,2),FVector(24,24,4),Steel);
        StaticCylinder(TEXT("bollard_paint"),Bottom,Bottom+FVector(0,0,88),7.5f,FLinearColor(.66f,.60f,.29f));
        StaticCylinder(TEXT("bollard_rubber_band"),Bottom+FVector(0,0,53),Bottom+FVector(0,0,64),7.7f,Rubber);
        Batch(TEXT("bollard_metal_cap"),Sphere,Steel)->AddInstance(FTransform(FRotator::ZeroRotator,Bottom+FVector(0,0,88),FVector(.15f,.15f,.08f)));
        for(float BoltX:{-8.f,8.f}) StaticCylinder(TEXT("bollard_metal_bolts"),Bottom+FVector(BoltX,-8,3),Bottom+FVector(BoltX,-8,5),1.4f,Steel);
    }
    RoundedBox(RootComponent,TEXT("charger_concrete_plinth"),Bay.Charger+FVector(0,0,10),FVector(Width+28,Depth+30,20),3,Concrete,Tag);
    RoundedBox(RootComponent,TEXT("charger_casing"),Bay.Charger+FVector(0,0,18+Height*.5f),FVector(Width,Depth,Height),5.5f,FLinearColor(.74f,.78f,.75f),Tag);
    RoundedBox(RootComponent,TEXT("charger_base_metal"),Bay.Charger+FVector(0,0,24),FVector(Width+1,Depth+1,22),2,FLinearColor(.27f,.34f,.36f),Tag);
    RoundedBox(RootComponent,TEXT("charger_door_rubber_seal"),Bay.Charger+FVector(0,Front-Side*.6f,103),FVector(Width-9,2,Height-31),1,Rubber,Tag);
    RoundedBox(RootComponent,Slow?TEXT("slow_door_paint"):TEXT("charger_door_paint"),Bay.Charger+FVector(0,Front-Side*1.9f,103),FVector(Width-12,2,Height-35),1,CabinetColor,Tag);
    RoundedBox(RootComponent,TEXT("screen_rubber_bezel"),Bay.Charger+FVector(0,Front-Side*3.9f,ScreenZ),FVector(ScreenWidth+5,3,Slow?36.f:43.f),1.2f,Rubber,Tag);
    RoundedBox(RootComponent,TEXT("screen_glass"),Bay.Charger+FVector(0,Front-Side*5.7f,ScreenZ),FVector(ScreenWidth,1,Slow?31.f:38.f),.4f,FLinearColor(.095f,.18f,.19f),Tag);
    StaticBox(TEXT("screen_header_rule"),Bay.Charger+FVector(0,Front-Side*6.4f,ScreenZ+11),FVector(ScreenWidth-5,.2f,.5f),FLinearColor(.35f,.56f,.53f));
    Label(TEXT("SESSION"),Bay.Charger+FVector(0,Front-Side*6.8f,ScreenZ+14),Face,3.4f,FColor(159,186,176));
    const float ControlZ=Slow?94.f:101.f;
    RoundedBox(RootComponent,TEXT("rfid_rubber_reader"),Bay.Charger+FVector(-Width*.22f,Front-Side*4,ControlZ),FVector(13,3,17),1.2f,Rubber,Tag);
    Label(TEXT("RFID"),Bay.Charger+FVector(-Width*.22f,Front-Side*5.8f,ControlZ),Face,3.4f,FColor(210,220,211));
    StaticCylinder(TEXT("stop_button_metal_ring"),Bay.Charger+FVector(Width*.24f,Front-Side*3,ControlZ),Bay.Charger+FVector(Width*.24f,Front-Side*6,ControlZ),5,Steel);
    StaticCylinder(TEXT("stop_button_paint"),Bay.Charger+FVector(Width*.24f,Front-Side*6,ControlZ),Bay.Charger+FVector(Width*.24f,Front-Side*9,ControlZ),3.9f,FLinearColor(.69f,.12f,.095f));
    Label(TEXT("STOP"),Bay.Charger+FVector(Width*.24f,Front-Side*4,ControlZ-10),Face,3.2f,FColor(210,220,211));
    Bay.LampMaterial=Material(FString::Printf(TEXT("lamp_%d"),Index),FLinearColor(.17f,.61f,.37f));
    RoundedBox(RootComponent,TEXT("status_rubber_bezel"),Bay.Charger+FVector(0,Front-Side*2.4f,Height+7),FVector(Width-18,3,7),1,Rubber,Tag);
    Part(RootComponent,Cube,Bay.Charger+FVector(0,Front-Side*4.2f,Height+7),FVector(Width-22,1,3.5f),White,Tag,FRotator::ZeroRotator,Bay.LampMaterial);
    Bay.ScreenText=Label(FString::Printf(TEXT("READY\n%.0f kW"),Bay.PowerKW),Bay.Charger+FVector(0,Front-Side*7,ScreenZ-3),Face,Slow?5.8f:7.5f,FColor(220,235,218));
    Label(FString::Printf(TEXT("%s / %s"),*Bay.Label,Slow?TEXT("AC"):TEXT("DC")),Bay.Charger+FVector(0,Front-Side*3.1f,76),Face,Slow?6.f:8.f,FColor(225,231,222));
    Label(TEXT("CHARGE POINT"),Bay.Charger+FVector(0,Front-Side*3.1f,66),Face,4.2f,FColor(182,202,197));
    for(int32 Vent=0;Vent<7;++Vent) StaticBox(TEXT("charger_vent_rubber"),Bay.Charger+FVector(0,Front-Side*3.2f,36+Vent*2.9f),FVector(Width-22,1,1),Rubber);
    for(float X:{-Half+10,Half-10}) for(float Z:{34.f,Height-1}) StaticCylinder(TEXT("charger_metal_screws"),Bay.Charger+FVector(X,Front-Side*2.8f,Z),Bay.Charger+FVector(X,Front-Side*3.4f,Z),.8f,Steel);
    for(int32 Vent=0;Vent<8;++Vent) StaticBox(TEXT("charger_side_vent_rubber"),Bay.Charger+FVector(-Half-.3f,0,49+Vent*3.2f),FVector(.7f,Depth-18,1.1f),Rubber);
    for(int32 Gun=0;Gun<Bay.Connectors;++Gun) {
        const float GunSide=Gun==0?1.f:-1.f;
        const FVector Socket=Bay.Charger+FVector(GunSide*(Half+4),0,144);
        const FVector Loop=Bay.Charger+FVector(GunSide*(Half+30),-Side*8,33);
        const FVector Dock=Bay.Charger+FVector(GunSide*(Half+5),Front-Side*4,119);
        const FRotator DockRotation=FVector(0,Side,0).Rotation();
        const FVector Boot=Dock+DockRotation.RotateVector(FVector(-28,0,-5));
        auto* LowerCable=Cable(Socket,Loop,FVector(GunSide*55,0,-105),FVector(0,-Side*24,-35),Slow?1.5f:2.f);
        auto* UpperCable=Cable(Loop,Boot,FVector(-GunSide*45,-Side*18,25),FVector(0,Side*35,65),Slow?1.5f:2.f);
        StaticCylinder(TEXT("cable_gland_rubber"),Socket-FVector(GunSide*6,0,0),Socket+FVector(GunSide*3,0,0),4,Rubber);
        RoundedBox(RootComponent,TEXT("holster_rubber"),Dock+FVector(0,Side*8,0),FVector(15,13,26),2,Rubber,Tag);
        auto* GunHead=this->Gun(Dock,DockRotation,Tag);
        if(Gun==0) {
            Bay.DockedGun=GunHead;
            Bay.RestingCables={LowerCable,UpperCable};
        }
    }
    const FVector CableStart=Bay.Charger+FVector(Half+4,0,144);
    const FVector Port=Bay.Center+FRotator(0,Bay.Facing,0).RotateVector(FVector(176,-88,72));
    const FVector IntoPort=FRotator(0,Bay.Facing,0).RotateVector(FVector(0,1,0));
    const FRotator ConnectedRotation=IntoPort.Rotation();
    const FVector GunOrigin=Port-IntoPort*5;
    const FVector GunBoot=GunOrigin+ConnectedRotation.RotateVector(FVector(-28,0,-5));
    const FVector CablePull(Side>0?35.f:220.f,-Side*70.f,-190.f);
    const FVector CableApproach=IntoPort*(Side>0?45.f:220.f)+FVector(0,0,90);
    Bay.ConnectedCable=Cable(CableStart,GunBoot,CablePull,CableApproach,Slow?1.5f:2.f);
    Bay.ConnectedCable->SetVisibility(false);
    Bay.ConnectedGun=this->Gun(GunOrigin,ConnectedRotation,Tag);
    GunVisibility(Bay.ConnectedGun,false);
}

void ALabStationInterior::BuildCanopy(int32 Columns) {
    const float Width=Columns*BayWidth+170.f;
    const float RoofDepth=BayLength+190.f;
    for(float Side:{-1.f,1.f}) {
        if(Side<0 && SingleBank) continue;
        const float CenterY=Side*(AisleWidth+BayLength)*.5f;
        const FRotator Slope(0,0,Side*1.5f);
        StaticBox(TEXT("canopy_roof"),FVector(0,CenterY,347),FVector(Width,RoofDepth,7),FLinearColor(.62f,.68f,.66f),Slope,true);
        for(int32 I=0;I<FMath::CeilToInt(Width/65.f);++I) {
            const float X=-Width*.5f+32+I*65;
            StaticBox(TEXT("canopy_standing_seams"),FVector(X,CenterY,352),FVector(2.5f,RoofDepth-8,4),FLinearColor(.43f,.51f,.50f),Slope,true);
        }
        for(float Y:{CenterY-RoofDepth*.5f,CenterY+RoofDepth*.5f}) {
            StaticBox(TEXT("canopy_fascia"),FVector(0,Y,342),FVector(Width+3,4,21),FLinearColor(.30f,.39f,.40f),FRotator::ZeroRotator,true);
        }
        for(float X:{-Width*.5f,Width*.5f}) StaticBox(TEXT("canopy_fascia"),FVector(X,CenterY,342),FVector(4,RoofDepth,21),FLinearColor(.30f,.39f,.40f),FRotator::ZeroRotator,true);
        const float FrontY=CenterY-Side*BayLength*.34f;
        const float RearY=CenterY+Side*BayLength*.45f;
        for(float Y:{FrontY,RearY}) {
            StaticBox(TEXT("canopy_beam_metal"),FVector(0,Y,322),FVector(Width,12,17),Steel,FRotator::ZeroRotator,true);
            for(int32 I=0;I<=Columns;++I) {
                if(I%2!=0 && I!=Columns) continue;
                const float X=(I-Columns*.5f)*BayWidth;
                // Columns stand on the bay boundaries, never in a vehicle slot.
                StaticCylinder(TEXT("canopy_column_metal"),FVector(X,Y,9),FVector(X,Y,319),5.5f,Steel,true);
                StaticBox(TEXT("canopy_footing_concrete"),FVector(X,Y,7),FVector(27,27,14),Concrete,FRotator::ZeroRotator,true);
                StaticBox(TEXT("canopy_base_metal"),FVector(X,Y,16),FVector(20,20,3),Steel,FRotator::ZeroRotator,true);
                StaticCylinder(TEXT("canopy_brace_metal"),FVector(X,Y,271),FVector(X,Y+Side*55,319),3.4f,Steel,true);
                for(float BoltX:{-7.f,7.f}) for(float BoltY:{-7.f,7.f}) StaticCylinder(TEXT("canopy_bolt_metal"),FVector(X+BoltX,Y+BoltY,17),FVector(X+BoltX,Y+BoltY,20),1.4f,Steel,true);
            }
        }
        for(int32 I=0;I<Columns;++I) {
            const float X=(I-(Columns-1)*.5f)*BayWidth;
            StaticBox(TEXT("canopy_rib_metal"),FVector(X,CenterY,335),FVector(6,RoofDepth-35,12),Steel,Slope,true);
            StaticBox(TEXT("canopy_light_metal_housing"),FVector(X,CenterY+Side*90,316),FVector(112,13,6),FLinearColor(.28f,.34f,.35f),FRotator::ZeroRotator,true);
            StaticBox(TEXT("canopy_light_lens"),FVector(X,CenterY+Side*90,312),FVector(106,9,1.5f),FLinearColor(.78f,.81f,.72f),FRotator::ZeroRotator,true);
        }
        const float GutterY=CenterY+Side*(RoofDepth*.5f+3);
        StaticBox(TEXT("canopy_gutter_metal"),FVector(0,GutterY,331),FVector(Width,11,9),FLinearColor(.34f,.42f,.42f),FRotator::ZeroRotator,true);
        for(float X:{-Width*.5f+25,Width*.5f-25}) {
            StaticCylinder(TEXT("canopy_downpipe_metal"),FVector(X,GutterY,30),FVector(X,GutterY,331),3.3f,Steel,true);
            StaticCylinder(TEXT("canopy_downpipe_metal"),FVector(X,GutterY,30),FVector(X,GutterY+Side*16,16),3.3f,Steel,true);
        }
    }
}

void ALabStationInterior::BuildVehicle(int32 Slot) {
    FLabInteriorVehicle Vehicle;
    Vehicle.Root=NewObject<USceneComponent>(this,NextName(TEXT("InteriorVehicle")));
    Vehicle.Root->SetupAttachment(RootComponent);
    Vehicle.Root->SetMobility(EComponentMobility::Movable);
    Vehicle.Root->RegisterComponent();
    AddInstanceComponent(Vehicle.Root);
    OwnedComponents.Add(Vehicle.Root);
    Vehicle.BodyMaterial=Material(FString::Printf(TEXT("vehicle_body_%d"),Slot),White);
    if(Vehicle.BodyMaterial){Vehicle.BodyMaterial->SetScalarParameterValue(TEXT("Roughness"),.24f);Vehicle.BodyMaterial->SetScalarParameterValue(TEXT("Metallic"),.42f);}

    // A shared surface component carries all curved parts. Its coarse body and
    // cabin shell supplies picking; decorative sections have no collision.
    struct FVehicleSection {
        UMaterialInstanceDynamic* Mat=nullptr;
        TArray<FVector> Vertices;
        TArray<int32> Triangles;
        TArray<FVector2D> UV;
    };
    TArray<FVehicleSection> Sections;
    auto SectionFor=[&](UMaterialInstanceDynamic* Mat)->FVehicleSection& {
        for(auto& Section:Sections) if(Section.Mat==Mat) return Section;
        auto& Section=Sections.AddDefaulted_GetRef();Section.Mat=Mat;return Section;
    };
    auto Vertex=[](FVehicleSection& S,FVector P,FVector2D UV=FVector2D::ZeroVector) {
        S.UV.Add(UV);return S.Vertices.Add(P);
    };
    auto Triangle=[](FVehicleSection& S,int32 A,int32 B,int32 C,FVector Outward) {
        // ProceduralMesh uses clockwise winding; its geometric normal is C-A cross B-A.
        if(FVector::DotProduct(FVector::CrossProduct(S.Vertices[C]-S.Vertices[A],S.Vertices[B]-S.Vertices[A]),Outward)<0.f) Swap(B,C);
        S.Triangles.Append({A,B,C});
    };
    auto Grid=[&](FVehicleSection& S,int32 Columns,int32 Rows,
        TFunction<FVector(float,float)> Point,TFunction<FVector(float,float)> Outward,bool Wrap=false) {
        const int32 Start=S.Vertices.Num(),Stride=Wrap?Rows:Rows+1;
        for(int32 I=0;I<=Columns;++I)for(int32 J=0;J<Stride;++J)
            Vertex(S,Point(float(I)/Columns,float(J)/Rows),FVector2D(float(I)/Columns,float(J)/Rows));
        for(int32 I=0;I<Columns;++I)for(int32 J=0;J<Rows;++J){
            const int32 A=Start+I*Stride+J,B=Start+(I+1)*Stride+J,C=Start+(I+1)*Stride+(J+1)%Stride,D=Start+I*Stride+(J+1)%Stride;
            const FVector N=Outward((I+.5f)/Columns,(J+.5f)/Rows);
            Triangle(S,A,B,C,N);Triangle(S,A,C,D,N);
        }
    };
    auto Tube=[&](FVehicleSection& S,const TArray<FVector>& Path,float Radius,int32 Sides=8) {
        if(Path.Num()<2)return;
        const int32 Start=S.Vertices.Num();
        for(int32 I=0;I<Path.Num();++I){
            const FVector Axis=(Path[FMath::Min(I+1,Path.Num()-1)]-Path[FMath::Max(0,I-1)]).GetSafeNormal();
            const FVector Ref=FMath::Abs(Axis.Z)<.9f?FVector::UpVector:FVector::RightVector;
            const FVector U=FVector::CrossProduct(Axis,Ref).GetSafeNormal(),V=FVector::CrossProduct(Axis,U).GetSafeNormal();
            for(int32 J=0;J<Sides;++J){const float A=2.f*PI*J/Sides;Vertex(S,Path[I]+Radius*(U*FMath::Cos(A)+V*FMath::Sin(A)),FVector2D(float(I)/(Path.Num()-1),float(J)/Sides));}
        }
        for(int32 I=0;I<Path.Num()-1;++I)for(int32 J=0;J<Sides;++J){
            const int32 A=Start+I*Sides+J,B=Start+(I+1)*Sides+J,C=Start+(I+1)*Sides+(J+1)%Sides,D=Start+I*Sides+(J+1)%Sides;
            const FVector N=(S.Vertices[A]+S.Vertices[B]+S.Vertices[C]+S.Vertices[D])*.25f-(Path[I]+Path[I+1])*.5f;
            Triangle(S,A,B,C,N);Triangle(S,A,C,D,N);
        }
    };
    TMap<FString,UInstancedStaticMeshComponent*> VehicleBatches;
    auto Add=[&](UStaticMesh* Mesh,FVector Pos,FVector Size,const FString& MaterialKey,FLinearColor Color,FRotator Rotation=FRotator::ZeroRotator,bool Body=false) {
        const FString Key=MaterialKey+TEXT("_")+Mesh->GetName()+TEXT("_")+Color.ToString();
        UInstancedStaticMeshComponent* Result=nullptr;
        if(auto* Existing=VehicleBatches.Find(Key)) Result=*Existing;
        else {
            Result=NewObject<UInstancedStaticMeshComponent>(this,NextName(TEXT("InteriorVehicleBatch")));
            Result->SetupAttachment(Vehicle.Root);
            Result->SetMobility(EComponentMobility::Movable);
            Result->SetStaticMesh(Mesh);
            if(auto* Mat=Body?Vehicle.BodyMaterial:Material(MaterialKey+TEXT("_")+Color.ToString(),Color)) Result->SetMaterial(0,Mat);
            Result->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Result->SetCollisionResponseToAllChannels(ECR_Ignore);
            Result->SetGenerateOverlapEvents(false);
            Result->RegisterComponent();
            AddInstanceComponent(Result);
            OwnedComponents.Add(Result);
            Vehicle.Parts.Add(Result);
            VehicleBatches.Add(Key,Result);
        }
        Result->AddInstance(FTransform(Rotation,Pos,Size/100.f));
    };

    const TArray<FVector> BodyProfile={FVector(-218,61,63),FVector(-208,78,75),FVector(-174,89,85),FVector(-112,93,91),FVector(0,93,93),FVector(108,92,90),FVector(174,88,81),FVector(208,77,72),FVector(218,61,62)};
    const TArray<FVector> RoofProfile={FVector(-125,80,92),FVector(-107,81,106),FVector(-75,82,138),FVector(-47,82,146),FVector(18,82,148),FVector(47,82,144),FVector(76,82,125),FVector(111,80,94)};
    auto ProfileAt=[](const TArray<FVector>& Keys,float X) {
        int32 I=0;while(I+2<Keys.Num()&&X>Keys[I+1].X)++I;
        const float T=FMath::Clamp((X-Keys[I].X)/float(Keys[I+1].X-Keys[I].X),0.f,1.f);
        const FVector P0=Keys[FMath::Max(0,I-1)],P1=Keys[I],P2=Keys[I+1],P3=Keys[FMath::Min(Keys.Num()-1,I+2)];
        const FVector P=.5f*((2.f*P1)+(-P0+P2)*T+(2.f*P0-5.f*P1+4.f*P2-P3)*T*T+(-P0+3.f*P1-3.f*P2+P3)*T*T*T);
        return FVector(X,P.Y,P.Z);
    };
    auto LowerEdge=[](float X){
        float Z=29.f;
        for(float Axle:{-137.f,140.f}){const float D=FMath::Abs(X-Axle);if(D<37.f)Z=FMath::Max(Z,34.f+FMath::Sqrt(37.f*37.f-D*D));}
        return Z;
    };
    auto BodyPoint=[&](float X,float U){
        const FVector P=ProfileAt(BodyProfile,X);const float A=FMath::Abs(U);float Y,Z;
        if(A<=.82f){const float Q=A/.82f;Y=P.Y*Q;Z=P.Z-12.f*(1.f-FMath::Sqrt(FMath::Max(0.f,1.f-Q*Q)));}
        else {const float Q=(A-.82f)/.18f;Y=P.Y*(1.f-.035f*Q);Z=FMath::Lerp(float(P.Z-12.f),LowerEdge(X),Q);}
        return FVector(X,(U<0.f?-1.f:1.f)*Y,Z);
    };
    auto CabinPoint=[&](float X,float U){
        const FVector P=ProfileAt(RoofProfile,X);const float Base=float(ProfileAt(BodyProfile,X).Z)-1.5f,A=FMath::Abs(U);
        // Broad roof crown, rolled roof edge and inset curved side glazing.
        const float Crown=FMath::Pow(FMath::Max(0.f,1.f-FMath::Pow(A,6.f)),.65f);
        return FVector(X,P.Y*U,Base+FMath::Max(2.f,float(P.Z)-Base)*Crown);
    };
    {
        auto& Paint=SectionFor(Vehicle.BodyMaterial);
        Grid(Paint,96,48,[&](float X,float U){return BodyPoint(FMath::Lerp(-218.f,218.f,X),2.f*U-1.f);},
            [](float,float U){return FVector(0,2.f*U-1.f,2.f*(1.f-FMath::Abs(2.f*U-1.f)));});
        Grid(Paint,64,40,[&](float X,float U){return CabinPoint(FMath::Lerp(-125.f,111.f,X),2.f*U-1.f);},
            [](float,float U){return FVector(0,2.f*U-1.f,2.f*(1.f-FMath::Abs(2.f*U-1.f)));});
        for(float End:{-1.f,1.f}){
            const int32 Center=Vertex(Paint,FVector(End*218.f,0,43));int32 Prev=INDEX_NONE;
            for(int32 I=0;I<=48;++I){const int32 Next=Vertex(Paint,BodyPoint(End*218.f,-1.f+2.f*I/48.f));if(Prev!=INDEX_NONE)Triangle(Paint,Center,Prev,Next,FVector(End,0,0));Prev=Next;}
        }
    }
    {
        auto& Glazing=SectionFor(Material(TEXT("vehicle_glass"),FLinearColor(.025f,.065f,.09f)));
        for(float Side:{-1.f,1.f})for(int32 Door=0;Door<2;++Door){
            const float X0=Door?-.5f:-113.f,X1=Door?107.f:-10.f;
            Grid(Glazing,24,14,[&,Side,X0,X1](float X,float U){FVector P=CabinPoint(FMath::Lerp(X0,X1,X),Side*FMath::Lerp(.992f,.807f,U));P.Y+=Side*.75f;P.Z+=.15f;return P;},
                [Side](float,float){return FVector(0,Side,.28f);});
        }
        for(int32 End=0;End<2;++End){const float X0=End?49.f:-119.f,X1=End?108.f:-70.f;
            Grid(Glazing,24,24,[&,X0,X1](float X,float U){FVector P=CabinPoint(FMath::Lerp(X0,X1,X),FMath::Lerp(-.755f,.755f,U));P.Z+=.55f;return P;},
                [End](float,float){return FVector(End?1.f:-1.f,0,1.f);});
        }
    }
    auto BodySide=[&](float X,float Z,float Side){const FVector P=ProfileAt(BodyProfile,X);const float Q=FMath::Clamp((float(P.Z)-12.f-Z)/FMath::Max(1.f,float(P.Z)-12.f-LowerEdge(X)),0.f,1.f);return FVector(X,Side*(P.Y*(1.f-.035f*Q)+.65f),Z);};
    {
        auto& Trim=SectionFor(Material(TEXT("vehicle_trim"),FLinearColor(.022f,.028f,.032f)));
        for(float Side:{-1.f,1.f}){
            // Separate doors, B pillar, window seals and a restrained sill molding.
            for(float X:{-97.f,-6.f,101.f}){TArray<FVector> P;for(int32 I=0;I<=12;++I){const float Z=FMath::Lerp(FMath::Max(33.f,LowerEdge(X)+2.f),float(ProfileAt(BodyProfile,X).Z)-12.3f,I/12.f);P.Add(BodySide(X,Z,Side));}Tube(Trim,P,.28f);}
            TArray<FVector> Sill,Belt;for(int32 I=0;I<=36;++I){const float X=FMath::Lerp(-99.f,103.f,I/36.f);Sill.Add(BodySide(X,FMath::Max(33.f,LowerEdge(X)+1.f),Side));FVector P=CabinPoint(X,Side*.998f);P.Y+=Side*.5f;Belt.Add(P);}Tube(Trim,Sill,.42f);Tube(Trim,Belt,.42f);
            for(int32 Door=0;Door<2;++Door){const float X0=Door?-.5f:-113.f,X1=Door?107.f:-10.f;TArray<FVector> Seal;
                for(int32 I=0;I<=24;++I){FVector P=CabinPoint(FMath::Lerp(X0,X1,I/24.f),Side*.807f);P.Y+=Side*.82f;P.Z+=.25f;Seal.Add(P);}Tube(Trim,Seal,.42f);}
            for(float X:{-49.f,57.f}){
                const FVector P=BodySide(X,82.f,Side);
                Add(Sphere,P,FVector(19,2.5f,5.5f),TEXT("vehicle_trim"),Rubber);
                Add(Sphere,P+FVector(0,Side*1.4f,.2f),FVector(15.5f,2.3f,3.f),TEXT("vehicle_metal"),FLinearColor(.62f,.66f,.68f));
            }
            Tube(Trim,{FVector(91,Side*83,99),FVector(90,Side*102,106)},2.1f,10);
            Add(Sphere,FVector(88,Side*105,108),FVector(25,16,13),TEXT("vehicle_body"),White,FRotator::ZeroRotator,true);
            Add(Sphere,FVector(77.3f,Side*105,108),FVector(1.6f,12.5f,8.5f),TEXT("vehicle_glass"),FLinearColor(.06f,.11f,.14f));
        }
        // Bonnet and trunk shut lines lie on the same curved painted surface.
        for(float End:{-1.f,1.f})for(float Side:{-1.f,1.f}){TArray<FVector> P;for(int32 I=0;I<=24;++I){const float X=End>0?FMath::Lerp(117.f,201.f,I/24.f):FMath::Lerp(-202.f,-125.f,I/24.f);FVector V=BodyPoint(X,Side*.60f);V.Z+=.2f;P.Add(V);}Tube(Trim,P,.24f);}
        for(float X:{-202.f,201.f}){TArray<FVector>P;for(int32 I=0;I<=24;++I){FVector V=BodyPoint(X,FMath::Lerp(-.60f,.60f,I/24.f));V.Z+=.2f;P.Add(V);}Tube(Trim,P,.24f);}
        for(float Side:{-1.f,1.f}){TArray<FVector>P;for(int32 I=0;I<=12;++I){FVector V=CabinPoint(FMath::Lerp(100.f,93.f,I/12.f),FMath::Lerp(Side*.70f,Side*.06f,I/12.f));V.Z+=1.f;P.Add(V);}Tube(Trim,P,.6f);}
    }

    auto EndSkin=[&](float Y,float Z,float End){
        auto Inside=[&](float X){const FVector P=ProfileAt(BodyProfile,X);const float A=FMath::Abs(Y)/float(P.Y),Shoulder=float(P.Z)-12.f;
            if(A>1.f||Z<29.f)return false;
            if(Z<Shoulder){const float Q=FMath::Clamp((Shoulder-Z)/FMath::Max(1.f,Shoulder-LowerEdge(X)),0.f,1.f);return FMath::Abs(Y)<=P.Y*(1.f-.035f*Q);}
            return Z<=P.Z-12.f*(1.f-FMath::Sqrt(FMath::Max(0.f,1.f-A*A)));};
        float X=End*218.f;
        for(int32 I=0;I<35;++I,X-=End*2.f)if(Inside(X)){if(I>0){float Outer=X+End*2.f;for(int32 Step=0;Step<8;++Step){const float Mid=(X+Outer)*.5f;if(Inside(Mid))X=Mid;else Outer=Mid;}}break;}
        return FVector(X+End*.5f,Y,Z);
    };
    auto EndPatch=[&](FVehicleSection& S,float End,float Y0,float Y1,float Z0,float Z1,float OutwardBias=0.f){
        Grid(S,20,6,[&,End,Y0,Y1,Z0,Z1,OutwardBias](float U,float V){FVector P=EndSkin(FMath::Lerp(Y0,Y1,U),FMath::Lerp(Z0,Z1,V),End);P.X+=End*OutwardBias;return P;},[End](float,float){return FVector(End,0,0);});
    };
    {
        auto& Trim=SectionFor(Material(TEXT("vehicle_trim"),FLinearColor(.022f,.028f,.032f)));
        EndPatch(Trim,1.f,-51,51,38,51);EndPatch(Trim,-1.f,-55,55,33,41);
        for(float End:{-1.f,1.f})for(float Side:{-1.f,1.f})EndPatch(Trim,End,Side*34,Side*78,57,69);
        for(int32 I=0;I<9;++I){const float Y=FMath::Lerp(-44.f,44.f,I/8.f);Add(Cube,EndSkin(Y,44,1)+FVector(1,0,0),FVector(.7f,1.2f,8.f),TEXT("vehicle_metal"),FLinearColor(.17f,.20f,.22f));}
    }
    {
        auto& Lamps=SectionFor(Material(TEXT("vehicle_headlamp"),FLinearColor(.78f,.85f,.92f)));
        for(float Side:{-1.f,1.f}){EndPatch(Lamps,1,Side*37,Side*76,60,65,.2f);TArray<FVector>P;for(int32 I=0;I<=20;++I){FVector V=EndSkin(Side*FMath::Lerp(38.f,76.f,I/20.f),66.f,1);V.X+=.4f;P.Add(V);}Tube(Lamps,P,.9f);}
    }
    {
        auto& Lamps=SectionFor(Material(TEXT("vehicle_taillamp"),FLinearColor(.60f,.025f,.028f)));
        for(float Side:{-1.f,1.f}){EndPatch(Lamps,-1,Side*35,Side*77,60,65,.2f);TArray<FVector>P;for(int32 I=0;I<=20;++I){FVector V=EndSkin(Side*FMath::Lerp(36.f,77.f,I/20.f),67.f,-1);V.X-=.4f;P.Add(V);}Tube(Lamps,P,.8f);}
    }
    for(float End:{-1.f,1.f}){Add(Cube,EndSkin(0,48,End)+FVector(End*.5f,0,0),FVector(1.5f,34,9),TEXT("vehicle_plate"),FLinearColor(.68f,.74f,.76f));Add(Cube,EndSkin(0,48,End)+FVector(End*1.4f,0,-.3f),FVector(.4f,27,1.6f),TEXT("vehicle_trim"),Rubber);}

    const TArray<FVector2D> TireProfile={FVector2D(-11,23.5f),FVector2D(-12,27),FVector2D(-10.5f,30),FVector2D(-7.5f,32.4f),FVector2D(-5.5f,33),FVector2D(-4.8f,32.1f),FVector2D(-4.1f,33),FVector2D(-1.8f,33.2f),FVector2D(-1.1f,32.3f),FVector2D(-.4f,33.2f),FVector2D(2.f,33.2f),FVector2D(2.7f,32.3f),FVector2D(3.4f,33.1f),FVector2D(5.5f,33),FVector2D(8,32.1f),FVector2D(10.5f,30),FVector2D(12,27),FVector2D(11,23.5f),FVector2D(-11,23.5f)};
    const TArray<FVector2D> RimProfile={FVector2D(10.5f,22),FVector2D(11.8f,22.5f),FVector2D(12.1f,23.4f),FVector2D(11.6f,24),FVector2D(9.9f,24),FVector2D(9.2f,23.4f),FVector2D(10.5f,22)};
    auto RevolveWheel=[&](FVehicleSection& S,const TArray<FVector2D>& Profile,float X,float Side){
        const int32 Start=S.Vertices.Num(),TriangleStart=S.Triangles.Num(),Angles=48;
        double Area=0.;for(int32 I=0;I<Profile.Num()-1;++I)Area+=Profile[I].X*Profile[I+1].Y-Profile[I+1].X*Profile[I].Y;
        const float Orientation=Area<0.?1.f:-1.f;
        for(const auto& R:Profile)for(int32 J=0;J<Angles;++J){const float A=2.f*PI*J/Angles;Vertex(S,FVector(X+R.Y*FMath::Cos(A),Side*(94.f+R.X),34.f+R.Y*FMath::Sin(A)),FVector2D(float(J)/Angles,R.X/24.f));}
        for(int32 I=0;I<Profile.Num()-1;++I)for(int32 J=0;J<Angles;++J){const int32 A=Start+I*Angles+J,B=Start+(I+1)*Angles+J,C=Start+(I+1)*Angles+(J+1)%Angles,D=Start+I*Angles+(J+1)%Angles;const float Angle=2.f*PI*(J+.5f)/Angles,Radial=(Profile[I+1].X-Profile[I].X)*Orientation,Axial=-(Profile[I+1].Y-Profile[I].Y)*Orientation;const FVector N(Radial*FMath::Cos(Angle),Side*Axial,Radial*FMath::Sin(Angle));Triangle(S,A,B,C,N);Triangle(S,A,C,D,N);}
        // Join coincident profile endpoints so the smooth rounded wall has no shading seam.
        const int32 Last=Start+(Profile.Num()-1)*Angles;
        for(int32 I=TriangleStart;I<S.Triangles.Num();++I){int32& Index=S.Triangles[I];if(Index>=Last&&Index<Last+Angles)Index=Start+Index-Last;}
    };
    for(float Side:{-1.f,1.f})for(float X:{-137.f,140.f}){
        RevolveWheel(SectionFor(Material(TEXT("vehicle_rubber"),FLinearColor(.026f,.031f,.035f))),TireProfile,X,Side);
        RevolveWheel(SectionFor(Material(TEXT("vehicle_metal"),FLinearColor(.62f,.66f,.68f))),RimProfile,X,Side);
        Add(Cylinder,FVector(X,Side*102.5f,34),FVector(40,40,1.8f),TEXT("vehicle_metal"),FLinearColor(.26f,.29f,.30f),FRotator(0,0,90));
        Add(Cylinder,FVector(X,Side*104.5f,34),FVector(14,14,3.f),TEXT("vehicle_trim"),Rubber,FRotator(0,0,90));
        Add(Cube,FVector(X+16,Side*101,38),FVector(8,5,18),TEXT("vehicle_caliper"),FLinearColor(.27f,.11f,.08f),FRotator(0,0,Side*8));
        auto& Metal=SectionFor(Material(TEXT("vehicle_metal"),FLinearColor(.62f,.66f,.68f)));
        for(int32 Spoke=0;Spoke<5;++Spoke)for(float Fork:{-.11f,.11f}){
            const float A=2.f*PI*Spoke/5.f+Fork;const FVector Radial(FMath::Cos(A),0,FMath::Sin(A)),Across(-FMath::Sin(A),0,FMath::Cos(A));
            const FVector Center(X,Side*106.5f,34);const TArray<FVector> P={Center+Radial*6.f-Across*1.4f,Center+Radial*21.8f-Across*1.1f,Center+Radial*21.8f+Across*1.1f,Center+Radial*6.f+Across*1.4f};
            const int32 Base=Metal.Vertices.Num();for(const FVector& V:P)Vertex(Metal,V);Triangle(Metal,Base,Base+1,Base+2,FVector(0,Side,0));Triangle(Metal,Base,Base+2,Base+3,FVector(0,Side,0));
            const FVector PolygonCenter=(P[0]+P[1]+P[2]+P[3])*.25f;
            for(int32 I=0;I<4;++I){const FVector P0=P[I],P1=P[(I+1)%4],Back(0,-Side*2.4f,0);const int32 V=Metal.Vertices.Num();Vertex(Metal,P0);Vertex(Metal,P1);Vertex(Metal,P1+Back);Vertex(Metal,P0+Back);const FVector N=(P0+P1)*.5f-PolygonCenter;Triangle(Metal,V,V+1,V+2,N);Triangle(Metal,V,V+2,V+3,N);}
        }
        Add(Sphere,FVector(X,Side*107.4f,34),FVector(11.5f,3.4f,11.5f),TEXT("vehicle_metal"),FLinearColor(.62f,.66f,.68f));
        for(int32 Bolt=0;Bolt<5;++Bolt){const float A=2.f*PI*Bolt/5.f;Add(Cylinder,FVector(X+4.4f*FMath::Cos(A),Side*109.3f,34+4.4f*FMath::Sin(A)),FVector(1.6f,1.6f,1.2f),TEXT("vehicle_metal"),FLinearColor(.31f,.34f,.36f),FRotator(0,0,90));}
    }

    // This anchor is also used by BuildBay's connected gun and must remain exact.
    Add(Sphere,FVector(176,-86.5f,72),FVector(23,6,18),TEXT("vehicle_body"),White,FRotator::ZeroRotator,true);
    Add(Cube,FVector(176,-88,72),FVector(18,1.5f,14),TEXT("vehicle_trim"),Rubber);
    Add(Cylinder,FVector(176,-89,72),FVector(8.8f,8.8f,1.2f),TEXT("vehicle_rubber"),Rubber,FRotator(0,0,90));

    // A coarse, invisible shell preserves car selection without cooking every
    // visual triangle for the bounded vehicle pool. No per-frame mesh rebuilds.
    FVehicleSection Picking;
    Grid(Picking,24,12,[&](float X,float U){return BodyPoint(FMath::Lerp(-218.f,218.f,X),2.f*U-1.f);},
        [](float,float U){return FVector(0,2.f*U-1.f,2.f*(1.f-FMath::Abs(2.f*U-1.f)));});
    Grid(Picking,20,10,[&](float X,float U){return CabinPoint(FMath::Lerp(-125.f,111.f,X),2.f*U-1.f);},
        [](float,float U){return FVector(0,2.f*U-1.f,2.f*(1.f-FMath::Abs(2.f*U-1.f)));});
    for(float End:{-1.f,1.f}){const int32 Center=Vertex(Picking,FVector(End*218.f,0,43));int32 Prev=INDEX_NONE;
        for(int32 I=0;I<=12;++I){const int32 Next=Vertex(Picking,BodyPoint(End*218.f,-1.f+I/6.f));if(Prev!=INDEX_NONE)Triangle(Picking,Center,Prev,Next,FVector(End,0,0));Prev=Next;}}

    auto* Surface=NewObject<UProceduralMeshComponent>(this,NextName(TEXT("VehicleSurface")));
    Surface->SetupAttachment(Vehicle.Root);Surface->SetMobility(EComponentMobility::Movable);
    // Finish this small collision shell before exposing the slot to ray picking.
    Surface->bUseAsyncCooking=false;Surface->bUseComplexAsSimpleCollision=true;
    for(int32 I=0;I<Sections.Num();++I){
        const auto& S=Sections[I];TArray<FVector> Normals;Normals.Init(FVector::ZeroVector,S.Vertices.Num());
        for(int32 T=0;T+2<S.Triangles.Num();T+=3){const int32 A=S.Triangles[T],B=S.Triangles[T+1],C=S.Triangles[T+2];const FVector N=FVector::CrossProduct(S.Vertices[C]-S.Vertices[A],S.Vertices[B]-S.Vertices[A]);Normals[A]+=N;Normals[B]+=N;Normals[C]+=N;}
        TArray<FProcMeshTangent> Tangents;Tangents.Reserve(Normals.Num());
        for(FVector& N:Normals){N=N.IsNearlyZero()?FVector::UpVector:N.GetSafeNormal();const FVector Ref=FMath::Abs(N.X)<.9f?FVector::ForwardVector:FVector::RightVector;Tangents.Add(FProcMeshTangent((Ref-N*FVector::DotProduct(Ref,N)).GetSafeNormal(),false));}
        Surface->CreateMeshSection_LinearColor(I,S.Vertices,S.Triangles,Normals,S.UV,TArray<FLinearColor>(),Tangents,false);
        Surface->SetMaterial(I,S.Mat);
    }
    Surface->CreateMeshSection_LinearColor(Sections.Num(),Picking.Vertices,Picking.Triangles,TArray<FVector>(),Picking.UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),true);
    Surface->SetMaterial(Sections.Num(),Vehicle.BodyMaterial);Surface->SetMeshSectionVisible(Sections.Num(),false);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);Surface->SetCollisionResponseToAllChannels(ECR_Ignore);Surface->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);Surface->SetGenerateOverlapEvents(false);
    Surface->RegisterComponent();AddInstanceComponent(Surface);OwnedComponents.Add(Surface);Vehicle.Parts.Add(Surface);
    Vehicle.PickingSurface=Surface;
    Vehicle.Root->SetVisibility(false,true);
    Vehicles.Add(MoveTemp(Vehicle));
}

void ALabStationInterior::ReadSessions(const TSharedPtr<FJsonObject>& Station) {
    const auto* Rows=Array(Station,TEXT("vehicles"));
    if(!Rows) return;
    // Bound parsing as well as rendering, so an accidental unbounded feed cannot allocate unlimited state.
    const int32 Count=FMath::Min(4096,Rows->Num());
    TSet<FString> Seen;
    for(int32 I=0;I<Count;++I) {
        const auto Row=(*Rows)[I].IsValid()?(*Rows)[I]->AsObject():nullptr;
        if(!Row) continue;
        FLabInteriorSession Session;
        Session.Id=String(Row,TEXT("id"),FString::Printf(TEXT("vehicle-%d"),I+1));
        Session.BayId=String(Row,TEXT("bay_id"));
        Session.Record=Row;Session.WaitingOnly=LabVehicleUnserved(Row);
        if(Seen.Contains(Session.Id) || (!Session.WaitingOnly&&FindBay(Session.BayId)==INDEX_NONE)) continue;
        Session.Arrive=Number(Row,TEXT("arrival_min"),0.f);
        Session.Enter=Number(Row,TEXT("enter_min"),Session.Arrive);
        Session.ChargeStart=Number(Row,TEXT("start_min"),Session.Enter);
        Session.ChargeEnd=Number(Row,TEXT("end_min"),Session.ChargeStart);
        Session.Depart=Number(Row,TEXT("leave_min"),Session.ChargeEnd);
        Session.Exit=Session.Depart+1.f;
        if(Session.Arrive>Session.Enter || Session.Enter>Session.ChargeStart || Session.ChargeStart>Session.ChargeEnd || Session.ChargeEnd>Session.Depart) continue;
        Session.BatteryKWh=FMath::Max(1.f,Number(Row,TEXT("battery_kwh"),60.f));
        Session.InitialKWh=FMath::Clamp(Number(Row,TEXT("initial_kwh"),12.f),0.f,Session.BatteryKWh);
        Session.DeliveredKWh=FMath::Clamp(Number(Row,TEXT("delivered_kwh"),0.f),0.f,Session.BatteryKWh-Session.InitialKWh);
        Session.PowerKW=FMath::Max(0.f,Number(Row,TEXT("power_kw"),Session.WaitingOnly?0.f:Bays[FindBay(Session.BayId)].PowerKW));
        const FString Category=String(Row,TEXT("category"));
        if(Category==TEXT("taxi")) Session.Color=FLinearColor(.87f,.63f,.18f);
        else if(Category==TEXT("public")) Session.Color=FLinearColor(.23f,.55f,.56f);
        const FString Color=String(Row,TEXT("color"));
        if(!Color.IsEmpty()) Session.Color=FLinearColor::FromSRGBColor(FColor::FromHex(Color));
        Seen.Add(Session.Id);
        Sessions.Add(MoveTemp(Session));
    }
    Sessions.Sort([](const FLabInteriorSession& A,const FLabInteriorSession& B) { return A.Arrive==B.Arrive?A.Id<B.Id:A.Arrive<B.Arrive; });
}

int32 ALabStationInterior::FindBay(const FString& Id) const {
    return Bays.IndexOfByPredicate([&](const FLabInteriorBay& Bay) { return Bay.Id==Id; });
}

void ALabStationInterior::SetBayState(FLabInteriorBay& Bay,const FString& State,float SOC,float PowerKW) {
    const bool Connected=State==TEXT("charging");
    const FLinearColor Color=State==TEXT("fault")?FLinearColor(.8f,.12f,.08f):Connected?FLinearColor(.16f,.60f,.37f):State==TEXT("complete")?Yellow:State==TEXT("reserved")?Blue:FLinearColor(.40f,.54f,.58f);
    if(Bay.LampMaterial) Bay.LampMaterial->SetVectorParameterValue(TEXT("Tint"),Color);
    if(Bay.ScreenText) {
        const FString Text=State==TEXT("fault")?TEXT("PAUSED\n0 kW"):Connected?FString::Printf(TEXT("%.0f%%\n%.0f kW"),SOC*100.f,PowerKW):State==TEXT("complete")?TEXT("DONE\n0 kW"):State==TEXT("reserved")?TEXT("ARRIVING"):FString::Printf(TEXT("READY\n%.0f kW"),PairedCabinets?0.f:Bay.PowerKW);
        if(Bay.ScreenText->Text.ToString()!=Text) Bay.ScreenText->SetText(FText::FromString(Text));
    }
    if(Bay.Connected!=Connected) {
        Bay.Connected=Connected;
        if(Bay.ConnectedCable) Bay.ConnectedCable->SetVisibility(Connected);
        GunVisibility(Bay.ConnectedGun,Connected);
        GunVisibility(Bay.DockedGun,!Connected);
        for(auto* RestingCable:Bay.RestingCables) if(RestingCable) RestingCable->SetVisibility(!Connected);
    }
}

void ALabStationInterior::PlaceVehicle(FLabInteriorVehicle& Vehicle,const FLabInteriorSession& Session,float Minute,int32 QueueSlot) {
    const auto& Bay=Bays[Session.WaitingOnly?0:FindBay(Session.BayId)];
    const FVector Queue=QueuePositions.IsEmpty()?FVector(AccessCorridor,-SiteDepth*.45f,0):QueuePositions[FMath::Clamp(QueueSlot,0,QueuePositions.Num()-1)];
    FVector Position=Bay.Center;
    FRotator Rotation(0,Bay.Facing,0);
    if(Minute<Session.Enter) {
        Position=Queue;
        Rotation=FRotator::ZeroRotator;
    } else if(Minute<Session.ChargeStart) {
        const TArray<FVector> Path={Queue,FVector(AccessCorridor,Queue.Y,0),FVector(AccessCorridor,0,0),FVector(Bay.Center.X,0,0),Bay.Center};
        const float Alpha=(Minute-Session.Enter)/FMath::Max(.001f,Session.ChargeStart-Session.Enter);
        Position=FollowPath(Path,Alpha,Rotation);
    } else if(Minute>=Session.Depart) {
        const TArray<FVector> Path=Session.WaitingOnly?TArray<FVector>{Queue,FVector(-SiteWidth*.5f-400,Queue.Y,0)}:TArray<FVector>{Bay.Center,FVector(Bay.Center.X,0,0),FVector(-SiteWidth*.5f-400,0,0)};
        Position=FollowPath(Path,(Minute-Session.Depart)/FMath::Max(.001f,Session.Exit-Session.Depart),Rotation);
        if(FMath::Abs(Position.Y)>1.f) Rotation=FRotator(0,Bay.Facing,0);
    }
    Vehicle.Root->SetRelativeLocationAndRotation(Position,Rotation);
    if(Vehicle.Id!=Session.Id) {
        Vehicle.Id=Session.Id;
        const FName Tag(*(TEXT("interior:vehicle:")+Session.Id));
        for(auto* PartMesh:Vehicle.Parts) {
            PartMesh->ComponentTags.Reset();
            PartMesh->ComponentTags.Add(Tag);
        }
        if(Vehicle.BodyMaterial) Vehicle.BodyMaterial->SetVectorParameterValue(TEXT("Tint"),Session.Color);
    }
    if(!Vehicle.Visible) {
        Vehicle.Visible=true;
        Vehicle.Root->SetVisibility(true,true);
        for(auto* PartMesh:Vehicle.Parts) {
            PartMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            PartMesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
        }
    }
}

void ALabStationInterior::UpdateSimulation(float Minute) {
    if(!FMath::IsFinite(Minute)) return;
    if(VisualMotion){UpdateVisualSimulation(Minute);return;}
    TArray<FString> States;
    TArray<float> SOCs, Powers;
    bool Fault=false;const TArray<TSharedPtr<FJsonValue>>* Events=nullptr;
    if(StationData&&StationData->TryGetArrayField(TEXT("faults"),Events))for(const auto& E:*Events){auto Event=E->AsObject();if(Event->GetNumberField(TEXT("time"))<=Minute)Fault=Event->GetStringField(TEXT("kind"))==TEXT("fault");}
    States.Init(Fault?TEXT("fault"):TEXT("ready"),Bays.Num());
    SOCs.Init(0.f,Bays.Num());
    Powers.Init(0.f,Bays.Num());
    TArray<const FLabInteriorSession*> Occupying, Waiting, Leaving;
    TSet<FString> OccupiedBays;
    int32 Conflicts=0;
    for(const auto& Session:Sessions) {
        if(Minute<Session.Arrive || Minute>=Session.Exit) continue;
        const int32 BayIndex=FindBay(Session.BayId);
        if(BayIndex==INDEX_NONE){if(Session.WaitingOnly){if(Minute<Session.Depart)Waiting.Add(&Session);else Leaving.Add(&Session);}continue;}
        // Reject simultaneous occupancy rather than drawing two cars into the same space.
        if(Minute>=Session.Enter && Minute<Session.Depart) {
            if(OccupiedBays.Contains(Session.BayId)) { ++Conflicts; continue; }
            OccupiedBays.Add(Session.BayId);
            States[BayIndex]=Minute<Session.ChargeStart?TEXT("reserved"):Minute<Session.ChargeEnd?(Fault?TEXT("fault"):TEXT("charging")):TEXT("complete");
            const float Alpha=FMath::Clamp((Minute-Session.ChargeStart)/FMath::Max(.001f,Session.ChargeEnd-Session.ChargeStart),0.f,1.f);
            SOCs[BayIndex]=FMath::Clamp(float(LabVehicleEnergy(Session.Record,Minute)/Session.BatteryKWh),0.f,1.f);
            Powers[BayIndex]=LabVehiclePower(Session.Record,Minute);
            Occupying.Add(&Session);
        } else if(Minute<Session.Enter) Waiting.Add(&Session);
        else Leaving.Add(&Session);
    }
    // Draw every occupied bay before queuing and departing vehicles consume the bounded pool.
    int32 Slot=0;
    for(const auto* Session:Occupying) if(Slot<Vehicles.Num()) PlaceVehicle(Vehicles[Slot++],*Session,Minute,0);
    for(int32 I=0;I<Waiting.Num() && I<QueuePositions.Num();++I) if(Slot<Vehicles.Num()) PlaceVehicle(Vehicles[Slot++],*Waiting[I],Minute,I);
    for(const auto* Session:Leaving) if(Slot<Vehicles.Num()) PlaceVehicle(Vehicles[Slot++],*Session,Minute,0);
    const int32 Overflow=Occupying.Num()+Waiting.Num()+Leaving.Num()-Slot;
    if(OverflowLabel) {
        const FString Text=Overflow>0?FString::Printf(TEXT("+%d VEHICLES OUTSIDE VIEW"),Overflow):Conflicts>0?FString::Printf(TEXT("%d OVERLAPPING SESSIONS OMITTED"),Conflicts):FString();
        if(OverflowLabel->Text.ToString()!=Text) OverflowLabel->SetText(FText::FromString(Text));
    }
    for(int32 I=0;I<Bays.Num();++I) SetBayState(Bays[I],States[I],SOCs[I],Powers[I]);
    for(;Slot<Vehicles.Num();++Slot) {
        auto& Vehicle=Vehicles[Slot];
        if(!Vehicle.Visible) continue;
        Vehicle.Visible=false;
        Vehicle.Id.Reset();
        Vehicle.Root->SetVisibility(false,true);
        for(auto* PartMesh:Vehicle.Parts) {
            PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            PartMesh->ComponentTags.Reset();
        }
    }
    UpdateSelectionFrame();
}

void ALabStationInterior::SetSelection(const FString& Selection) {
    Selected=Selection;
    Selected.RemoveFromStart(TEXT("interior:"));
    UpdateSelectionFrame();
}

void ALabStationInterior::UpdateSelectionFrame() {
    if(!SelectionOutline) return;
    FVector Center=FVector::ZeroVector, Size=FVector::ZeroVector;
    FRotator Rotation=FRotator::ZeroRotator;
    bool Found=false;
    FString Id=Selected;
    const bool IsVehicle=Id.RemoveFromStart(TEXT("vehicle:"));
    Id.RemoveFromStart(TEXT("bay:"));
    const bool IsCharger=Id.RemoveFromStart(TEXT("charger:"));
    if(!IsVehicle) {
        const int32 Index=FindBay(Id);
        if(Index!=INDEX_NONE) {
            if(IsCharger) {
                const bool Slow=Bays[Index].Kind==TEXT("slow");
                Center=Bays[Index].Charger+FVector(0,0,9);
                Size=FVector((Slow?46.f:76.f)+48.f,(Slow?43.f:58.f)+50.f,3);
            } else {
                Center=Bays[Index].Center+FVector(0,0,9);
                Size=FVector(BayWidth+14,BayLength+14,3);
            }
            Found=true;
        }
    }
    if(!Found) for(const auto& Vehicle:Vehicles) {
        if(Vehicle.Visible && Vehicle.Id==Id) {
            Center=Vehicle.Root->GetRelativeLocation()+FVector(0,0,9);
            Size=FVector(480,226,3);
            Rotation=Vehicle.Root->GetRelativeRotation();
            Found=true;
            break;
        }
    }
    SelectionOutline->SetVisibility(Found);
    if(!Found) return;
    SelectionOutline->ClearInstances();
    auto Add=[&](FVector Offset,FVector Dimensions) {
        SelectionOutline->AddInstance(FTransform(Rotation,Center+Rotation.RotateVector(Offset),Dimensions/100.f));
    };
    Add(FVector(0,-Size.Y*.5f,0),FVector(Size.X,5,3));
    Add(FVector(0,Size.Y*.5f,0),FVector(Size.X,5,3));
    Add(FVector(-Size.X*.5f,0,0),FVector(5,Size.Y,3));
    Add(FVector(Size.X*.5f,0,0),FVector(5,Size.Y,3));
}

void ALabStationInterior::SetCanopyVisible(bool Visible) {
    CanopyVisible=Visible;
    for(auto* Component:CanopyComponents) if(Component) Component->SetVisibility(Visible,true);
}

FVector ALabStationInterior::OverviewFocus() const {
    return GetActorTransform().TransformPosition(FVector(0,SiteCenterY,100));
}
FVector ALabStationInterior::FootprintCenter() const {
    return FVector(0,SiteCenterY,0);
}
FVector2D ALabStationInterior::FootprintExtent() const {
    return FVector2D(SiteWidth*.5f+9.f,SiteDepth*.5f+9.f);
}
FVector ALabStationInterior::EntryFocus() const {
    FVector Center=FVector::ZeroVector;
    int32 Count=0;
    for(const auto& Bay:Bays) if(Bay.Facing>0) { Center+=Bay.Center; ++Count; }
    if(Count>0) Center/=Count;
    Center.Y-=210.f;
    Center.Z=115.f;
    return GetActorTransform().TransformPosition(Center);
}
float ALabStationInterior::EntryDistance() const {
    float MinX=0.f,MaxX=0.f;
    for(const auto& Bay:Bays) if(Bay.Facing>0) { MinX=FMath::Min(MinX,float(Bay.Center.X)); MaxX=FMath::Max(MaxX,float(Bay.Center.X)); }
    // Preserve room around the charging row when entering from a high city view.
    // Individual bay and charger buttons provide the closer detail framing.
    return FMath::Clamp((MaxX-MinX+BayWidth)*3.f,6000.f,9000.f);
}
FVector ALabStationInterior::QueueFocus() const {
    FVector Center=FVector::ZeroVector;
    for(const auto& Position:QueuePositions) Center+=Position;
    if(!QueuePositions.IsEmpty()) Center/=QueuePositions.Num();
    return GetActorTransform().TransformPosition(Center+FVector(0,0,80));
}
FVector ALabStationInterior::BayFocus(const FString& Id) const {
    const int32 Index=FindBay(Id);
    return Index!=INDEX_NONE?GetActorTransform().TransformPosition(Bays[Index].Center+FVector(0,0,100)):OverviewFocus();
}
FVector ALabStationInterior::VehicleFocus(const FString& Id) const {
    for(const auto& Vehicle:Vehicles) if(Vehicle.Visible && Vehicle.Id==Id) return Vehicle.Root->GetComponentLocation()+FVector(0,0,95);
    return OverviewFocus();
}
FVector ALabStationInterior::ChargerFocus(const FString& Id) const {
    const int32 Index=FindBay(Id);
    return Index!=INDEX_NONE?GetActorTransform().TransformPosition(Bays[Index].Charger+FVector(0,0,125)):OverviewFocus();
}

TArray<FLabInteriorMarker> ALabStationInterior::ObjectMarkers() const {
    TArray<FLabInteriorMarker> Markers;
    if(IsHidden()) return Markers;
    Markers.Reserve(Bays.Num()+Vehicles.Num());
    const FTransform Transform=GetActorTransform();
    for(const auto& Bay:Bays) {
        const bool Slow=Bay.Kind==TEXT("slow");
        const float Height=Slow?154.f:172.f,Depth=Slow?43.f:58.f;
        const float Side=Bay.Facing>0?1.f:-1.f;
        auto& Marker=Markers.AddDefaulted_GetRef();
        Marker.Key=TEXT("interior:charger:")+Bay.Id;
        Marker.Id=Bay.Id;
        Marker.Label=Bay.Label;
        Marker.Anchor=Transform.TransformPosition(Bay.Charger+FVector(0,0,18.f+Height+50.f));
        Marker.HitPoint=Transform.TransformPosition(Bay.Charger+FVector(0,-Side*(Depth*.5f+6.f),Slow?127.f:143.f));
        if(VisualMotion&&PairedCabinets){const int BayIndex=FindBay(Bay.Id);Marker.HitPoint=Transform.TransformPosition(Bay.Charger+FVector(BayIndex%2==0?-29:29,-Side*42,141));}
    }
    for(const auto& Vehicle:Vehicles) {
        if(!Vehicle.Visible || Vehicle.Id.IsEmpty() || !Vehicle.Root || !Vehicle.Root->IsVisible()) continue;
        auto& Marker=Markers.AddDefaulted_GetRef();
        Marker.Key=TEXT("interior:vehicle:")+Vehicle.Id;
        Marker.Id=Vehicle.Id;
        Marker.Label=Vehicle.Id;
        int32 Separator=INDEX_NONE;
        if(Marker.Label.FindLastChar(TEXT('_'),Separator)) Marker.Label=Marker.Label.Mid(Separator+1);
        Marker.Label.RemoveFromStart(TEXT("v"));
        Marker.Vehicle=true;
        Marker.Anchor=Vehicle.Root->GetComponentLocation()+FVector(0,0,175.f);
        Marker.HitPoint=Vehicle.Root->GetComponentLocation()+FVector(0,0,125.f);
    }
    return Markers;
}
