#include "LabWorld.h"
#include "LabEvent.h"
#include "LabInterface.h"
#include "LabStationInterior.h"
#include "GameFramework/GameUserSettings.h"
#include "Camera/CameraComponent.h"
#include "LabBackdropComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "GameFramework/PlayerController.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IHttpRequest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace {
TSharedPtr<FJsonObject> ObjectField(const TSharedPtr<FJsonObject>& Object,const FString& Key){
    const TSharedPtr<FJsonObject>* Value=nullptr;
    return Object&&Object->TryGetObjectField(Key,Value)&&Value&&Value->IsValid()?*Value:nullptr;
}
float SeriesValue(const TSharedPtr<FJsonObject>& Object,const FString& Key,float Minute){
    const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
    if(!Object||!Object->TryGetArrayField(Key,Values)||!Values||Values->IsEmpty())return 0;
    const auto& Value=(*Values)[FMath::Clamp((int32)(Minute/30),0,Values->Num()-1)];double Number=0;
    return Value.IsValid()&&Value->TryGetNumber(Number)?Number:0;
}
TSharedPtr<FJsonObject> Load(const FString& Path) {
    FString Text; TSharedPtr<FJsonObject> Object;
    if(FFileHelper::LoadFileToString(Text,*Path)) FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Object);
    return Object;
}
FVector Point(const TSharedPtr<FJsonValue>& V,float Z=0) {
    const auto& A=V->AsArray(); return FVector(A[0]->AsNumber()*100,-A[1]->AsNumber()*100,Z);
}
TArray<FVector> Points(const TArray<TSharedPtr<FJsonValue>>& A,float Z=0) {
    TArray<FVector> Out; for(const auto& P:A) Out.Add(Point(P,Z)); return Out;
}
FVector Along(const TArray<FVector>& Path,float T,FVector* Direction=nullptr) {
    if(Path.Num()<2) return Path.Num()?Path[0]:FVector::ZeroVector;
    double Length=0; for(int32 I=1;I<Path.Num();I++) Length+=FVector::Distance(Path[I-1],Path[I]);
    double Remaining=FMath::Clamp(T,0.f,1.f)*Length;
    for(int32 I=1;I<Path.Num();I++) {
        double Segment=FVector::Distance(Path[I-1],Path[I]);
        if(Remaining<=Segment || I==Path.Num()-1) {
            if(Direction) *Direction=(Path[I]-Path[I-1]).GetSafeNormal();
            return FMath::Lerp(Path[I-1],Path[I],FMath::Clamp(Remaining/FMath::Max(1.,Segment),0.,1.));
        }
        Remaining-=Segment;
    }
    return Path.Last();
}
FLinearColor RegionColor(int32 R) {
    const FLinearColor C[]={FLinearColor::FromSRGBColor(FColor(89,189,213)),FLinearColor::FromSRGBColor(FColor(111,145,232)),FLinearColor::FromSRGBColor(FColor(179,157,222))};
    return C[FMath::Clamp(R,0,2)];
}
}

ALabWorld::ALabWorld() {
    PrimaryActorTick.bCanEverTick=true;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")); Camera->SetupAttachment(RootComponent);
    Camera->SetFieldOfView(42); Camera->PostProcessSettings.bOverride_AutoExposureMethod=true;
    Camera->PostProcessSettings.AutoExposureMethod=EAutoExposureMethod::AEM_Manual;
    Camera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Camera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    InteriorFill=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("StationFill"));InteriorFill->SetupAttachment(RootComponent);
    InteriorFill->SetMobility(EComponentMobility::Movable);
    InteriorFill->SetRelativeRotation(FRotator(-28,130,0));InteriorFill->SetIntensity(.6f);InteriorFill->SetLightColor(FLinearColor(.82f,.9f,1.f));
    InteriorFill->SetCastShadows(false);InteriorFill->SetVisibility(true);
}

UMaterialInstanceDynamic* ALabWorld::Mat(FLinearColor Color) {
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Studio.M_Studio"));
    if(!Base)Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Lab.M_Lab"));
    auto* Dynamic=UMaterialInstanceDynamic::Create(Base,this);
    if(Dynamic) Dynamic->SetVectorParameterValue(TEXT("Tint"),Color);
    return Dynamic;
}
UInstancedStaticMeshComponent* ALabWorld::Instances(const FString& Name,FLinearColor Color) {
    auto* Mesh=NewObject<UInstancedStaticMeshComponent>(this,*Name);
    Mesh->SetupAttachment(RootComponent); Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetMaterial(0,Mat(Color)); Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetMobility(EComponentMobility::Movable); Mesh->RegisterComponent(); AddInstanceComponent(Mesh);
    return Mesh;
}
UStaticMeshComponent* ALabWorld::Box(const FString& Name,FVector Position,FVector Size,FLinearColor Color) {
    const bool Backdrop=(Name==TEXT("Base")||Name.StartsWith(TEXT("Cell_")))&&!FParse::Param(FCommandLine::Get(),TEXT("LabLegacyBackdrop"));
    UStaticMeshComponent* Mesh=Backdrop?NewObject<ULabBackdropComponent>(this,*Name):NewObject<UStaticMeshComponent>(this,*Name);Mesh->SetupAttachment(RootComponent);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Backdrop?TEXT("/Engine/BasicShapes/Plane.Plane"):TEXT("/Engine/BasicShapes/Cube.Cube")));
    if(Backdrop){Position.Z+=Name==TEXT("Base")?500.f:5.f;Mesh->SetCastShadow(false);Mesh->bUseAsOccluder=false;}

    Mesh->SetMaterial(0,Mat(Color)); Mesh->SetWorldLocation(Position); Mesh->SetWorldScale3D(Size);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); Mesh->RegisterComponent(); AddInstanceComponent(Mesh);
    return Mesh;
}
void ALabWorld::BeginPlay() {
    Super::BeginPlay();
    DataDir=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("../../output"));
    if(!FPaths::FileExists(DataDir/TEXT("scene.json")))
        DataDir=FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::BaseDir())/TEXT("../../../Computation/output"));
    FParse::Value(FCommandLine::Get(),TEXT("LabData="),DataDir);
    Scene=Load(DataDir/TEXT("scene.json"));
    if(!Scene.IsValid()) { Status=TEXT("无法读取场景数据。请用启动脚本运行。 "); return; }
    Moscow=Scene->GetStringField(TEXT("city"))==TEXT("Moscow");
    if(Moscow){Plan=TEXT("peak_fixed");Node=TEXT("root");Selected=TEXT("s23");Minute=1110;Distance=RenderDistance=CityDistance=10000000;GridVisible=false;}
    StationPlacements=Load(DataDir/TEXT("station_placements.json"));
    BuildScene();
    auto* PC=GetWorld()->GetFirstPlayerController();
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetViewTarget(this); PC->bShowMouseCursor=true;
    PC->bEnableClickEvents=true;
    FInputModeGameAndUI InputMode;
    InputMode.SetHideCursorDuringCapture(false);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(InputMode);
    Result=Load(DataDir/(Moscow?TEXT("replay_peak_fixed_root.json"):TEXT("replay_joint_y28.json"))); if(Result) AcceptResult(Result);
    Token=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    int32 Port=8766;FParse::Value(FCommandLine::Get(),TEXT("LabPort="),Port);
    Endpoint=FString::Printf(TEXT("http://127.0.0.1:%d"),Port);
    FString BackendPath=FPaths::ConvertRelativePathToFull(DataDir/TEXT("../dist/HarbinRuntime/HarbinRuntime.exe"));
    if(!FPaths::FileExists(BackendPath))
        BackendPath=FPaths::ConvertRelativePathToFull(DataDir/TEXT("../HarbinRuntime.exe"));
    FParse::Value(FCommandLine::Get(),TEXT("LabBackend="),BackendPath);
    if(FPaths::FileExists(BackendPath)) {
        FString Args=FString::Printf(TEXT("--port %d --token %s"),Port,*Token);
        if(Moscow)Args+=FString::Printf(TEXT(" --data \"%s\""),*DataDir);
        Backend=FPlatformProcess::CreateProc(*BackendPath,*Args,true,true,true,nullptr,0,nullptr,nullptr);
        Status=Backend.IsValid()?TEXT("离线回放已就绪，计算服务正在启动"):TEXT("计算服务未启动；回放仍可使用");
    } else Status=TEXT("离线回放模式：尚未找到本地计算程序");
    UpdateCamera();
    Playing=FParse::Param(FCommandLine::Get(),TEXT("LabAutoplay"));
    LoadPlanning();
    LoadFiveStory();
    UE_LOG(LogTemp,Display,TEXT("Harbin scene ready: %d cells, %d buildings, %d sites"),Scene->GetArrayField(TEXT("zones")).Num(),Scene->GetArrayField(TEXT("buildings")).Num(),StationMarkers.Num());
}
void ALabWorld::EndPlay(const EEndPlayReason::Type Reason) {
    if(Backend.IsValid()) { FPlatformProcess::TerminateProc(Backend,true); FPlatformProcess::CloseProc(Backend); }
    Super::EndPlay(Reason);
}
void ALabWorld::BuildScene() {
    auto* Ground=Box(TEXT("Base"),FVector(0,0,-600),Moscow?FVector(70000,70000,10):FVector(8000,8000,10),FLinearColor(.008,.013,.023));
    for(const auto& Value:Scene->GetArrayField(TEXT("zones"))) {
        auto Z=Value->AsObject(); auto P=Points(Z->GetArrayField(TEXT("polygon")));
        FBox Bounds(P); const auto Color=RegionColor(Z->GetIntegerField(TEXT("region")))*.65f+FLinearColor(.055,.07,.07,0);
        auto* Floor=Box(FString::Printf(TEXT("Cell_%d"),Z->GetIntegerField(TEXT("id"))),Bounds.GetCenter()+FVector(0,0,5),FVector(Bounds.GetSize().X/100-1,Bounds.GetSize().Y/100-1,.1),Color);
        ZoneMaterials.Add(Z->GetIntegerField(TEXT("id")),Cast<UMaterialInstanceDynamic>(Floor->GetMaterial(0)));
    }
    auto* Roads=Instances(TEXT("Roads"),FLinearColor(.065,.087,.105));
    CityRoads=Roads;
    auto* Curbs=Instances(TEXT("Road edges"),FLinearColor(.15,.21,.28));
    auto* Markings=Instances(TEXT("Road markings"),FLinearColor(.42,.53,.62));
    for(const auto& V:Scene->GetArrayField(TEXT("roads"))) {
        auto R=V->AsObject(); auto P=Points(R->GetArrayField(TEXT("points")),35);
        const float W=R->GetNumberField(TEXT("width"));
        for(int I=1;I<P.Num();I++) {
            FVector Delta=P[I]-P[I-1]; FTransform T(Delta.Rotation(),(P[I]+P[I-1])*.5,FVector(Delta.Size()/100,W,.25));
            FTransform Edge=T;Edge.AddToTranslation(FVector(0,0,-18));Edge.SetScale3D(FVector(Delta.Size()/100,W+1.6,.12));Curbs->AddInstance(Edge);
            Roads->AddInstance(T);
            if(W>7) { T.SetLocation(T.GetLocation()+FVector(0,0,16)); T.SetScale3D(FVector(Delta.Size()/100,.15,.015)); Markings->AddInstance(T); }
        }
    }
    // One procedural section keeps several thousand real building footprints inexpensive.
    TArray<FVector> Vertices; TArray<int32> Triangles;
    const TSharedPtr<FJsonObject>* Render=nullptr;
    Scene->TryGetObjectField(TEXT("render_meshes"),Render);
    TSharedPtr<FJsonObject> Roof=Render?(*Render)->GetObjectField(TEXT("roof_triangles")):nullptr;
    for(const auto& V:Scene->GetArrayField(TEXT("buildings"))) {
        auto B=V->AsObject(); auto P=Points(B->GetArrayField(TEXT("points")),50);
        if(P.Num()>2 && P[0].Equals(P.Last(),.1)) P.Pop();
        if(P.Num()<3) continue;
        int32 Start=Vertices.Num(),N=P.Num(); float H=B->GetNumberField(TEXT("height"))*100;
        Vertices.Append(P); for(const auto& Q:P) Vertices.Add(Q+FVector(0,0,H));
        for(int32 I=0;I<N;I++) { int32 A=Start+I,C=Start+(I+1)%N; Triangles.Append({A,C,C+N,A,C+N,A+N}); }
        const TArray<TSharedPtr<FJsonValue>>* Indices=nullptr;
        if(Roof && Roof->TryGetArrayField(B->GetStringField(TEXT("id")),Indices))
            for(int32 I=0;I+2<Indices->Num();I+=3) Triangles.Append({Start+N+(int32)(*Indices)[I+2]->AsNumber(),Start+N+(int32)(*Indices)[I+1]->AsNumber(),Start+N+(int32)(*Indices)[I]->AsNumber()});
    }
    auto* Buildings=NewObject<UProceduralMeshComponent>(this,TEXT("OSM Buildings")); Buildings->SetupAttachment(RootComponent);
    TArray<FVector> Normals; TArray<FVector2D> UV; TArray<FProcMeshTangent> Tangents;
    UV.SetNumZeroed(Vertices.Num()); UKismetProceduralMeshLibrary::CalculateTangentsForMesh(Vertices,Triangles,UV,Normals,Tangents);
    Buildings->CreateMeshSection_LinearColor(0,Vertices,Triangles,Normals,UV,TArray<FLinearColor>(),Tangents,false);
    Buildings->SetMaterial(0,Mat(FLinearColor(.075,.098,.14))); Buildings->RegisterComponent(); AddInstanceComponent(Buildings);
    CityBuildings=Buildings;
    for(const auto& V:Scene->GetArrayField(TEXT("sites"))) {
        auto S=V->AsObject(); FString Id=S->GetStringField(TEXT("id")); FVector P=Point(S->GetField<EJson::Array>(TEXT("centre")),0);
        SiteLocations.Add(Id,P);
        bool Existing=S->GetStringField(TEXT("owner"))!=TEXT("N"); FLinearColor Color=Existing?FLinearColor(.05,.65,.43):FLinearColor(.95,.52,.12);
        auto* Marker=Box(Id+TEXT(" Beacon"),P+FVector(0,-950,650),FVector(2.4,2.4,2.4),Color);
        Marker->SetCastShadow(false);
        Marker->SetCollisionEnabled(ECollisionEnabled::QueryOnly); Marker->SetCollisionResponseToAllChannels(ECR_Block);
        Marker->ComponentTags.Add(*Id); StationMarkers.Add(Marker);
        StationMaterials.Add(Cast<UMaterialInstanceDynamic>(Marker->GetMaterial(0)));
        Box(Id+TEXT(" Parking"),P+FVector(0,0,70),FVector(20,15,.25),FLinearColor(.32,.40,.42));
        for(int Bay=0;Bay<7;Bay++) {
            Box(Id+TEXT(" Parking line ")+FString::FromInt(Bay),P+FVector((Bay-3)*290,-180,89),FVector(.09,5.3,.02),FLinearColor(.78,.81,.70));
        }
        for(int Post=0;Post<4;Post++)SiteStructures.FindOrAdd(Id).Add(Box(Id+TEXT(" Column ")+FString::FromInt(Post),P+FVector(Post%2?850:-850,Post/2?400:-100,240),FVector(.2,.2,3.4),FLinearColor(.16,.23,.25)));
        for(int Edge=0;Edge<4;Edge++){
            const bool Across=Edge<2;FVector Loc=P+FVector(Across?0:(Edge==2?-1020:1020),Across?(Edge==0?-780:780):0,95);
            auto* Trim=Box(Id+TEXT(" Luminous perimeter ")+FString::FromInt(Edge),Loc,Across?FVector(20.5,.22,.12):FVector(.22,15.6,.12),Color);
            Trim->SetCastShadow(false);SiteAccentMaterials.FindOrAdd(Id).Add(Cast<UMaterialInstanceDynamic>(Trim->GetMaterial(0)));
        }
        for(int I=0;I<6;I++) {
            FVector Q=P+FVector((I-2.5)*290,0,180);
            Equipment.FindOrAdd(Id).Add(Box(Id+TEXT(" Charger")+FString::FromInt(I),Q,FVector(.65,.50,2.15),FLinearColor(.85,.88,.9)));
            Equipment.FindOrAdd(Id).Add(Box(Id+TEXT(" Screen")+FString::FromInt(I),Q+FVector(0,-27,35),FVector(.45,.04,.55),FLinearColor(.08,.22,.27)));
        }
        auto* Canopy=Box(Id+TEXT(" Canopy"),P+FVector(0,150,410),FVector(19,7,.25),FLinearColor(.05,.35,.46));
        Canopies.Add(Id,Canopy);SiteAccentMaterials.FindOrAdd(Id).Add(Cast<UMaterialInstanceDynamic>(Canopy->GetMaterial(0)));
        auto* Fascia=Box(Id+TEXT(" Canopy light"),P+FVector(0,-205,405),FVector(19,.12,.18),Color);
        SiteStructures.FindOrAdd(Id).Add(Fascia);SiteAccentMaterials.FindOrAdd(Id).Add(Cast<UMaterialInstanceDynamic>(Fascia->GetMaterial(0)));
        if(Id==TEXT("s5")) {
            SolarRoof=Box(TEXT("PV illustrative roof"),P+FVector(0,150,430),FVector(17,6,.10),FLinearColor(.02,.12,.27));
            BatteryCabinet=Box(TEXT("ESS illustrative cabinet"),P+FVector(1100,0,180),FVector(2.8,1.5,2.2),FLinearColor(.78,.85,.86));
        }
        TArray<UStaticMeshComponent*> AllParts;GetComponents(AllParts);
        for(auto* Part:AllParts)if(Part->GetName().StartsWith(Id+TEXT(" ")))CitySiteProxies.FindOrAdd(Id).Add(Part);
        if(Id==TEXT("s5")){CitySiteProxies.FindOrAdd(Id).Add(SolarRoof);CitySiteProxies.FindOrAdd(Id).Add(BatteryCabinet);}
    }
    for(const auto& Pair:Scene->GetObjectField(TEXT("routes"))->Values) Routes.Add(Pair.Key,Points(Pair.Value->AsObject()->GetArrayField(TEXT("points")),120));
    BusRoute=Points(Scene->GetObjectField(TEXT("bus_route"))->GetArrayField(TEXT("points")),190);
    Cars=Instances(TEXT("Aggregate flow glyphs"),FLinearColor(.05,.73,.57));
    Cars->SetCastShadow(false);
    BuildBus();
    auto Case=Load(DataDir/TEXT("case.json"));
    if(Case && !Moscow) {
        for(int32 F=0;F<3;F++) {
            auto* Line=Instances(FString::Printf(TEXT("Scenario feeder %d"),F),RegionColor(F));
            auto* Material=Cast<UMaterialInstanceDynamic>(Line->GetMaterial(0)); FeederLines.Add(Line); FeederMaterials.Add(Material);
            FVector Hub(-220000+F*140000,190000,900);
            // Schematic hubs, not surveyed substations. Kept separate from OSM assets.
            Hub=FVector(-110000+F*110000,90000,1600);
            FeederHubs.Add(FString::Printf(TEXT("f%d"),F),Hub);
            for(const auto& V:Case->GetArrayField(TEXT("sites"))) {
                auto S=V->AsObject(); if(S->GetStringField(TEXT("feeder"))!=FString::Printf(TEXT("f%d"),F)) continue;
                FeederBySite.Add(S->GetStringField(TEXT("id")),FString::Printf(TEXT("f%d"),F));
                FVector P=SiteLocations[S->GetStringField(TEXT("id"))]+FVector(0,0,900); FVector Delta=P-Hub;
                Line->AddInstance(FTransform(Delta.Rotation(),(P+Hub)*.5,FVector(Delta.Size()/100,1.6,1.6)));
            }
            // Legible dashed electrical connections are projected by the map overlay.
            Line->SetVisibility(false);
        }
    }
    auto* Sun=GetWorld()->SpawnActor<ADirectionalLight>(FVector(0,0,400000),FRotator(-50,-30,0));
    Sun->GetLightComponent()->SetIntensity(1.5);
    auto* Sky=GetWorld()->SpawnActor<ASkyLight>(); Sky->GetLightComponent()->SetIntensity(.6);
    AmbientSky=Sky->GetLightComponent();
    Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Sky->GetLightComponent()->SourceType=SLS_SpecifiedCubemap;
    Sky->GetLightComponent()->SetCubemap(LoadObject<UTextureCube>(nullptr,TEXT("/Game/Textures/T_StationDaylight.T_StationDaylight")));
}

void ALabWorld::BuildBus() {
    // A metre-scale, multi-part city bus; the root has no geometry or nonuniform scale.
    Bus=NewObject<UStaticMeshComponent>(this,TEXT("BusRoot"));Bus->SetupAttachment(RootComponent);
    Bus->SetMobility(EComponentMobility::Movable);Bus->RegisterComponent();AddInstanceComponent(Bus);
    auto Part=[&](const FString& Name,FVector P,FVector S,FLinearColor C){
        auto* M=Box(TEXT("Bus_")+Name,FVector::ZeroVector,S,C);M->SetMobility(EComponentMobility::Movable);
        M->AttachToComponent(Bus,FAttachmentTransformRules::KeepRelativeTransform);M->SetRelativeLocation(P);BusParts.Add(M);
        if(!Name.StartsWith(TEXT("SelectionEdge"))){M->ComponentTags.Add(TEXT("bus"));M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);M->SetCollisionResponseToAllChannels(ECR_Ignore);M->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);}return M;
    };
    const FLinearColor Blue(.025,.20,.42),Glass(.012,.04,.07),White(.81,.87,.89),Rubber(.015,.018,.022);
    Part(TEXT("Chassis"),FVector(0,0,70),FVector(11.8,2.45,.40),Rubber);
    Part(TEXT("Body"),FVector(0,0,153),FVector(11.8,2.50,1.55),Blue);
    Part(TEXT("WindowBand"),FVector(0,0,246),FVector(11.65,2.48,1.06),Glass);
    Part(TEXT("Roof"),FVector(0,0,311),FVector(11.85,2.54,.24),White);
    Part(TEXT("HVAC"),FVector(-120,0,344),FVector(3.6,1.65,.42),White*.75);
    Part(TEXT("BatteryRoof"),FVector(280,0,337),FVector(2.6,1.6,.28),White*.65);
    for(int Side:{-1,1}) {
        for(int I=0;I<8;I++)Part(FString::Printf(TEXT("Pillar_%d_%d"),Side,I),FVector(-560+I*155,Side*125,250),FVector(.055,.035,1.08),White);
        Part(FString::Printf(TEXT("Trim_%d"),Side),FVector(0,Side*126,192),FVector(11.7,.035,.055),White);
        for(int Axle:{-360,350}) {
            auto* Wheel=Part(FString::Printf(TEXT("Wheel_%d_%d"),Side,Axle),FVector(Axle,Side*124,49),FVector(.96,.96,.24),Rubber);
            Wheel->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));Wheel->SetRelativeRotation(FRotator(0,0,90));
            auto* Hub=Part(FString::Printf(TEXT("Hub_%d_%d"),Side,Axle),FVector(Axle,Side*138,49),FVector(.5,.5,.025),White*.65);
            Hub->SetStaticMesh(Wheel->GetStaticMesh());Hub->SetRelativeRotation(FRotator(0,0,90));
        }
    }
    for(int X:{-90,470}) {
        Part(FString::Printf(TEXT("Door_%d"),X),FVector(X,-127,182),FVector(1.05,.035,2.02),Glass);
        Part(FString::Printf(TEXT("DoorSeam_%d"),X),FVector(X,-130,182),FVector(.035,.025,2.02),White*.7);
    }
    Part(TEXT("FrontScreen"),FVector(593,0,246),FVector(.035,2.25,.8),Glass);
    Part(TEXT("FrontSign"),FVector(595,0,291),FVector(.04,1.8,.27),Rubber);
    for(int Side:{-1,1}) {
        Part(FString::Printf(TEXT("Headlight_%d"),Side),FVector(593,Side*86,120),FVector(.045,.48,.17),FLinearColor(1,.91,.65));
        Part(FString::Printf(TEXT("RearLight_%d"),Side),FVector(-593,Side*93,128),FVector(.045,.2,.43),FLinearColor(.85,.015,.02));
        Part(FString::Printf(TEXT("Mirror_%d"),Side),FVector(500,Side*152,257),FVector(.26,.16,.46),Rubber);
    }
    auto* Sign=NewObject<UTextRenderComponent>(this,TEXT("BusDestination"));Sign->SetupAttachment(Bus);
    Sign->SetRelativeLocation(FVector(599,0,302));Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetText(FText::FromString(TEXT("H01  ELECTRIC")));Sign->SetWorldSize(16);Sign->SetTextRenderColor(FColor(250,211,116));
    Sign->RegisterComponent();AddInstanceComponent(Sign);
    // Four light strips frame the vehicle instead of painting a luminous slab below it.
    for(int I=0;I<4;I++){
        const FVector Position=I<2?FVector(0,I==0?-175:175,12):FVector(I==2?-640:640,0,12);
        const FVector Scale=I<2?FVector(12.8,.10,.04):FVector(.10,3.5,.04);
        auto* Edge=Part(FString::Printf(TEXT("SelectionEdge%d"),I),Position,Scale,FLinearColor(.04,.7,1));
        Edge->SetCastShadow(false);Edge->SetVisibility(false);BusSelectionEdges.Add(Edge);
    }
}

void ALabWorld::Http(const FString& Path,const FString& Verb,const FString& Body,TFunction<void(TSharedPtr<FJsonObject>)> Callback) {
    auto Request=FHttpModule::Get().CreateRequest(); Request->SetURL(Endpoint+Path); Request->SetVerb(Verb);
    Request->SetHeader(TEXT("X-Lab-Key"),Token); Request->SetHeader(TEXT("Content-Type"),TEXT("application/json")); Request->SetTimeout(20);
    if(!Body.IsEmpty()) Request->SetContentAsString(Body);
    TWeakObjectPtr<ALabWorld> Weak(this);
    Request->OnProcessRequestComplete().BindLambda([Weak,Callback=MoveTemp(Callback)](FHttpRequestPtr R,FHttpResponsePtr Response,bool Success) {
        if(!Weak.IsValid()) return;
        TSharedPtr<FJsonObject> Object;
        if(Success && Response && EHttpResponseCodes::IsOk(Response->GetResponseCode()))
            FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()),Object);
        if(!Object) { Weak->Busy=false; Weak->Job.Reset(); Weak->Status=TEXT("计算服务不可用；保留上一个结果"); return; }
        Callback(Object);
    }); Request->ProcessRequest();
}
void ALabWorld::AcceptResult(TSharedPtr<FJsonObject> Value) {
    Result=Value; FlowRows=Result->GetArrayField(TEXT("flows")); Busy=false; Job.Reset(); Playing=false;
    if(AssetPlan!=Plan){YearAssets.Reset();AssetPlan=Plan;
        for(const FString N:{TEXT("root"),TEXT("y27"),TEXT("y28")}){
            auto Replay=Load(DataDir/FString::Printf(TEXT("replay_%s_%s.json"),*Plan,*N));
            if(Replay)YearAssets.Add(N,Replay->GetObjectField(TEXT("sites")));
        }
    }
    FlowSlot=-1;
    Status=Result->GetStringField(TEXT("mode"))==TEXT("coordinated")?TEXT("协调车流回放 · 与规划使用相同分配"):TEXT("自主分流实验 · 固定建设，重新计算整周");
    if(!Result->GetObjectField(TEXT("bus"))->GetBoolField(TEXT("feasible"))) Status+=TEXT(" | 公交班次冲突");
    UE_LOG(LogTemp,Display,TEXT("Harbin result accepted: %s/%s mode=%s request=%.6f energy=%.6f"),*Plan,*Node,*Result->GetStringField(TEXT("mode")),Result->GetObjectField(TEXT("summary"))->GetNumberField(TEXT("request_service_rate")),Result->GetObjectField(TEXT("summary"))->GetNumberField(TEXT("energy_service_rate")));
    if(Moscow)Status=ScenarioLabel()+TEXT(" · 199站事件回放 · 合成需求");
    UpdateState();
    LoadStationDetail();
}
void ALabWorld::RequestReplay() {
    if(Busy) return;
    RequestSerial++;
    auto Loaded=Load(DataDir/FString::Printf(TEXT("replay_%s_%s.json"),*Plan,*Node));
    if(Loaded) AcceptResult(Loaded); else Status=TEXT("该回放文件缺失，保留当前结果");
}
void ALabWorld::RequestExperiment() {
    if(Busy) return; Busy=true; Playing=false; Status=TEXT("正在后台重算代表周，当前画面保留上一次结果");
    auto Body=MakeShared<FJsonObject>(); Body->SetStringField(TEXT("plan"),Plan); Body->SetStringField(TEXT("nid"),Node);
    Body->SetNumberField(TEXT("multiplier"),Multiplier); Body->SetStringField(TEXT("closed"),Closed);
    Body->SetBoolField(TEXT("pv_on"),PV); Body->SetBoolField(TEXT("ess_on"),ESS);
    FString Text; FJsonSerializer::Serialize(Body,TJsonWriterFactory<>::Create(&Text));
    Http(TEXT("/experiments"),TEXT("POST"),Text,[this](TSharedPtr<FJsonObject> J){Job=J->GetStringField(TEXT("id")); PollTime=0;});
}
void ALabWorld::SetMinute(float Value) { Minute=FMath::Clamp(Value,0.f,Horizon()-.01f); UpdateState(); }
float ALabWorld::Sample(const FString& Site,const FString& Field) const {
    if(!Result) return 0;
    if(Moscow){if(const auto* Values=MoscowValues.Find(Site)){if(const auto* V=Values->Find(Field))return *V;}}
    return SeriesValue(ObjectField(ObjectField(Result,TEXT("sites")),Site),Field,Minute);
}
void ALabWorld::SelectSite(const FString& Id) {
    if(!SiteLocations.Contains(Id)) return;
    if(StationInterior)ExitStation();
    FollowBus=false;Selected=Id; Region=Cell=-1;SelectionKind=TEXT("site"); Focus=SiteLocations[Id]; Distance=52000;
    LoadStationDetail();
    DetailTab=SiteOperational(Id)?TEXT("flow"):TEXT("build");UpdateZoneColors();UpdateCamera();
}
void ALabWorld::OpenStation(const FString& Id){
    if(!SiteLocations.Contains(Id))return;
    if(!HasCityReturnPose){CityFocus=RenderFocus;CityDistance=RenderDistance;CityYaw=RenderYaw;CityPitch=RenderPitch;HasCityReturnPose=true;}
    StationInterior=false;InteriorFollowVehicle=false;FollowBus=false;
    Selected=Id;Region=Cell=-1;SelectionKind=TEXT("site");
    LoadStationDetail();DetailTab=SiteOperational(Id)?TEXT("flow"):TEXT("build");
    if(!SiteOperational(Id)){
        if(InteriorActor){InteriorActor->SetActorHiddenInGame(true);InteriorActor->SetActorEnableCollision(false);}RestoreCitySite();HasCityReturnPose=false;
        Focus=SiteLocations[Id];Distance=52000;Yaw=RenderYaw;Pitch=RenderPitch;BeginCameraMove(TEXT("site"));
        Status=Id.ToUpper()+TEXT(" 尚未投运 · 查看建设信息");UpdateState();return;
    }
    EnterStation();
    if(StationInterior){
        LastStationOpen=Id;
        UE_LOG(LogTemp,Display,TEXT("Harbin station opened by UI: %s build=%s distance=%.0f"),*Id,BuildId(),Distance);
    }
}
void ALabWorld::RestoreCitySite(){
    if(auto* Parts=CitySiteProxies.Find(DetailedSite))for(auto* Part:*Parts)if(Part){
        Part->SetVisibility(true);
        Part->SetCollisionEnabled(Part->ComponentTags.Contains(FName(*DetailedSite))?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    }
    DetailedSite.Reset();
}
void ALabWorld::HideCitySite(const FString& Id){
    if(DetailedSite!=Id)RestoreCitySite();DetailedSite=Id;
    if(auto* Parts=CitySiteProxies.Find(Id))for(auto* Part:*Parts)if(Part){Part->SetVisibility(false);Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
}
bool ALabWorld::ConfigureInterior(){
    const TSharedPtr<FJsonObject>* All=nullptr;const TSharedPtr<FJsonObject>* Placement=nullptr;
    if(!StationPlacements||!StationPlacements->TryGetObjectField(TEXT("stations"),All)||!(*All)->TryGetObjectField(Selected,Placement)){
        Status=TEXT("站内显示布局定位缺失，保留原地图");return false;
    }
    if(!(*Placement)->HasField(TEXT("placement_center_ue_cm"))){Status=TEXT("该站没有可用的无碰撞示意布局，保留原地图");return false;}
    StationPlacement=*Placement;
    const auto& Center=StationPlacement->GetArrayField(TEXT("placement_center_ue_cm"));
    const FVector Location(Center[0]->AsNumber(),Center[1]->AsNumber(),Center[2]->AsNumber());
    const FTransform PlacementTransform(FRotator(0,StationPlacement->GetNumberField(TEXT("yaw_deg")),0),Location);
    InteriorActor->Configure(StationDetail,PlacementTransform,true);
    InteriorActor->UpdateSimulation(Minute);InteriorActor->SetCanopyVisible(InteriorCanopy);
    InteriorActor->SetActorHiddenInGame(false);InteriorActor->SetActorEnableCollision(true);HideCitySite(Selected);return true;
}
FString ALabWorld::PlacementLabel()const{
    const float Offset=StationPlacement?StationPlacement->GetNumberField(TEXT("offset_distance_m")):0;
    return Offset>.5f?FString::Printf(TEXT("示意布局 · 距原站点 %.1f m · 非实测场地"),Offset):TEXT("原站点位置 · 站内布局为模拟示意");
}
FVector ALabWorld::DisplaySitePosition()const{
    return InteriorActor&&!InteriorActor->IsHidden()?InteriorActor->GetActorTransform().TransformPosition(InteriorActor->FootprintCenter()):SitePosition(Selected);
}
float ALabWorld::InteriorOverviewDistance(float CameraPitch,float CameraYaw)const{
    if(!InteriorActor)return 12000.f;
    double W=1280,H=720;FSlateRect Area(268,132,984,582);
    if(LayoutEvidence){
        LayoutEvidence->TryGetNumberField(TEXT("design_width"),W);LayoutEvidence->TryGetNumberField(TEXT("design_height"),H);
        const TArray<TSharedPtr<FJsonValue>>* Rect=nullptr;
        if(LayoutEvidence->TryGetArrayField(TEXT("map"),Rect)&&Rect->Num()==4)Area=FSlateRect((*Rect)[0]->AsNumber(),(*Rect)[1]->AsNumber(),(*Rect)[2]->AsNumber(),(*Rect)[3]->AsNumber());
    }
    const float Tan=FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5f));
    const float X=Tan*2*FMath::Max(80.,FMath::Min(W*.5-Area.Left,Area.Right-W*.5)-24)/W;
    const float Y=Tan*2*FMath::Max(80.,FMath::Min(H*.5-Area.Top,Area.Bottom-H*.5)-24)/W;
    const FRotator Rotation(-CameraPitch,CameraYaw+180,0);const FRotationMatrix Basis(Rotation);
    const FVector Forward=Basis.GetUnitAxis(EAxis::X),Right=Basis.GetUnitAxis(EAxis::Y),Up=Basis.GetUnitAxis(EAxis::Z);
    const FVector2D Extent=InteriorActor->FootprintExtent();float Required=6000;
    for(int SX:{-1,1})for(int SY:{-1,1})for(float Z:{0.f,450.f}){
        const FVector Local=InteriorActor->FootprintCenter()+FVector(SX*Extent.X,SY*Extent.Y,Z);
        const FVector Delta=InteriorActor->GetActorTransform().TransformPosition(Local)-InteriorActor->OverviewFocus();
        const float Depth=FVector::DotProduct(Delta,Forward);
        Required=FMath::Max(Required,FMath::Max(FMath::Abs(FVector::DotProduct(Delta,Right))/X-Depth,FMath::Abs(FVector::DotProduct(Delta,Up))/Y-Depth));
    }
    return Required;
}
void ALabWorld::LoadStationDetail(){
    const FString Key=Plan+TEXT("_")+Node;
    if(Moscow&&Result){StationPack=Result->GetObjectField(TEXT("station_pack"));StationPackKey=Key;}
    if(StationPackKey!=Key||!StationPack){
        StationPack=Load(DataDir/(TEXT("station_demo_")+Key+TEXT(".json")));StationPackKey=Key;
    }
    StationDetail.Reset();
    const TSharedPtr<FJsonObject>* Stations=nullptr;const TSharedPtr<FJsonObject>* Detail=nullptr;
    if(StationPack&&StationPack->TryGetObjectField(TEXT("stations"),Stations)&&(*Stations)->TryGetObjectField(Selected,Detail))StationDetail=*Detail;
    RebuildInteriorMetrics();
    if(StationInterior){
        if(!StationDetail||!SiteOperational(Selected)){ExitStation();return;}
        InteriorSelection=TEXT("entry");InteriorFollowVehicle=false;
        if(!ConfigureInterior()){ExitStation();return;}
        Focus=InteriorActor->OverviewFocus();Distance=InteriorOverviewDistance(Pitch,Yaw);
        BeginCameraMove(TEXT("reconfigure"));
    }
}
void ALabWorld::EnterStation(){
    if(StationInterior)return;
    if(SelectionKind!=TEXT("site")||!SiteOperational(Selected)){Status=TEXT("请先选择已投运的充电站");return;}
    auto FailedEntry=[this](const FString& Message){
        StationInterior=false;InteriorSelection.Reset();InteriorFollowVehicle=false;
        if(InteriorActor){InteriorActor->SetActorHiddenInGame(true);InteriorActor->SetActorEnableCollision(false);}RestoreCitySite();StationPlacement.Reset();
        if(HasCityReturnPose){Focus=CityFocus;Distance=CityDistance;Yaw=CityYaw;Pitch=CityPitch;HasCityReturnPose=false;BeginCameraMove(TEXT("site"));}
        UpdateState();Status=Message;
    };
    LoadStationDetail();
    const TArray<TSharedPtr<FJsonValue>>* Bays=nullptr;
    if(!StationDetail||!StationDetail->TryGetArrayField(TEXT("bays"),Bays)||Bays->Num()==0){FailedEntry(TEXT("该站尚未提供站内模拟数据，保留地图"));return;}
    if(!HasCityReturnPose){CityFocus=RenderFocus;CityDistance=RenderDistance;CityYaw=RenderYaw;CityPitch=RenderPitch;HasCityReturnPose=true;}
    if(!InteriorActor){InteriorActor=GetWorld()->SpawnActor<ALabStationInterior>();if(InteriorActor){InteriorActor->SetActorHiddenInGame(true);InteriorActor->SetActorEnableCollision(false);}}
    if(!InteriorActor){FailedEntry(TEXT("站内场景加载失败，保留地图"));return;}
    if(!ConfigureInterior()){FailedEntry(Status);return;}
    StationInterior=true;FollowBus=false;Touring=false;ExperimentOpen=false;InteriorSelection=TEXT("entry");InteriorFollowVehicle=false;
    RebuildInteriorMetrics();Focus=InteriorActor->OverviewFocus();Pitch=RenderPitch;Yaw=RenderYaw;Distance=InteriorOverviewDistance(Pitch,Yaw);
    BeginCameraMove(TEXT("enter"));UpdateState();
    Status=TEXT("原地图连续缩放 · 站内布局及车辆为合成示意");
}
void ALabWorld::ExitStation(){
    if(!StationInterior)return;StationInterior=false;InteriorSelection.Reset();InteriorFollowVehicle=false;
    Focus=CityFocus;Distance=CityDistance;Yaw=CityYaw;Pitch=CityPitch;
    BeginCameraMove(TEXT("return"));
    Status=TEXT("连续缩小返回地图 · 周边道路和建筑保持原场景");UpdateState();
}
void ALabWorld::PickStationDetail(){
    auto* PC=GetWorld()->GetFirstPlayerController();float X=0,Y=0;
    if(PC&&PC->GetMousePosition(X,Y))PickStationDetailAt(FVector2D(X,Y));
}
void ALabWorld::PickStationDetailAt(FVector2D Position){
    PickEvidence=MakeShared<FJsonObject>();PickEvidence->SetBoolField(TEXT("success"),false);
    if(!StationInterior&&!BusIsVisible())return;
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return;FHitResult Hit;
    if(!PC->GetHitResultAtScreenPosition(Position,ECC_Visibility,true,Hit)||!Hit.GetComponent())return;
    PickEvidence->SetStringField(TEXT("component"),Hit.GetComponent()->GetName());
    for(const FName Tag:Hit.GetComponent()->ComponentTags){const FString Key=Tag==FName(TEXT("bus"))?TEXT("bus"):Tag.ToString();
        if(Key==TEXT("bus")||(StationInterior&&(Key.StartsWith(TEXT("interior:charger:"))||Key.StartsWith(TEXT("interior:bay:"))||Key.StartsWith(TEXT("interior:vehicle:"))))){
            PickEvidence->SetBoolField(TEXT("success"),true);PickEvidence->SetStringField(TEXT("key"),Key);
            TArray<TSharedPtr<FJsonValue>> Values;for(double N:{Hit.ImpactPoint.X,Hit.ImpactPoint.Y,Hit.ImpactPoint.Z})Values.Add(MakeShared<FJsonValueNumber>(N));
            PickEvidence->SetArrayField(TEXT("location_cm"),Values);Action(Key);return;
        }
    }
}
TArray<FLabInteriorMarker> ALabWorld::InteriorObjectMarkers() const {
    return StationInterior&&InteriorActor&&!InteriorActor->IsHidden()?InteriorActor->ObjectMarkers():TArray<FLabInteriorMarker>();
}
void ALabWorld::RebuildInteriorMetrics(){
    InteriorBayStates.Reset();InteriorVehicleStates.Reset();InteriorMetrics.Reset();if(!StationDetail)return;
    const TArray<TSharedPtr<FJsonValue>>* Bays=nullptr;const TArray<TSharedPtr<FJsonValue>>* Vehicles=nullptr;
    if(!StationDetail->TryGetArrayField(TEXT("bays"),Bays)||!StationDetail->TryGetArrayField(TEXT("vehicles"),Vehicles))return;
    const bool Fault=Moscow&&Sample(Selected,TEXT("fault"))>.5f;
    for(const auto& V:*Bays)InteriorBayStates.Add(V->AsObject()->GetStringField(TEXT("id")),Fault?TEXT("故障暂停"):TEXT("空闲"));
    TArray<float> CompletedWaits;float WaitSum=0,CurrentWaitSum=0,CurrentWaitMax=0;
    for(const auto& V:*Vehicles){auto C=V->AsObject();
        const FString Id=C->GetStringField(TEXT("id")),Bay=C->GetStringField(TEXT("bay_id"));
        const double Arrival=C->GetNumberField(TEXT("arrival_min")),Enter=C->GetNumberField(TEXT("enter_min")),Start=C->GetNumberField(TEXT("start_min")),End=C->GetNumberField(TEXT("end_min")),Leave=C->GetNumberField(TEXT("leave_min"));
        if(!LabVehicleUnserved(C)&&LabVehicleCompleted(C)&&Minute>=End){InteriorMetrics.FindOrAdd(TEXT("completed"))++;const float Wait=Enter-Arrival;CompletedWaits.Add(Wait);WaitSum+=Wait;}
        if(Minute<Arrival){InteriorVehicleStates.Add(Id,TEXT("尚未到站"));continue;}
        if(Minute>=Leave+1){InteriorVehicleStates.Add(Id,TEXT("已离场"));continue;}
        InteriorMetrics.FindOrAdd(TEXT("active"))++;
        FString State;
        if(Minute<Enter){State=TEXT("排队等待");InteriorMetrics.FindOrAdd(TEXT("waiting"))++;CurrentWaitSum+=Minute-Arrival;CurrentWaitMax=FMath::Max(CurrentWaitMax,float(Minute-Arrival));}
        else if(Minute<Start){State=TEXT("驶入车位");InteriorMetrics.FindOrAdd(TEXT("parking"))++;}
        else if(Minute<End){State=Fault?TEXT("故障暂停"):TEXT("正在充电");InteriorMetrics.FindOrAdd(Fault?TEXT("paused"):TEXT("charging"))++;InteriorMetrics.FindOrAdd(TEXT("power_kw"))+=LabVehiclePower(C,Minute);}
        else if(Minute<Leave){State=TEXT("充毕占位");InteriorMetrics.FindOrAdd(TEXT("postcharge"))++;}
        else State=TEXT("正在离场");
        InteriorVehicleStates.Add(Id,State);if(Minute>=Enter&&Minute<Leave)InteriorBayStates.Add(Bay,State);
    }
    InteriorMetrics.Add(TEXT("idle"),Bays->Num()-InteriorMetric(TEXT("parking"))-InteriorMetric(TEXT("charging"))-InteriorMetric(TEXT("postcharge"))-InteriorMetric(TEXT("paused")));
    InteriorMetrics.Add(TEXT("avg_wait_min"),CompletedWaits.Num()?WaitSum/CompletedWaits.Num():0);
    InteriorMetrics.Add(TEXT("current_wait_avg_min"),InteriorMetric(TEXT("waiting"))>0?CurrentWaitSum/InteriorMetric(TEXT("waiting")):0);
    InteriorMetrics.Add(TEXT("current_wait_max_min"),CurrentWaitMax);
    CompletedWaits.Sort();InteriorMetrics.Add(TEXT("p95_wait_min"),CompletedWaits.Num()?CompletedWaits[FMath::Clamp(FMath::CeilToInt(CompletedWaits.Num()*.95f)-1,0,CompletedWaits.Num()-1)]:0);
}
FString ALabWorld::InteriorBayState(const FString& Id)const{const FString* State=InteriorBayStates.Find(Id);return State?*State:TEXT("未提供");}
FString ALabWorld::InteriorVehicleState(const FString& Id)const{const FString* State=InteriorVehicleStates.Find(Id);return State?*State:TEXT("未提供");}
float ALabWorld::InteriorMetric(const FString& Field)const{const float* Value=InteriorMetrics.Find(Field);return Value?*Value:0;}
void ALabWorld::Action(const FString& Key) {
    if(Key.StartsWith(TEXT("chain:"))){ChainAction(Key);return;}
    if(Key.StartsWith(TEXT("planning:"))){PlanningAction(Key);return;}
    LastAction=Key;
    UE_LOG(LogTemp,Display,TEXT("Harbin action: %s"),*Key);
    if(Key==TEXT("interior:enter")){EnterStation();return;}
    if(Key==TEXT("interior:exit")){ExitStation();return;}
    if(Key.StartsWith(TEXT("interior:"))){
        if(!StationInterior||!InteriorActor)return;
        if(Key==TEXT("interior:pick")){PickStationDetail();return;}
        if(Key==TEXT("interior:canopy")){InteriorCanopy=!InteriorCanopy;InteriorActor->SetCanopyVisible(InteriorCanopy);return;}
        TakeCameraControl();const float StationYaw=InteriorActor->GetActorRotation().Yaw;
        InteriorFollowVehicle=Key.StartsWith(TEXT("interior:vehicle:"));
        if(Key==TEXT("interior:entry")){InteriorSelection=TEXT("entry");Focus=InteriorActor->OverviewFocus();Distance=InteriorOverviewDistance(Pitch,Yaw);}
        else if(Key==TEXT("interior:overview")){InteriorSelection.Reset();Focus=InteriorActor->OverviewFocus();Pitch=48;Yaw=StationYaw-95;Distance=InteriorOverviewDistance(Pitch,Yaw);}
        else if(Key==TEXT("interior:queue")){InteriorSelection=TEXT("queue");Focus=InteriorActor->QueueFocus();Distance=8500;Pitch=43;Yaw=StationYaw-75;}
        else if(Key.StartsWith(TEXT("interior:bay:"))){InteriorSelection=Key.Mid(13);Focus=InteriorActor->BayFocus(InteriorSelection);Distance=1800;Pitch=30;Yaw=StationYaw-110;}
        else if(Key.StartsWith(TEXT("interior:charger:"))){InteriorSelection=Key.Mid(17);Focus=InteriorActor->ChargerFocus(InteriorSelection);Distance=650;Pitch=16;Yaw=(InteriorActor->BayFocus(InteriorSelection)-Focus).Rotation().Yaw-20;}
        else if(Key.StartsWith(TEXT("interior:vehicle:"))){InteriorSelection=Key.Mid(17);Focus=InteriorActor->VehicleFocus(InteriorSelection);Distance=2200;Pitch=32;Yaw=StationYaw-110;}
        InteriorActor->SetSelection(Key);BeginCameraMove(TEXT("detail"));return;
    }
    if(StationInterior&&(Key==TEXT("overview")||Key==TEXT("bus")||Key.StartsWith(TEXT("region:"))||Key.StartsWith(TEXT("cell:"))))ExitStation();
    if(Key==TEXT("fullscreen")) {
        auto* Settings=UGameUserSettings::GetGameUserSettings();
        if(Settings){const bool Windowed=Settings->GetFullscreenMode()==EWindowMode::Windowed;
            Settings->SetFullscreenMode(Windowed?EWindowMode::WindowedFullscreen:EWindowMode::Windowed);
            Settings->SetScreenResolution(Windowed?Settings->GetDesktopResolution():FIntPoint(1920,1080));
            Settings->ApplyResolutionSettings(false);}
        return;
    }
    if(Key==TEXT("cancel")) { if(!Job.IsEmpty()) Http(TEXT("/cancel/")+Job,TEXT("POST"),TEXT("{}"),[this](auto J){Status=TEXT("正在取消；原结果不会被替换");}); return; }
    if(Key==TEXT("play")) { Playing=!Playing; return; }
    auto RetargetMapMove=[this](){if(CameraMoving)BeginCameraMove(CameraMoveKind==TEXT("return")?TEXT("return"):TEXT("map"));};
    if(Key==TEXT("overview")) { FollowBus=false;Focus=FVector(0,0,0); Distance=Moscow?10000000:760000;Pitch=64;Yaw=90; Region=Cell=-1;SelectionKind=TEXT("overview");DetailTab=TEXT("flow");UpdateZoneColors();RetargetMapMove();UpdateCamera();return; }
    if(Key.StartsWith(TEXT("map:"))) {MapMode=Key.Mid(4);UpdateZoneColors();return;}
    if(Key.StartsWith(TEXT("detail:"))) {DetailTab=Key.Mid(7);return;}
    if(Key==TEXT("heat-hour")||Key==TEXT("heat-day")) {HeatDaily=Key==TEXT("heat-day");FlowSlot=-1;UpdateState();return;}
    if(Key==TEXT("heat-count")||Key==TEXT("heat-energy")) {HeatEnergy=Key==TEXT("heat-energy");UpdateZoneColors();return;}
    if(Key==TEXT("bus")) {FollowBus=true;SelectionKind=TEXT("bus");Cell=Region=-1;Distance=4800;Pitch=64;UpdateState();Focus=BusPosition();Yaw=Bus->GetComponentRotation().Yaw+55;RetargetMapMove();return;}
    if(Key==TEXT("grid")) { GridVisible=!GridVisible; return; }
    if(Key==TEXT("traffic")) {TrafficVisible=!TrafficVisible;return;}
    if(Key==TEXT("boundaries")) {BoundariesVisible=!BoundariesVisible;return;}
    if(Key==TEXT("experiment")) {ExperimentOpen=!ExperimentOpen;return;}
    if(Key==TEXT("tour")) { Touring=!Touring; TourTime=0; return; }
    if(Key.StartsWith(TEXT("site:"))) { OpenStation(Key.Mid(5)); return; }
    if(Key.StartsWith(TEXT("region:"))) { FollowBus=false;Pitch=64;Region=FCString::Atoi(*Key.Mid(7)); Cell=-1; SelectionKind=TEXT("region"); FVector Sum(0); int N=0;
        for(const auto& V:Scene->GetArrayField(TEXT("zones"))) {auto Z=V->AsObject(); if(Z->GetIntegerField(TEXT("region"))==Region) {Sum+=Point(Z->GetField<EJson::Array>(TEXT("centre")));N++;}}
        if(N){Focus=Sum/N;Distance=530000;DetailTab=TEXT("flow");UpdateZoneColors();RetargetMapMove();UpdateCamera();} return; }
    if(Key.StartsWith(TEXT("cell:"))) { FollowBus=false;Cell=FCString::Atoi(*Key.Mid(5));SelectionKind=TEXT("cell");
        for(const auto& V:Scene->GetArrayField(TEXT("zones"))) {auto Z=V->AsObject(); if(Z->GetIntegerField(TEXT("id"))==Cell) {Region=Z->GetIntegerField(TEXT("region"));Focus=Point(Z->GetField<EJson::Array>(TEXT("centre")));Distance=135000;DetailTab=TEXT("flow");UpdateZoneColors();RetargetMapMove();UpdateCamera();}} return; }
    if(Busy) { Status=TEXT("请等待计算完成或点击取消，再切换方案"); return; }
    if(Key.StartsWith(TEXT("plan:"))) { Plan=Key.Mid(5); RequestReplay(); }
    else if(Key.StartsWith(TEXT("year:"))) { Node=Key.Mid(5); RequestReplay(); }
    else if(Key.StartsWith(TEXT("day:"))) SetMinute(FCString::Atoi(*Key.Mid(4))*1440+FMath::Fmod(Minute,1440));
    else if(Key.StartsWith(TEXT("time:"))) SetMinute(FMath::FloorToInt(Minute/1440)*1440+FCString::Atof(*Key.Mid(5)));
    else if(Key==TEXT("demand-")) Multiplier=FMath::Max(.5f,Multiplier-.1f);
    else if(Key==TEXT("demand+")) Multiplier=FMath::Min(1.5f,Multiplier+.1f);
    else if(Key==TEXT("pv")) PV=!PV;
    else if(Key==TEXT("ess")) ESS=!ESS;
    else if(Key==TEXT("close")) Closed=Closed==Selected?TEXT(""):Selected;
    else if(Key==TEXT("run")) RequestExperiment();
    else if(Key==TEXT("reset")) { Multiplier=1;PV=ESS=true;Closed.Reset();RequestReplay(); }
    else if(Key==TEXT("speed")) Speed=Speed>=60?3:Speed*2;
}
void ALabWorld::UpdateCamera() {
    float Y=FMath::DegreesToRadians(RenderYaw),P=FMath::DegreesToRadians(RenderPitch);
    FVector Offset(RenderDistance*FMath::Cos(P)*FMath::Cos(Y),RenderDistance*FMath::Cos(P)*FMath::Sin(Y),RenderDistance*FMath::Sin(P));
    Camera->SetWorldLocation(RenderFocus+Offset); Camera->SetWorldRotation((-Offset).Rotation());
}
void ALabWorld::BeginCameraMove(const FString& Kind){
    MoveFromFocus=RenderFocus;MoveFromDistance=RenderDistance;MoveFromYaw=RenderYaw;MoveFromPitch=RenderPitch;
    CameraMoveElapsed=0;CameraMoveKind=Kind;CameraMoving=true;
}
void ALabWorld::TakeCameraControl(){
    CameraMoving=false;CameraMoveKind=TEXT("manual");
    Focus=RenderFocus;Distance=RenderDistance;Yaw=RenderYaw;Pitch=RenderPitch;
    FollowBus=false;InteriorFollowVehicle=false;
}
void ALabWorld::DragMap(FVector2D FromViewport,FVector2D ToViewport){
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return;
    auto GroundPoint=[&](FVector2D P,FVector& Out){FVector O,D;if(!PC->DeprojectScreenPositionToWorld(P.X,P.Y,O,D)||FMath::Abs(D.Z)<.04f)return false;float T=-O.Z/D.Z;if(T<0)return false;Out=O+D*T;return true;};
    FVector A,B;if(!GroundPoint(FromViewport,A)||!GroundPoint(ToViewport,B))return;
    if((FromViewport-ToViewport).SizeSquared()<.01f)return;
    TakeCameraControl();
    // Dragging works in the camera's current ground plane, independent of yaw and zoom.
    Focus=RenderFocus+(A-B);RenderFocus=Focus;Distance=RenderDistance;Yaw=RenderYaw;Pitch=RenderPitch;FollowBus=false;UpdateCamera();
}
void ALabWorld::UpdateFlowWindow() {
    if(Moscow){
        // Causal trailing window: future departures never appear. Amount is an
        // exact request count; Strength is only the fading visual weight.
        VisibleFlows.Reset();TMap<FString,int32> Index;
        for(const auto& V:FlowRows){
            const auto F=V->AsObject();const double Age=double(Minute)-F->GetNumberField(TEXT("start"));
            if(Age<0||Age>=15)continue;
            const FString Route=F->GetStringField(TEXT("route"));const float Amount=F->GetNumberField(TEXT("amount"));
            int32* Existing=Index.Find(Route);
            if(!Existing){FLabMapFlow Flow;Flow.Route=Route;Flow.Site=F->GetStringField(TEXT("site"));Flow.Origin=F->GetIntegerField(TEXT("origin"));
                for(const auto& Z:Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("id"))==Flow.Origin)Flow.Region=Z->AsObject()->GetIntegerField(TEXT("region"));
                Index.Add(Route,VisibleFlows.Num());VisibleFlows.Add(Flow);Existing=Index.Find(Route);}
            auto& Flow=VisibleFlows[*Existing];Flow.Amount+=Amount;Flow.Strength+=Amount*(1.f-float(Age)/15.f);
        }
        VisibleFlows.Sort([](const FLabMapFlow& A,const FLabMapFlow& B){return A.Strength==B.Strength?A.Route<B.Route:A.Strength>B.Strength;});
        FlowClock=Minute*.15f;return;
    }
    const int32 H=HeatDaily?(int32)(Minute/1440):(int32)(Minute/60);
    if(FlowSlot==H)return;FlowSlot=H;VisibleFlows.Reset();
    TMap<FString,int32> Index;
    for(const auto& V:FlowRows) {
        const auto F=V->AsObject();const float Start=F->GetNumberField(TEXT("start"));
        const int Window=HeatDaily?1440:60;
        if(Start<H*Window || Start>=(H+1)*Window)continue;
        const FString Route=F->GetStringField(TEXT("route"));
        int32* Existing=Index.Find(Route);
        if(Existing){VisibleFlows[*Existing].Amount+=F->GetNumberField(TEXT("amount"));continue;}
        FLabMapFlow Flow;Flow.Route=Route;Flow.Site=F->GetStringField(TEXT("site"));Flow.Origin=F->GetIntegerField(TEXT("origin"));Flow.Amount=F->GetNumberField(TEXT("amount"));
        for(const auto& Z:Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("id"))==Flow.Origin)Flow.Region=Z->AsObject()->GetIntegerField(TEXT("region"));
        Index.Add(Route,VisibleFlows.Num());VisibleFlows.Add(Flow);
    }
    VisibleFlows.Sort([](const FLabMapFlow& A,const FLabMapFlow& B){return A.Route<B.Route;});
}
void ALabWorld::UpdateState() {
    if(!Result || !Cars) return;
    if(Moscow)UpdateMoscowValues();
    if(!DetailedSite.IsEmpty()&&InteriorActor){InteriorActor->UpdateSimulation(Minute);RebuildInteriorMetrics();
        const FString SelectedState=InteriorVehicleState(InteriorSelection);
        if(StationInterior&&(SelectedState==TEXT("已离场")||SelectedState==TEXT("尚未到站"))){InteriorSelection.Reset();InteriorFollowVehicle=false;InteriorActor->SetSelection(TEXT(""));}
    }
    UpdateFlowWindow();
    UpdateZoneColors();
    Cars->ClearInstances(); int Count=0;
    for(const auto& V:FlowRows) {
        auto F=V->AsObject(); float A=F->GetNumberField(TEXT("start")),B=F->GetNumberField(TEXT("end"));
        if(!TrafficVisible || Minute<A || Minute>B || B<=A) continue;
        auto* Route=Routes.Find(F->GetStringField(TEXT("route"))); if(!Route) continue;
        // Glyph count is capped for rendering. It never enters reported demand.
        int32 Copies=FMath::Clamp((int32)FMath::CeilToInt(F->GetNumberField(TEXT("amount"))*3),1,5);
        for(int32 I=0;I<Copies && Count<120;I++,Count++) {
            FVector Direction; FVector P=Along(*Route,FMath::Clamp((Minute-A)/(B-A)-I*.02f,0.f,1.f),&Direction);
            float S=Distance>180000?4.f:1.f;
            Cars->AddInstance(FTransform(Direction.Rotation(),P,FVector(4.1*S,1.8*S,1.4*S)));
        }
    }
    Bus->SetVisibility(true,true);BusState=TEXT("班次间停场");
    Bus->SetWorldLocation(SiteLocations[TEXT("s0")]+FVector(1600,0,80));Bus->SetWorldRotation(FRotator::ZeroRotator);
    for(const auto& V:Result->GetObjectField(TEXT("bus"))->GetArrayField(TEXT("events"))) {
        auto E=V->AsObject(); float A=E->GetNumberField(TEXT("start")),B=E->GetNumberField(TEXT("end"));
        double ChargeStart,ChargeEnd;
        if(E->TryGetNumberField(TEXT("charging_start"),ChargeStart) && E->TryGetNumberField(TEXT("charging_end"),ChargeEnd)
           && Minute>=ChargeStart && Minute<ChargeEnd && E->GetBoolField(TEXT("feasible"))) {
            BusState=TEXT("场站补电");Bus->SetWorldLocation(SiteLocations[TEXT("s0")]+FVector(1600,0,80));Bus->SetWorldRotation(FRotator::ZeroRotator);
        }
        if(Minute>=A && Minute<B && E->GetBoolField(TEXT("feasible"))) {
            FVector Direction; FVector P=Along(BusRoute,(Minute-A)/FMath::Max(1.f,B-A),&Direction);
            P.Z=80;BusState=TEXT("线路运行");Bus->SetWorldLocation(P); Bus->SetWorldRotation(Direction.Rotation());break;
        }
    }
    if(Moscow)Bus->SetVisibility(false,true);
    for(int32 I=0;I<StationMarkers.Num();I++) {
        FString Id=FString::Printf(TEXT("s%d"),I); auto A=Result->GetObjectField(TEXT("sites"))->GetObjectField(Id)->GetObjectField(TEXT("assets"));
        bool Active=A->GetBoolField(TEXT("grid_ready"))&&A->GetBoolField(TEXT("active"));
        int32 Installed=A->GetObjectField(TEXT("guns"))->GetNumberField(TEXT("fast"))+A->GetObjectField(TEXT("guns"))->GetNumberField(TEXT("slow"));
        if(auto* Parts=Equipment.Find(Id))for(int Part=0;Part<Parts->Num();Part++)(*Parts)[Part]->SetVisibility(Active && Part/2<Installed);
        if(auto* Canopy=Canopies.Find(Id))(*Canopy)->SetVisibility(Active);
        if(auto* Parts=SiteStructures.Find(Id))for(auto* Part:*Parts)Part->SetVisibility(Active);
        if(Id==TEXT("s5")) { SolarRoof->SetVisibility(A->GetNumberField(TEXT("pv"))>0);BatteryCabinet->SetVisibility(A->GetNumberField(TEXT("ess"))>0); }
        FLinearColor C=!Active?FLinearColor(.66,.46,.20):Sample(Id,TEXT("ev"))>.01?FLinearColor(.08,.83,.53):FLinearColor(.10,.35,.62);
        FString AppliedClosure;Result->GetObjectField(TEXT("parameters"))->TryGetStringField(TEXT("closed"),AppliedClosure);
        if(AppliedClosure==Id && Result->GetStringField(TEXT("mode"))==TEXT("experiment")) C=FLinearColor(.8,.16,.12);
        if(StationMaterials[I]) StationMaterials[I]->SetVectorParameterValue(TEXT("Tint"),C);
    }
    for(int I=0;I<FeederMaterials.Num();I++) {
        auto F=Result->GetObjectField(TEXT("feeders"))->GetObjectField(FString::Printf(TEXT("f%d"),I));
        float Util=F->GetArrayField(TEXT("load_kw"))[FMath::Clamp((int)(Minute/30),0,335)]->AsNumber()/F->GetNumberField(TEXT("capacity_kw"));
        if(FeederMaterials[I]) FeederMaterials[I]->SetVectorParameterValue(TEXT("Tint"),Util>.9?FLinearColor(.95,.2,.12):RegionColor(I));
    }
    if(!DetailedSite.IsEmpty())HideCitySite(DetailedSite);
}
void ALabWorld::Tick(float Dt) {
    Super::Tick(Dt); if(!Scene) return;
    if(!StartupWindowApplied){
        StartupWindowApplied=true;
        // Command-line window size and saved fullscreen mode can disagree.
        // Reconcile once after the viewport exists, not only after pressing F11.
        if(FParse::Param(FCommandLine::Get(),TEXT("windowed"))&&!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))){
            if(auto*Settings=UGameUserSettings::GetGameUserSettings()){
                int32 Width=1920,Height=1080;FParse::Value(FCommandLine::Get(),TEXT("ResX="),Width);FParse::Value(FCommandLine::Get(),TEXT("ResY="),Height);
                Settings->SetFullscreenMode(EWindowMode::Windowed);Settings->SetScreenResolution(FIntPoint(Width,Height));Settings->ApplyResolutionSettings(false);
                UE_LOG(LogTemp,Display,TEXT("Harbin startup window normalized: %dx%d"),Width,Height);
            }
        }
    }
    VisualClock+=Dt;
    if(FParse::Param(FCommandLine::Get(),TEXT("LabBackdropQA")))VisualClock=FlowClock=0;
    if(Playing&&!Busy&&!Moscow)FlowClock+=Dt;
    if(FollowBus)Focus=BusPosition();
    if(StationInterior&&InteriorFollowVehicle&&InteriorActor&&InteriorVehicleState(InteriorSelection)!=TEXT("已离场"))Focus=InteriorActor->VehicleFocus(InteriorSelection);
    if(CameraMoving){
        CameraMoveElapsed=FMath::Min(CameraMoveDuration,CameraMoveElapsed+Dt);
        const float U=CameraMoveElapsed/CameraMoveDuration,A=U*U*(3.f-2.f*U);
        RenderFocus=FMath::Lerp(MoveFromFocus,Focus,A);
        RenderDistance=FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(1.f,MoveFromDistance)),FMath::Loge(FMath::Max(1.f,Distance)),A));
        RenderYaw=MoveFromYaw+FMath::FindDeltaAngleDegrees(MoveFromYaw,Yaw)*A;
        RenderPitch=FMath::Lerp(MoveFromPitch,Pitch,A);
        if(U>=1.f){
            CameraMoving=false;RenderFocus=Focus;RenderDistance=Distance;RenderYaw=Yaw;RenderPitch=Pitch;
            if(CameraMoveKind==TEXT("return")){if(InteriorActor){InteriorActor->SetActorHiddenInGame(true);InteriorActor->SetActorEnableCollision(false);}RestoreCitySite();HasCityReturnPose=false;UpdateState();}
        }
    }else{
        RenderFocus=FMath::VInterpTo(RenderFocus,Focus,Dt,5.f);
        RenderDistance=FMath::FInterpTo(RenderDistance,Distance,Dt,5.f);
        RenderYaw=FMath::FixedTurn(RenderYaw,Yaw,FMath::Abs(FMath::FindDeltaAngleDegrees(RenderYaw,Yaw))*FMath::Min(1.f,Dt*5.f));
        RenderPitch=FMath::FInterpTo(RenderPitch,Pitch,Dt,5.f);
    }
    if(!StationInterior&&!CameraMoving&&!DetailedSite.IsEmpty()&&RenderDistance>20000){if(InteriorActor){InteriorActor->SetActorHiddenInGame(true);InteriorActor->SetActorEnableCollision(false);}RestoreCitySite();HasCityReturnPose=false;UpdateState();}
    if(Cars)Cars->SetVisibility(!PlanningView&&TrafficVisible&&RenderDistance>20000);
    UpdateSelectionVisuals();
    UpdateCamera();
    TickPlanning(Dt);
    TickChain(Dt);
    if(FiveMode){if(ExploreMode)TickExplore(Dt);else TickFive(Dt);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("LabBackdropQA"))){
        Playing=false;TrafficVisible=false;BoundariesVisible=false;SelectionKind=TEXT("overview");Region=Cell=-1;
        if(BackdropFrame==0){Minute=1110;UpdateState();}
        const int32 Block=BackdropFrame/150,Within=BackdropFrame%150;
        const float Distances[]={2000000,10000000,16000000};
        if(Block<3){
            Distance=RenderDistance=Distances[Block];Focus=RenderFocus=FVector::ZeroVector;Yaw=RenderYaw=90;Pitch=RenderPitch=64;CameraMoving=false;UpdateCamera();
            if(Within>=90&&Within<130&&Within%5==0)SaveVisualEvidence(FString::Printf(TEXT("backdrop-%d-%02d"),Block,(Within-90)/5));
        }
        if(++BackdropFrame>=450){UE_LOG(LogTemp,Display,TEXT("Backdrop QA complete"));FPlatformMisc::RequestExit(false);}
    }
    if(Moscow&&FParse::Param(FCommandLine::Get(),TEXT("LabODQA"))){
        MoscowTestElapsed+=Dt;
        if(MoscowTestElapsed>2.5f){MoscowTestElapsed=0;const int32 Stage=MoscowTestStage++;
            const float Times[]={0,360,540,1110,1111,900,1110,1440,1799,1110};
            if(Stage<20){if(Stage%2==0){Playing=false;Action(TEXT("overview"));HeatDaily=Stage==18;SetMinute(Times[Stage/2]);}
                else SaveStationEvidence(FString::Printf(TEXT("od-%02d"),Stage/2));}
            else FPlatformMisc::RequestExit(false);
        }
    }
    if(Moscow&&FParse::Param(FCommandLine::Get(),TEXT("LabEnergyQA"))){
        MoscowTestElapsed+=Dt;
        if(MoscowTestElapsed>2.5f){MoscowTestElapsed=0;const int32 Stage=MoscowTestStage++;
            auto Click=[this](const FString& Key){if(!ClickLabInterface(GetWorld(),Key))UE_LOG(LogTemp,Error,TEXT("Energy QA click failed: %s"),*Key);};
            if(Stage==0){Playing=false;SetMinute(1110);Action(TEXT("overview"));
                auto Empty=MakeShared<FJsonObject>();Empty->SetArrayField(TEXT("load_kw"),{});
                const bool Safe=FeederLoad(TEXT("f0"))==0&&FeederCapacity(TEXT("f0"))==0&&Sample(TEXT("missing-site"),TEXT("missing-field"))==0&&SeriesValue(Empty,TEXT("load_kw"),0)==0&&SeriesValue(Empty,TEXT("load_kw"),99999)==0;
                if(Safe){UE_LOG(LogTemp,Display,TEXT("Energy missing/empty data probes passed"));}else{UE_LOG(LogTemp,Error,TEXT("Energy sparse data probe failed"));}}
            if(Stage==1)SaveStationEvidence(TEXT("energy-before"));
            if(Stage==2)Click(TEXT("detail:energy"));
            if(Stage==3)SaveStationEvidence(TEXT("energy-network"));
            if(Stage==4)OpenStation(TEXT("s79"));
            if(Stage==5)ExitStation();
            if(Stage==6)Click(TEXT("detail:energy"));
            if(Stage==7)SaveStationEvidence(TEXT("energy-site"));
            if(Stage==8)Click(TEXT("detail:flow"));
            if(Stage==9)SaveStationEvidence(TEXT("energy-flow-return"));
            if(Stage==10)Click(TEXT("detail:energy"));
            if(Stage==11)Click(TEXT("ui:language"));
            if(Stage==12)SaveStationEvidence(TEXT("energy-en"));
            if(Stage==13){Plan=TEXT("outage");RequestReplay();}
            if(Stage==14)SaveStationEvidence(TEXT("energy-outage"));
            if(Stage==15){Plan=TEXT("peak_balanced");RequestReplay();}
            if(Stage==16)SaveStationEvidence(TEXT("energy-balanced"));
            if(Stage==17){Plan=TEXT("baseline");RequestReplay();}
            if(Stage==18)SaveStationEvidence(TEXT("energy-baseline"));
            if(Stage==19)SetMinute(1799);
            if(Stage==20)SaveStationEvidence(TEXT("energy-tail"));
            if(Stage==21)Click(TEXT("ui:language"));
            if(Stage==22)SaveStationEvidence(TEXT("energy-zh-return"));
            if(Stage==23)FPlatformMisc::RequestExit(false);
        }
    }
    if(Moscow&&(FParse::Param(FCommandLine::Get(),TEXT("LabBilingualQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabLanguageRestartQA")))){
        MoscowTestElapsed+=Dt;
        if(MoscowTestElapsed>2.5f){MoscowTestElapsed=0;const int32 Stage=MoscowTestStage++;
            auto Click=[this](const FString& Key){if(!ClickLabInterface(GetWorld(),Key))UE_LOG(LogTemp,Error,TEXT("Bilingual QA click failed: %s"),*Key);};
            if(FParse::Param(FCommandLine::Get(),TEXT("LabLanguageRestartQA"))){
                if(Stage==0){Playing=false;SetMinute(1110);Action(TEXT("overview"));}
                if(Stage==1)SaveStationEvidence(TEXT("ui-restarted"));
                if(Stage==2)FPlatformMisc::RequestExit(false);
            }else{
                if(Stage==0){Playing=false;SetMinute(1110);Action(TEXT("overview"));}
                if(Stage==1)SaveStationEvidence(TEXT("ui-zh-city"));
                if(Stage==2&&LayoutEvidence){
                    FString Site=TEXT("s23");if(!LayoutEvidence->HasField(Site)){const auto& Icons=LayoutEvidence->GetArrayField(TEXT("station_icons"));if(!Icons.IsEmpty())Site=Icons[0]->AsObject()->GetStringField(TEXT("id"));}
                    if(!HoverLabInterface(GetWorld(),TEXT("map:")+Site))UE_LOG(LogTemp,Error,TEXT("Bilingual QA icon hover failed"));
                }
                if(Stage==3)SaveStationEvidence(TEXT("ui-zh-icon-hover"));
                if(Stage==4&&UIHoverEvidence)Click(UIHoverEvidence->GetStringField(TEXT("key")));
                if(Stage==5)SaveStationEvidence(TEXT("ui-icon-click"));
                if(Stage==6)OpenStation(TEXT("s23"));
                if(Stage==7)SaveStationEvidence(TEXT("ui-zh-station"));
                if(Stage==8)Click(TEXT("ui:language"));
                if(Stage==9)SaveStationEvidence(TEXT("ui-en-station"));
                if(Stage==10)Click(TEXT("label:interior:charger:s23_u1_p1"));
                if(Stage==11)SaveStationEvidence(TEXT("ui-en-charger"));
                if(Stage==12)Action(TEXT("interior:overview"));
                if(Stage==13)for(const auto&M:InteriorObjectMarkers())if(M.Vehicle&&ClickLabInterface(GetWorld(),TEXT("model:interior:vehicle:")+M.Id))break;
                if(Stage==14)SaveStationEvidence(TEXT("ui-en-vehicle"));
                if(Stage==15)Click(TEXT("interior:exit"));
                if(Stage==16)SaveStationEvidence(TEXT("ui-en-city"));
                if(Stage==17)Click(TEXT("ui:layers"));
                if(Stage==18)SaveStationEvidence(TEXT("ui-en-layers"));
                if(Stage==19)Click(TEXT("ui:camera"));
                if(Stage==20)SaveStationEvidence(TEXT("ui-en-camera"));
                if(Stage==21)Click(TEXT("ui:plans"));
                if(Stage==22)SaveStationEvidence(TEXT("ui-en-plans"));
                if(Stage==23)Click(TEXT("ui:experiment"));
                if(Stage==24)SaveStationEvidence(TEXT("ui-en-experiment"));
                if(Stage==25){Click(TEXT("ui:scene"));Click(TEXT("ui:language"));}
                if(Stage==26)SaveStationEvidence(TEXT("ui-zh-return"));
                if(Stage==27)Click(TEXT("ui:language"));
                if(Stage==28)SaveStationEvidence(TEXT("ui-en-persist"));
                if(Stage==29)FPlatformMisc::RequestExit(false);
            }
        }
    }
    if(Moscow&&FParse::Param(FCommandLine::Get(),TEXT("LabMoscowQA"))){
        MoscowTestElapsed+=Dt;
        if(MoscowTestElapsed>(FParse::Param(FCommandLine::Get(),TEXT("LabQuickQA"))?2.5f:4.f)){MoscowTestElapsed=0;int32 Stage=MoscowTestStage++;
            if(Stage==0){Playing=false;Action(TEXT("overview"));SetMinute(1110);}
            if(Stage==1)SaveStationEvidence(TEXT("mos-overview"));
            if(Stage==2)OpenStation(TEXT("s23"));
            if(Stage==3)SaveStationEvidence(TEXT("mos-station"));
            if(Stage==4){if(!ClickLabInterface(GetWorld(),TEXT("label:interior:charger:s23_u1_p1")))Action(TEXT("interior:charger:s23_u1_p1"));}
            if(Stage==5)SaveStationEvidence(TEXT("mos-charger"));
            if(Stage==6)Action(TEXT("interior:overview"));
            if(Stage==7){for(const auto&M:InteriorObjectMarkers())if(M.Vehicle&&ClickLabInterface(GetWorld(),TEXT("model:interior:vehicle:")+M.Id))break;}
            if(Stage==8)SaveStationEvidence(TEXT("mos-vehicle"));
            if(Stage==9){SetMinute(400);Action(TEXT("interior:overview"));}
            if(Stage==10)SaveStationEvidence(TEXT("mos-rewind"));
            if(Stage==11){ExitStation();Plan=TEXT("peak_balanced");RequestReplay();SetMinute(1110);}
            if(Stage==12)SaveStationEvidence(TEXT("mos-balanced"));
            if(Stage==13){Plan=TEXT("outage");RequestReplay();SetMinute(1000);OpenStation(TEXT("s23"));}
            if(Stage==14)SaveStationEvidence(TEXT("mos-outage"));
            if(Stage==15){ExitStation();Plan=TEXT("baseline");RequestReplay();SetMinute(540);}
            if(Stage==16)SaveStationEvidence(TEXT("mos-baseline"));
            if(Stage==17){Plan=TEXT("peak_fixed");RequestReplay();SetMinute(1110);OpenStation(TEXT("s23"));}
            if(Stage==18){SaveStationEvidence(TEXT("mos-final"));UE_LOG(LogTemp,Display,TEXT("Moscow native QA complete"));}
            if(Stage==19){if(!FParse::Param(FCommandLine::Get(),TEXT("LabLiquidQA")))FPlatformMisc::RequestExit(false);else ClickLabInterface(GetWorld(),TEXT("speed"));}
            if(Stage==20)HoverLabInterface(GetWorld(),TEXT("play"));
            if(Stage==21)SaveStationEvidence(TEXT("mos-glass-hover"));
            if(Stage==22)ClickLabInterface(GetWorld(),TEXT("play"));
            if(Stage==23)SaveStationEvidence(TEXT("mos-glass-playing"));
            if(Stage==24)ClickLabInterface(GetWorld(),TEXT("play"));
            if(Stage==25)DragLabInterface(GetWorld(),TEXT("replay:progress"),.75f);
            if(Stage==26)SaveStationEvidence(TEXT("mos-glass-seek"));
            if(Stage==27)FPlatformMisc::RequestExit(false);
        }
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabRefinedQA"))){
        RefinedTestElapsed+=Dt;
        const float Times[]={6,7.5f,8,8.7f,9,9.7f,10,10.7f,11,11.7f,12,12.7f,13,13.7f,14,14.7f,15,15.7f,16,16.7f,17,17.2f,19.5f,20,20.8f,21,21.8f,22,24.4f,25,25.8f,26,28.2f,29,29.8f,30,32.3f,33,33.5f,35.7f};
        const TCHAR* Names[]={nullptr,TEXT("refined-before"),nullptr,TEXT("refined-replay-open"),nullptr,TEXT("refined-day"),nullptr,TEXT("refined-speed"),nullptr,TEXT("refined-jump"),nullptr,TEXT("refined-seek-quarter"),nullptr,TEXT("refined-seek-threequarter"),nullptr,TEXT("refined-playing"),nullptr,TEXT("refined-paused"),nullptr,TEXT("refined-replay-closed"),nullptr,nullptr,TEXT("refined-station"),nullptr,TEXT("refined-hover-charger"),nullptr,TEXT("refined-unhover"),nullptr,TEXT("refined-selected-charger"),nullptr,TEXT("refined-hover-selected-charger"),nullptr,TEXT("refined-station-overview"),nullptr,TEXT("refined-hover-vehicle"),nullptr,TEXT("refined-selected-vehicle"),nullptr,nullptr,TEXT("refined-return")};
        if(RefinedTestStage<UE_ARRAY_COUNT(Times)&&RefinedTestElapsed>=Times[RefinedTestStage]){
            const int32 Stage=RefinedTestStage++;
            auto Click=[this](const FString& Key){if(!ClickLabInterface(GetWorld(),Key))UE_LOG(LogTemp,Error,TEXT("Harbin refined QA click failed: %s"),*Key);};
            auto Hover=[this](const FString& Key){if(!HoverLabInterface(GetWorld(),Key))UE_LOG(LogTemp,Error,TEXT("Harbin refined QA hover failed: %s"),*Key);};
            if(Stage==0){Plan=TEXT("existing");Node=TEXT("root");RequestReplay();Action(TEXT("overview"));SetMinute(583);Playing=false;Speed=12;UIClickEvidence.Reset();UIHoverEvidence.Reset();UIDragEvidence.Reset();PickEvidence.Reset();}
            else if(Stage==2||Stage==18)Click(TEXT("ui:replay"));
            else if(Stage==4)Click(TEXT("day:2"));
            else if(Stage==6)Click(TEXT("speed"));
            else if(Stage==8)Click(TEXT("time:540"));
            else if(Stage==10||Stage==12){if(!DragLabInterface(GetWorld(),TEXT("replay:progress"),Stage==10?.25f:.75f))UE_LOG(LogTemp,Error,TEXT("Harbin refined QA drag failed"));}
            else if(Stage==14||Stage==16)Click(TEXT("play"));
            else if(Stage==20){SetMinute(583);Playing=false;Action(TEXT("overview"));UIClickEvidence.Reset();UIHoverEvidence.Reset();UIDragEvidence.Reset();PickEvidence.Reset();}
            else if(Stage==21)Click(TEXT("map:s0"));
            else if(Stage==23||Stage==29)Hover(TEXT("label:interior:charger:s0_fast_1"));
            else if(Stage==25||Stage==37)Hover(TEXT("ui:directory"));
            else if(Stage==27)Click(TEXT("label:interior:charger:s0_fast_1"));
            else if(Stage==31)Click(TEXT("interior:overview"));
            else if(Stage==33)Hover(TEXT("label:interior:vehicle:s0_v0004"));
            else if(Stage==35)Click(TEXT("label:interior:vehicle:s0_v0004"));
            else if(Stage==38)Click(TEXT("interior:exit"));
            else if(Names[Stage])SaveStationEvidence(Names[Stage]);
        }
        if(RefinedTestStage==UE_ARRAY_COUNT(Times)&&RefinedTestElapsed>37.f){++RefinedTestStage;if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->ConsoleCommand(TEXT("quit"));}
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabSidebarQA"))){
        SidebarTestElapsed+=Dt;
        const float Times[]={6,7.5f,8,8.8f,9.5f,12,12.5f,13,13.5f,16,16.5f,19,19.5f,22,22.5f,23.3f,24,26.5f,27,29.5f,30,32.5f,33,34,34.5f,35.5f,36,37,37.5f,38.5f};
        const TCHAR* Names[]={nullptr,TEXT("sidebar-before"),nullptr,TEXT("sidebar-directory"),nullptr,TEXT("sidebar-station"),nullptr,TEXT("sidebar-station-directory"),nullptr,TEXT("sidebar-charger"),nullptr,TEXT("sidebar-related-vehicle"),nullptr,TEXT("sidebar-related-charger"),nullptr,TEXT("sidebar-inspector-closed"),nullptr,TEXT("sidebar-label-reopen"),nullptr,TEXT("sidebar-station-overview"),nullptr,TEXT("sidebar-return"),nullptr,TEXT("sidebar-analysis"),nullptr,TEXT("sidebar-scene"),nullptr,TEXT("sidebar-experiment"),nullptr,TEXT("sidebar-scene-again")};
        const TCHAR* Keys[]={TEXT(""),TEXT("ui:directory"),TEXT("site:s0"),TEXT("ui:directory"),TEXT("interior:charger:s0_fast_1"),TEXT("ui:related-vehicle"),TEXT("interior:charger-focus"),TEXT("ui:inspector-close"),TEXT("label:interior:charger:s0_fast_1"),TEXT("interior:overview"),TEXT("interior:exit"),TEXT("ui:analysis"),TEXT("ui:scene"),TEXT("ui:experiment"),TEXT("ui:scene")};
        if(SidebarTestStage<UE_ARRAY_COUNT(Times)&&SidebarTestElapsed>=Times[SidebarTestStage]){
            const int32 Stage=SidebarTestStage++;
            if(Stage==0){Plan=TEXT("existing");Node=TEXT("root");RequestReplay();Action(TEXT("overview"));SetMinute(583);Playing=false;UIClickEvidence.Reset();PickEvidence.Reset();}
            else if(Stage%2)SaveStationEvidence(Names[Stage]);
            else if(!ClickLabInterface(GetWorld(),Keys[Stage/2]))UE_LOG(LogTemp,Error,TEXT("Harbin sidebar QA click failed: %s"),Keys[Stage/2]);
        }
        if(SidebarTestStage==UE_ARRAY_COUNT(Times)&&SidebarTestElapsed>40.f){++SidebarTestStage;if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->ConsoleCommand(TEXT("quit"));}
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabStationObjectQA"))){
        StationObjectTestElapsed+=Dt;
        const float Times[]={6,7.5f,8,10.2f,12.4f,13,15.2f,15.4f,17.6f,19.8f,20,22.2f,24.4f,24.6f,26.8f,29,29.2f,31.4f,31.6f,32.4f,32.6f,34.8f,35,37.4f,37.6f,39.8f,42,42.2f,44.4f,44.6f,45.2f,47.4f,49.6f};
        const TCHAR* Names[]={nullptr,TEXT("objects-before"),nullptr,nullptr,TEXT("objects-overview"),nullptr,TEXT("objects-label-charger"),nullptr,nullptr,TEXT("objects-label-vehicle"),nullptr,nullptr,TEXT("objects-model-charger"),nullptr,nullptr,TEXT("objects-model-vehicle"),nullptr,TEXT("objects-time-change"),nullptr,TEXT("objects-rewind"),nullptr,TEXT("objects-departure"),nullptr,TEXT("objects-session-switch"),nullptr,nullptr,TEXT("objects-bus-model"),nullptr,TEXT("objects-bus-label"),nullptr,nullptr,nullptr,TEXT("objects-return")};
        if(StationObjectTestStage<UE_ARRAY_COUNT(Times)&&StationObjectTestElapsed>=Times[StationObjectTestStage]){
            const int Stage=StationObjectTestStage++;
            auto Click=[this](const FString& Key){if(!ClickLabInterface(GetWorld(),Key))UE_LOG(LogTemp,Error,TEXT("Harbin object QA click failed: %s"),*Key);};
            if(Stage==0){Plan=TEXT("existing");Node=TEXT("root");RequestReplay();Action(TEXT("overview"));SetMinute(583);Playing=false;UIClickEvidence.Reset();PickEvidence.Reset();}
            else if(Stage==2)Click(TEXT("map:s0"));
            else if(Stage==3||Stage==7||Stage==10||Stage==13)Click(TEXT("interior:overview"));
            else if(Stage==5)Click(TEXT("label:interior:charger:s0_fast_1"));
            else if(Stage==8)Click(TEXT("label:interior:vehicle:s0_v0004"));
            else if(Stage==11)Click(TEXT("model:interior:charger:s0_fast_1"));
            else if(Stage==14)Click(TEXT("model:interior:vehicle:s0_v0004"));
            else if(Stage==16)SetMinute(596);
            else if(Stage==18)SetMinute(530);
            else if(Stage==20){SetMinute(610);Click(TEXT("interior:overview"));}
            else if(Stage==22){SetMinute(583);Node=TEXT("y27");RequestReplay();}
            else if(Stage==24)Click(TEXT("interior:overview"));
            else if(Stage==25)Click(TEXT("model:bus"));
            else if(Stage==27)Click(TEXT("label:bus"));
            else if(Stage==29)Click(TEXT("ui:directory"));
            else if(Stage==30)Click(TEXT("site:s0"));
            else if(Stage==31)Click(TEXT("interior:exit"));
            else if(Names[Stage])SaveStationEvidence(Names[Stage]);
        }
        if(StationObjectTestStage==UE_ARRAY_COUNT(Times)&&StationObjectTestElapsed>52.f){++StationObjectTestStage;if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->ConsoleCommand(TEXT("quit"));}
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabStationZoomQA"))){
        StationZoomTestElapsed+=Dt;
        const float Times[]={6,7.5f,8,8.12f,8.4f,8.8f,9.2f,10.2f,12,12.12f,12.5f,13,14.2f,16,16.6f,18.8f};
        const TCHAR* Names[]={nullptr,TEXT("zoom-before"),nullptr,TEXT("zoom-enter-0"),TEXT("zoom-enter-1"),TEXT("zoom-enter-2"),TEXT("zoom-enter-3"),TEXT("zoom-enter-done"),nullptr,TEXT("zoom-return-0"),TEXT("zoom-return-1"),TEXT("zoom-return-2"),TEXT("zoom-return-done"),nullptr,nullptr,TEXT("zoom-s1-done")};
        if(StationZoomTestStage<UE_ARRAY_COUNT(Times)&&StationZoomTestElapsed>=Times[StationZoomTestStage]){
            const int32 Stage=StationZoomTestStage++;
            if(Stage==0){Plan=TEXT("existing");Node=TEXT("root");RequestReplay();Action(TEXT("overview"));SetMinute(583);Playing=false;UIClickEvidence.Reset();}
            else if(Stage==2)ClickLabInterface(GetWorld(),TEXT("map:s0"));
            else if(Stage==8)ClickLabInterface(GetWorld(),TEXT("interior:exit"));
            else if(Stage==13)ClickLabInterface(GetWorld(),TEXT("ui:directory"));
            else if(Stage==14)ClickLabInterface(GetWorld(),TEXT("site:s1"));
            else if(Names[Stage])SaveStationEvidence(Names[Stage]);
        }
        if(StationZoomTestStage==UE_ARRAY_COUNT(Times)&&StationZoomTestElapsed>21.5f){++StationZoomTestStage;if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->ConsoleCommand(TEXT("quit"));}
    }
    // This mode clicks current painted controls through Slate. It deliberately
    // does not call OpenStation/EnterStation as a substitute for a user's click.
    if(FParse::Param(FCommandLine::Get(),TEXT("LabStationClickQA"))){
        StationClickTestElapsed+=Dt;
        const float Times[]={6,8,10,12,14,16,16.8f,18,20,22,24,24.8f,26,28,28.8f,30,32,32.8f,34,36,38,40};
        const TCHAR* Names[]={nullptr,TEXT("click-map-before"),nullptr,TEXT("click-map-s0"),nullptr,TEXT("click-return-map"),nullptr,nullptr,TEXT("click-sidebar-s1"),nullptr,TEXT("click-sidebar-return"),nullptr,nullptr,TEXT("click-unbuilt-s4"),nullptr,nullptr,TEXT("click-sidebar-s0"),nullptr,nullptr,TEXT("click-bay"),nullptr,TEXT("click-charger")};
        const TCHAR* Clicks[]={TEXT(""),TEXT(""),TEXT("map:s0"),TEXT(""),TEXT("interior:exit"),TEXT(""),TEXT("ui:directory"),TEXT("site:s1"),TEXT(""),TEXT("interior:exit"),TEXT(""),TEXT("ui:directory"),TEXT("site:s4"),TEXT(""),TEXT("ui:directory"),TEXT("site:s0"),TEXT(""),TEXT("ui:directory"),TEXT("interior:bay:s0_fast_1"),TEXT(""),TEXT("interior:charger-focus"),TEXT("")};
        if(StationClickTestStage<UE_ARRAY_COUNT(Times)&&StationClickTestElapsed>Times[StationClickTestStage]){
            const int32 Stage=StationClickTestStage++;
            if(Stage==0){Playing=false;Plan=TEXT("existing");Node=TEXT("root");RequestReplay();Action(TEXT("overview"));SetMinute(583);LastStationOpen.Reset();UIClickEvidence.Reset();}
            else if(Names[Stage])SaveStationEvidence(Names[Stage]);
            else if(!ClickLabInterface(GetWorld(),Clicks[Stage]))UE_LOG(LogTemp,Error,TEXT("Harbin UI click failed: %s"),Clicks[Stage]);
        }
        if(StationClickTestStage==UE_ARRAY_COUNT(Times)&&StationClickTestElapsed>44){
            StationClickTestStage++;
            if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->ConsoleCommand(TEXT("quit"));
        }
    }
    // Opt-in packaging regression: different aspect ratios and the actual desktop fullscreen.
    if(FParse::Param(FCommandLine::Get(),TEXT("LabLayoutQA"))) {
        LayoutTestElapsed+=Dt;
        if(LayoutTestStage<8&&LayoutTestElapsed>8+LayoutTestStage*4){
            const int View=LayoutTestStage/2;
            if(LayoutTestStage%2)SaveVisualEvidence(FString::Printf(TEXT("layout-%d"),View));
            else {auto* Settings=UGameUserSettings::GetGameUserSettings();
                const FIntPoint Sizes[]={FIntPoint(1280,720),FIntPoint(1920,1080),FIntPoint(2560,1080)};
                Settings->SetFullscreenMode(View==3?EWindowMode::WindowedFullscreen:EWindowMode::Windowed);
                Settings->SetScreenResolution(View==3?Settings->GetDesktopResolution():Sizes[View]);Settings->ApplyResolutionSettings(false);
                Action(TEXT("overview"));Playing=false;SetMinute(1020);ExperimentOpen=View==3;
            }
            LayoutTestStage++;
        }
    }
    // Explicit test mode only: capture real rendered views and the exact map data.
    if(FParse::Param(FCommandLine::Get(),TEXT("LabStationQA"))){
        StationTestElapsed+=Dt;
        if(StationTestStage<18&&StationTestElapsed>5+StationTestStage*3){
            const int32 View=StationTestStage/2;
            const TCHAR* Names[]={TEXT("station-dark-map"),TEXT("station-overview"),TEXT("station-charger"),TEXT("station-queue"),TEXT("station-vehicle"),TEXT("station-charging"),TEXT("station-year-change"),TEXT("station-energy"),TEXT("station-return")};
            if(StationTestStage%2){Playing=false;SaveStationEvidence(Names[View]);}
            else{
                Playing=false;
                if(View==0){ExitStation();Plan=TEXT("existing");Node=TEXT("root");RequestReplay();Action(TEXT("overview"));SetMinute(583);}
                if(View==1){SelectSite(TEXT("s0"));EnterStation();SetMinute(583);Action(TEXT("interior:overview"));}
                if(View==2&&StationDetail){
                    InteriorCanopy=false;InteriorActor->SetCanopyVisible(false);
                    Action(TEXT("interior:charger:")+StationDetail->GetArrayField(TEXT("bays"))[0]->AsObject()->GetStringField(TEXT("id")));
                }
                if(View==3){Action(TEXT("interior:queue"));}
                if(View==4&&StationDetail){for(const auto& V:StationDetail->GetArrayField(TEXT("vehicles"))){auto C=V->AsObject();if(Minute>=C->GetNumberField(TEXT("arrival_min"))&&Minute<C->GetNumberField(TEXT("enter_min"))){Action(TEXT("interior:vehicle:")+C->GetStringField(TEXT("id")));break;}}}
                if(View==5){SetMinute(554);Action(TEXT("interior:overview"));}
                if(View==6){Node=TEXT("y27");RequestReplay();SetMinute(583);}
                if(View==7){ExitStation();Plan=TEXT("energy");Node=TEXT("y28");RequestReplay();SelectSite(TEXT("s5"));SetMinute(583);EnterStation();}
                if(View==8){ExitStation();Action(TEXT("overview"));SetMinute(1020);}
            }
            StationTestStage++;
        }
        if(StationTestStage==18&&StationTestElapsed>61){
            StationTestStage++;
            if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->ConsoleCommand(TEXT("quit"));
        }
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabVisualQA"))) {
        VisualTestElapsed+=Dt;
        if(VisualTestStage<34 && VisualTestElapsed>4+VisualTestStage*3) {
            int View=VisualTestStage/2;
            const TCHAR* Names[]={TEXT("overview"),TEXT("energy-site"),TEXT("year-2026"),TEXT("region"),TEXT("playing"),TEXT("heat-hour"),TEXT("heat-day"),TEXT("heat-energy"),TEXT("energy-chart"),TEXT("bus-model"),TEXT("candidate"),TEXT("cell"),TEXT("pulse-a"),TEXT("pulse-b"),TEXT("flow-motion"),TEXT("flow-breath-a"),TEXT("flow-breath-b")};
            if(VisualTestStage%2) {Playing=false;SaveVisualEvidence(Names[View]);}
            else {
                Playing=false;Plan=TEXT("energy");Node=View==2?TEXT("root"):TEXT("y28");RequestReplay();Action(TEXT("overview"));
                MapMode=View>=5&&View<=8?TEXT("demand"):TEXT("region");HeatDaily=View==6||View==7;HeatEnergy=View==7;
                DetailTab=TEXT("flow");FlowSlot=-1;SetMinute(View>=4?1020:540);
                if(View==1||View==8){SelectSite(TEXT("s5"));SetMinute(View==8?6630:2010);if(View==8)DetailTab=TEXT("energy");}
                if(View==3)Action(TEXT("region:1"));
                if(View==4)Playing=true;
                if(View==9){SetMinute(430);Action(TEXT("bus"));}
                if(View==10){Plan=TEXT("joint");RequestReplay();SelectSite(TEXT("s4"));}
                if(View==11)Action(TEXT("cell:7"));
                if(View==12||View==13){Action(TEXT("region:1"));VisualClock=View==12?.75f:2.25f;}
                if(View==14){Action(TEXT("region:1"));Playing=true;}
                if(View==15||View==16){Action(TEXT("overview"));VisualClock=View==15?.75f:2.25f;}
            }
            VisualTestStage++;
        }
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabCapture")) && !CaptureStarted) {
        CaptureElapsed+=Dt;
        if(CaptureElapsed>12) {
            CaptureStarted=true;
            // Start only after the renderer is initialized; startup CSV capture crashes this UE build.
            GEngine->Exec(GetWorld(),TEXT("CsvProfile frames=1800"));
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots/Harbin-packaged.png"),true,false);
        }
    }
    if(Backend.IsValid() && !BackendReady && !Busy && HealthAttempts<5) {
        HealthTime+=Dt;
        if(HealthTime>2) {
            HealthTime=0;HealthAttempts++;
            Http(TEXT("/health"),TEXT("GET"),TEXT(""),[this](auto Health){
                BackendReady=Health->GetStringField(TEXT("status"))==TEXT("ok");
                if(BackendReady) {
                    if(!StationInterior)Status=Moscow?ScenarioLabel()+TEXT(" · UE5本地事件计算就绪"):TEXT("协调车流回放 · 本地计算服务就绪");
                    UE_LOG(LogTemp,Display,TEXT("Harbin local computation service ready"));
                }
            });
        }
    }
    auto* PC=GetWorld()->GetFirstPlayerController(); float MX,MY;
    // F11 / Alt+Enter are handled once by GameViewportClient, before PlayerController input.
    if(IsMapPointer()) {
        if(PC->IsInputKeyDown(EKeys::RightMouseButton)) {TakeCameraControl();PC->GetInputMouseDelta(MX,MY);Yaw+=MX*.25;Pitch=FMath::Clamp(Pitch+MY*.2f,16.f,85.f);RenderYaw=Yaw;RenderPitch=Pitch;UpdateCamera();}
        if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)){TakeCameraControl();Distance=FMath::Max(DetailedSite.IsEmpty()?6500.f:650.f,Distance*.85f);}
        if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)){TakeCameraControl();Distance=FMath::Min(StationInterior?60000.f:(Moscow?16000000.f:1100000.f),Distance/.85f);}
    }
    FVector Pan(0); if(PC->IsInputKeyDown(EKeys::W))Pan.X+=1;if(PC->IsInputKeyDown(EKeys::S))Pan.X-=1;
    if(PC->IsInputKeyDown(EKeys::D))Pan.Y+=1;if(PC->IsInputKeyDown(EKeys::A))Pan.Y-=1;
    if(!Pan.IsZero()){TakeCameraControl();Focus+=Pan*Distance*.3f*Dt;RenderFocus=Focus;UpdateCamera();}
    if(Playing && !Busy) {Minute=FMath::Fmod(Minute+Dt*Speed,Horizon());UpdateState();}
    if(Busy && !Job.IsEmpty()) {PollTime+=Dt; if(PollTime>.5) {PollTime=0;FString Current=Job;
        Http(TEXT("/jobs/")+Current,TEXT("GET"),TEXT(""),[this,Current](auto J){if(Job!=Current)return;
            FString State=J->GetStringField(TEXT("state"));
            if(State==TEXT("completed"))AcceptResult(J->GetObjectField(TEXT("result")));
            else if(State==TEXT("failed") || State==TEXT("cancelled")){Busy=false;Job.Reset();Status=TEXT("计算失败或已取消，保留原结果");}
        }); }}
    if(Touring && !Busy) {TourTime+=Dt; if(TourTime>12) {
        TourTime=0; static int Step=0;Step=(Step+1)%4;
        if(Step==0){Action(TEXT("overview"));SetMinute(17*60);Playing=true;}
        if(Step==1){Action(TEXT("region:1"));SetMinute(9*60);Playing=true;}
        if(Step==2){Plan=Moscow?TEXT("baseline"):TEXT("energy");Node=TEXT("root");RequestReplay();SelectSite(TEXT("s5"));}
        if(Step==3){Plan=Moscow?TEXT("peak_balanced"):TEXT("energy");Node=Moscow?TEXT("root"):TEXT("y28");RequestReplay();SelectSite(TEXT("s5"));SetMinute(2010);Playing=true;}
    }}
}
void ALabWorld::SaveVisualEvidence(const FString& Name) {
    const FString Folder=FPaths::ProjectSavedDir()/TEXT("VisualQA");IFileManager::Get().MakeDirectory(*Folder,true);
    auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("view"),Name);J->SetStringField(TEXT("plan"),Plan);J->SetStringField(TEXT("node"),Node);
    J->SetObjectField(TEXT("planning"),PlanningEvidence());
    if(FiveMode)J->SetObjectField(TEXT("five"),FiveEvidence());
    if(ExploreMode)J->SetObjectField(TEXT("explore"),ExploreEvidence());
    if(VisualStory)J->SetObjectField(TEXT("visual"),VisualEvidence());
    J->SetStringField(TEXT("build_id"),BuildId());J->SetStringField(TEXT("detail_tab"),DetailTab);J->SetStringField(TEXT("last_action"),LastAction);J->SetStringField(TEXT("last_station_open"),LastStationOpen);
    auto CameraEvidence=MakeShared<FJsonObject>();CameraEvidence->SetBoolField(TEXT("stable_backdrop"),!FParse::Param(FCommandLine::Get(),TEXT("LabLegacyBackdrop")));CameraEvidence->SetNumberField(TEXT("distance_cm"),Distance);CameraEvidence->SetNumberField(TEXT("rendered_distance_cm"),RenderDistance);CameraEvidence->SetNumberField(TEXT("pitch_deg"),Pitch);
    TArray<TSharedPtr<FJsonValue>> FocusValues;for(double Coordinate:{Focus.X,Focus.Y,Focus.Z})FocusValues.Add(MakeShared<FJsonValueNumber>(Coordinate));CameraEvidence->SetArrayField(TEXT("focus_cm"),FocusValues);J->SetObjectField(TEXT("camera"),CameraEvidence);
    auto VectorValues=[](FVector V){TArray<TSharedPtr<FJsonValue>> Values;for(double N:{V.X,V.Y,V.Z})Values.Add(MakeShared<FJsonValueNumber>(N));return Values;};
    CameraEvidence->SetArrayField(TEXT("rendered_focus_cm"),VectorValues(RenderFocus));
    CameraEvidence->SetNumberField(TEXT("rendered_yaw_deg"),RenderYaw);CameraEvidence->SetNumberField(TEXT("rendered_pitch_deg"),RenderPitch);
    auto Transition=MakeShared<FJsonObject>();Transition->SetBoolField(TEXT("active"),CameraMoving);Transition->SetStringField(TEXT("kind"),CameraMoveKind);
    Transition->SetNumberField(TEXT("elapsed"),CameraMoveElapsed);Transition->SetNumberField(TEXT("duration"),CameraMoveDuration);Transition->SetNumberField(TEXT("progress"),CameraMoveElapsed/CameraMoveDuration);J->SetObjectField(TEXT("transition"),Transition);
    auto Context=MakeShared<FJsonObject>();Context->SetBoolField(TEXT("roads_visible"),CityRoads&&CityRoads->IsVisible());Context->SetBoolField(TEXT("buildings_visible"),CityBuildings&&CityBuildings->IsVisible());
    Context->SetNumberField(TEXT("road_instances"),CityRoads?CityRoads->GetInstanceCount():0);Context->SetNumberField(TEXT("building_count"),Scene->GetArrayField(TEXT("buildings")).Num());J->SetObjectField(TEXT("city_context"),Context);
    if(StationPlacement&&InteriorActor){
        auto Placement=MakeShared<FJsonObject>();Placement->SetArrayField(TEXT("display_center_cm"),VectorValues(InteriorActor->GetActorTransform().TransformPosition(InteriorActor->FootprintCenter())));
        Placement->SetArrayField(TEXT("source_center_cm"),VectorValues(SitePosition(Selected)));Placement->SetNumberField(TEXT("offset_m"),StationPlacement->GetNumberField(TEXT("offset_distance_m")));
        Placement->SetBoolField(TEXT("illustrative"),true);Placement->SetBoolField(TEXT("actor_visible"),!InteriorActor->IsHidden());Placement->SetBoolField(TEXT("embedded"),InteriorActor->IsEmbedded());J->SetObjectField(TEXT("station_placement"),Placement);
    }
    if(UIClickEvidence)J->SetObjectField(TEXT("ui_click"),UIClickEvidence);
    if(UIHoverEvidence)J->SetObjectField(TEXT("ui_hover"),UIHoverEvidence);
    if(UIDragEvidence)J->SetObjectField(TEXT("ui_drag"),UIDragEvidence);
    if(PickEvidence)J->SetObjectField(TEXT("pick_evidence"),PickEvidence);
    J->SetBoolField(TEXT("playing"),Playing);J->SetNumberField(TEXT("speed"),Speed);
    J->SetNumberField(TEXT("minute"),Minute);J->SetStringField(TEXT("mode"),Result->GetStringField(TEXT("mode")));
    J->SetStringField(TEXT("map_mode"),MapMode);J->SetBoolField(TEXT("daily"),HeatDaily);J->SetBoolField(TEXT("kwh"),HeatEnergy);J->SetNumberField(TEXT("heat_max"),HeatMaximum());
    J->SetStringField(TEXT("selection_kind"),SelectionKind);J->SetStringField(TEXT("selected_site"),Selected);J->SetNumberField(TEXT("selected_region"),Region);J->SetNumberField(TEXT("selected_cell"),Cell);
    J->SetStringField(TEXT("detail_tab"),DetailTab);J->SetNumberField(TEXT("pulse"),SelectionPulse());J->SetNumberField(TEXT("flow_clock"),FlowClock);
    J->SetNumberField(TEXT("traffic_pulse"),TrafficPulse());
    TArray<TSharedPtr<FJsonValue>> Heat;for(int I=0;I<12;I++)Heat.Add(MakeShared<FJsonValueNumber>(HeatValue(I)));J->SetArrayField(TEXT("heat_values"),Heat);
    TArray<TSharedPtr<FJsonValue>> Flows;
    for(const auto&F:VisibleFlows){auto V=MakeShared<FJsonObject>();V->SetStringField(TEXT("route"),F.Route);V->SetNumberField(TEXT("amount"),F.Amount);V->SetNumberField(TEXT("strength"),F.Strength);Flows.Add(MakeShared<FJsonValueObject>(V));}
    J->SetArrayField(TEXT("map_flows"),Flows);if(Moscow)J->SetNumberField(TEXT("od_window_minutes"),15);
    if(LayoutEvidence)J->SetObjectField(TEXT("layout"),LayoutEvidence);
    J->SetBoolField(TEXT("station_interior"),StationInterior);
    if(StationInterior&&StationDetail){
        TArray<TSharedPtr<FJsonValue>> Markers;
        for(const auto& Marker:InteriorObjectMarkers()){
            auto Record=MakeShared<FJsonObject>();Record->SetStringField(TEXT("key"),Marker.Key);Record->SetStringField(TEXT("id"),Marker.Id);Record->SetStringField(TEXT("label"),Marker.Label);
            Record->SetBoolField(TEXT("vehicle"),Marker.Vehicle);Record->SetArrayField(TEXT("anchor_cm"),VectorValues(Marker.Anchor));Record->SetArrayField(TEXT("hit_point_cm"),VectorValues(Marker.HitPoint));Markers.Add(MakeShared<FJsonValueObject>(Record));
        }
        J->SetArrayField(TEXT("interior_markers"),Markers);
        J->SetStringField(TEXT("interior_selection"),InteriorSelection);J->SetBoolField(TEXT("canopy_visible"),InteriorCanopy);
        J->SetStringField(TEXT("station_source"),StationDetail->GetStringField(TEXT("source")));
        auto Metrics=MakeShared<FJsonObject>();for(const auto& P:InteriorMetrics)Metrics->SetNumberField(P.Key,P.Value);J->SetObjectField(TEXT("interior_metrics"),Metrics);
        TArray<TSharedPtr<FJsonValue>> Bays,VisibleVehicles;
        for(const auto& V:StationDetail->GetArrayField(TEXT("bays"))){auto B=MakeShared<FJsonObject>(*V->AsObject());B->SetStringField(TEXT("state"),InteriorBayState(B->GetStringField(TEXT("id"))));Bays.Add(MakeShared<FJsonValueObject>(B));}
        for(const auto& V:StationDetail->GetArrayField(TEXT("vehicles"))){auto C=V->AsObject();if(Minute<C->GetNumberField(TEXT("arrival_min"))||Minute>=C->GetNumberField(TEXT("leave_min"))+1)continue;
            auto B=MakeShared<FJsonObject>(*C);B->SetStringField(TEXT("state"),InteriorVehicleState(B->GetStringField(TEXT("id"))));VisibleVehicles.Add(MakeShared<FJsonValueObject>(B));}
        J->SetArrayField(TEXT("interior_bays"),Bays);J->SetArrayField(TEXT("interior_visible_vehicles"),VisibleVehicles);
        if(InteriorActor){TArray<UActorComponent*> Parts;InteriorActor->GetComponents(Parts);J->SetNumberField(TEXT("interior_component_count"),Parts.Num());int32 InstancesCount=0;
            for(auto* Part:Parts)if(auto* Mesh=Cast<UInstancedStaticMeshComponent>(Part))InstancesCount+=Mesh->GetInstanceCount();J->SetNumberField(TEXT("interior_static_instances"),InstancesCount);}
    }
    auto Stations=MakeShared<FJsonObject>();for(const auto&Pair:SiteLocations){auto V=MakeShared<FJsonObject>();V->SetStringField(TEXT("state"),SiteState(Pair.Key));for(const FString Field:{TEXT("ev"),TEXT("grid"),TEXT("waiting"),TEXT("soc"),TEXT("pv")})V->SetNumberField(Field,Sample(Pair.Key,Field));Stations->SetObjectField(Pair.Key,V);}J->SetObjectField(TEXT("stations"),Stations);
    auto Grid=MakeShared<FJsonObject>();for(const auto&Pair:FeederHubs){auto V=MakeShared<FJsonObject>();V->SetNumberField(TEXT("load"),FeederLoad(Pair.Key));V->SetNumberField(TEXT("capacity"),FeederCapacity(Pair.Key));Grid->SetObjectField(Pair.Key,V);}J->SetObjectField(TEXT("feeders"),Grid);
    FString Text;FJsonSerializer::Serialize(J,TJsonWriterFactory<>::Create(&Text));FFileHelper::SaveStringToFile(Text,*(Folder/(Name+TEXT(".json"))));
    FScreenshotRequest::RequestScreenshot(Folder/(Name+TEXT(".png")),true,false);
    UE_LOG(LogTemp,Display,TEXT("Harbin visual evidence saved: %s"),*Name);
}
void ALabWorld::SaveStationEvidence(const FString& Name){SaveVisualEvidence(Name);}
bool ALabWorld::IsMapPointer() const {
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return false;
    int W=0,H=0;float X=0,Y=0;PC->GetViewportSize(W,H);PC->GetMousePosition(X,Y);
    if(W<=0||H<=0)return false;X/=W;Y/=H;
    if(!(X>MapPointerNormalized.X&&X<MapPointerNormalized.Z&&Y>MapPointerNormalized.Y&&Y<MapPointerNormalized.W))return false;
    // Floating controls lie inside the scene rectangle. Mouse-wheel and right-
    // drag camera input must respect their painted bounds just like Slate clicks.
    if(LayoutEvidence.IsValid()){
        double DesignWidth=0,DesignHeight=0;const TArray<TSharedPtr<FJsonValue>>* Occlusions=nullptr;
        if(LayoutEvidence->TryGetNumberField(TEXT("design_width"),DesignWidth)&&LayoutEvidence->TryGetNumberField(TEXT("design_height"),DesignHeight)&&LayoutEvidence->TryGetArrayField(TEXT("occlusions"),Occlusions)){
            const FVector2D Pointer(X*DesignWidth,Y*DesignHeight);
            for(const auto& Value:*Occlusions){const auto& Rect=Value->AsArray();if(Rect.Num()==4&&FSlateRect(Rect[0]->AsNumber(),Rect[1]->AsNumber(),Rect[2]->AsNumber(),Rect[3]->AsNumber()).ContainsPoint(Pointer))return false;}
        }
    }
    return true;
}
float ALabWorld::WindowSum(const FString& Id,const FString& Field) const {
    if(!Result)return 0;const auto&A=Result->GetObjectField(TEXT("sites"))->GetObjectField(Id)->GetArrayField(Field);
    const int N=HeatDaily?48:2,Start=(int)(Minute/(N*30))*N;float V=0;
    for(int I=Start;I<Start+N&&I<A.Num();I++)V+=A[I]->AsNumber();return V;
}
FString ALabWorld::WindowLabel() const {
    return HeatDaily?TEXT("当日"):FString::Printf(TEXT("%02d—%02d时"),(int)Minute%1440/60,(int)Minute%1440/60+1);
}
float ALabWorld::HeatValue(int32 Zone) const {
    if(!Result)return 0;auto Z=Result->GetObjectField(TEXT("zones"))->GetObjectField(FString::FromInt(Zone));
    FString Field=MapMode==TEXT("gap")?(HeatEnergy?TEXT("unserved_kwh"):TEXT("unserved_requests")):(HeatEnergy?TEXT("demand_kwh"):TEXT("arrivals"));
    const TArray<TSharedPtr<FJsonValue>>* A=nullptr;if(!Z->TryGetArrayField(Field,A))return 0;
    int N=HeatDaily?48:2,Start=(int)(Minute/(N*30))*N;float Value=0;
    for(int I=Start;I<Start+N&&I<A->Num();I++)Value+=(*A)[I]->AsNumber();return Value;
}
float ALabWorld::HeatMaximum(bool RequestsOnly) const {
    if(!Result)return 1;float Maximum=.001;int N=HeatDaily?48:2;
    // Fixed over the entire representative week, so the same colour has one value across hours/days.
    for(const auto& Z:Result->GetObjectField(TEXT("zones"))->Values){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
        if(!Z.Value->AsObject()->TryGetArrayField(HeatEnergy&&!RequestsOnly?TEXT("demand_kwh"):TEXT("arrivals"),A))continue;
        for(int I=0;I<A->Num();I+=N){float V=0;for(int J=I;J<I+N&&J<A->Num();J++)V+=(*A)[J]->AsNumber();Maximum=FMath::Max(Maximum,V);}}
    return Maximum;
}
void ALabWorld::UpdateZoneColors() {
    if(!Result||!Scene)return;
    const float Max=HeatMaximum();
    for(const auto& V:Scene->GetArrayField(TEXT("zones"))){auto Z=V->AsObject();int Id=Z->GetIntegerField(TEXT("id")),R=Z->GetIntegerField(TEXT("region"));
        FLinearColor Color=RegionColor(R)*.09f+FLinearColor(.009,.014,.023,0);
        if(MapMode==TEXT("region")&&(SelectionKind==TEXT("region")||SelectionKind==TEXT("cell"))){
            const bool SelectedZone=SelectionKind==TEXT("cell")?Cell==Id:Region==R;
            Color*=SelectedZone?1.65f:.66f;
        }
        if(MapMode!=TEXT("region")){
            float T=FMath::Clamp(HeatValue(Id)/Max,0.f,1.f);
            const auto Low=FLinearColor::FromSRGBColor(FColor(51,81,96)),Mid=FLinearColor::FromSRGBColor(FColor(239,178,65)),High=FLinearColor::FromSRGBColor(FColor(211,53,56));
            Color=T<.5?FMath::Lerp(Low,Mid,T*2):FMath::Lerp(Mid,High,T*2-1);
        }
        if(auto* M=ZoneMaterials.Find(Id))if(*M)(*M)->SetVectorParameterValue(TEXT("Tint"),Color);
    }
}
FVector ALabWorld::SitePosition(const FString& Id) const {const FVector* P=SiteLocations.Find(Id);return P?*P:FVector::ZeroVector;}
FVector ALabWorld::BusPosition() const {return Bus?Bus->GetComponentLocation():FVector::ZeroVector;}
bool ALabWorld::BusIsVisible() const {return !Moscow && Bus && Bus->IsVisible();}
bool ALabWorld::SiteOperational(const FString& Id) const {
    if(!Result)return false;const auto A=Result->GetObjectField(TEXT("sites"))->GetObjectField(Id)->GetObjectField(TEXT("assets"));
    return A->GetBoolField(TEXT("active"))&&A->GetBoolField(TEXT("grid_ready"));
}
float ALabWorld::SelectionPulse() const {return .5f+.5f*FMath::Sin(VisualClock*(2.f*PI/3.f));}
void ALabWorld::UpdateSelectionVisuals(){
    if(!Result)return;
    const float Pulse=SelectionPulse();
    const FLinearColor Highlight=FLinearColor::FromSRGBColor(FColor(57,224,255));
    for(const auto& V:Scene->GetArrayField(TEXT("zones"))){auto Z=V->AsObject();int Id=Z->GetIntegerField(TEXT("id")),R=Z->GetIntegerField(TEXT("region"));
        const bool Chosen=MapMode==TEXT("region")&&(SelectionKind==TEXT("cell")?Cell==Id:SelectionKind==TEXT("region")&&Region==R);
        if(auto* M=ZoneMaterials.Find(Id))if(*M){
            (*M)->SetScalarParameterValue(TEXT("Glow"),Chosen?.14f:.04f);
            if(Chosen){FLinearColor Base=RegionColor(R)*.09f+FLinearColor(.009,.014,.023,0);(*M)->SetVectorParameterValue(TEXT("Tint"),Base*1.25f+Highlight*.025f);}
        }
    }
    for(const auto& P:SiteAccentMaterials){
        const bool SelectedSite=SelectionKind==TEXT("site")&&Selected==P.Key;
        const FLinearColor State=SiteColor(P.Key);
        for(auto* M:P.Value)if(M){M->SetVectorParameterValue(TEXT("Tint"),SelectedSite?FMath::Lerp(State,Highlight,.15f):State);M->SetScalarParameterValue(TEXT("Glow"),SelectedSite?.28f:.12f);}
    }
    if(BusSelectionFrame){BusSelectionFrame->SetVisibility(SelectionKind==TEXT("bus"));
        if(auto* M=Cast<UMaterialInstanceDynamic>(BusSelectionFrame->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Glow"),.2f);
    }
    for(auto* Edge:BusSelectionEdges)if(Edge){Edge->SetVisibility(SelectionKind==TEXT("bus"));if(auto* M=Cast<UMaterialInstanceDynamic>(Edge->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Glow"),.2f);}
}
FString ALabWorld::ConstructionSummary(const FString& Id) const {
    FString Out;int Year=2026;
    for(const FString N:{TEXT("root"),TEXT("y27"),TEXT("y28")}){
        const auto* Annual=YearAssets.Find(N);if(!Annual){Year++;continue;}
        auto S=(*Annual)->GetObjectField(Id);auto A=S->GetObjectField(TEXT("assets"));auto G=A->GetObjectField(TEXT("guns"));
        Out+=FString::Printf(TEXT("%d  %s\n慢 / 快充 %.0f / %.0f 把  ·  接电 %.0f kW\n\n"),Year,*S->GetStringField(TEXT("construction_state")),G->GetNumberField(TEXT("slow")),G->GetNumberField(TEXT("fast")),A->GetNumberField(TEXT("grid_capacity")));
        Year++;
    }
    return Out.TrimEnd();
}
float ALabWorld::FeederLoad(const FString& Id) const {
    return SeriesValue(ObjectField(ObjectField(Result,TEXT("feeders")),Id),TEXT("load_kw"),Minute);
}
float ALabWorld::FeederCapacity(const FString& Id) const {
    const auto Feeder=ObjectField(ObjectField(Result,TEXT("feeders")),Id);double Capacity=0;
    return Feeder&&Feeder->TryGetNumberField(TEXT("capacity_kw"),Capacity)?Capacity:0;
}
FString ALabWorld::SiteState(const FString& Id) const {
    if(!Result)return TEXT("加载中");
    if(Moscow&&Sample(Id,TEXT("fault"))>.5f)return TEXT("故障暂停");
    auto S=Result->GetObjectField(TEXT("sites"))->GetObjectField(Id);auto A=S->GetObjectField(TEXT("assets"));
    if(!A->GetBoolField(TEXT("grid_ready")) || !A->GetBoolField(TEXT("active")))return S->GetStringField(TEXT("construction_state"));
    FString ClosedSite;Result->GetObjectField(TEXT("parameters"))->TryGetStringField(TEXT("closed"),ClosedSite);
    if(ClosedSite==Id)return TEXT("暂停新请求");
    if(Sample(Id,TEXT("waiting"))>.001)return TEXT("排队中");
    if(Sample(Id,TEXT("ev"))>.01)return TEXT("正在充电");
    if(Sample(Id,TEXT("public_occupied"))>.001)return TEXT("充毕仍占位");
    if(A->GetObjectField(TEXT("guns"))->GetNumberField(TEXT("slow"))+A->GetObjectField(TEXT("guns"))->GetNumberField(TEXT("fast"))<.1)return TEXT("无可用枪位");
    return TEXT("空闲可用");
}
FLinearColor ALabWorld::SiteColor(const FString& Id) const {
    const FString State=SiteState(Id);
    if(State==TEXT("暂停新请求"))return FLinearColor::FromSRGBColor(FColor(248,109,105));
    if(State==TEXT("排队中"))return FLinearColor::FromSRGBColor(FColor(247,177,77));
    if(State==TEXT("正在充电"))return FLinearColor::FromSRGBColor(FColor(48,223,173));
    if(State==TEXT("空闲可用"))return FLinearColor::FromSRGBColor(FColor(94,177,241));
    if(State==TEXT("充毕仍占位"))return FLinearColor::FromSRGBColor(FColor(186,161,244));
    return FLinearColor::FromSRGBColor(FColor(156,171,181));
}
FString ALabWorld::Description() const {
    if(Moscow)return TEXT("莫斯科199站原方案；需求/SOC为合成情景。\n站内与全网共用事件；道路OSM，OD车流连线仅示意。");
    return TEXT("真实 OSM 道路/建筑；需求、站网、电气连接均为实验情景。\n车辆图标仅示流量，等效占枪量不是实测逐枪状态。");
}
ALabGameMode::ALabGameMode() { HUDClass=ALabHUD::StaticClass();DefaultPawnClass=nullptr; }
void ALabGameMode::BeginPlay() { Super::BeginPlay();GetWorld()->SpawnActor<ALabWorld>(); }

FString ALabWorld::ScenarioLabel()const{
    if(Plan==TEXT("baseline"))return TEXT("基准运行");
    if(Plan==TEXT("peak_fixed"))return TEXT("高峰 · 原站");
    if(Plan==TEXT("peak_balanced"))return TEXT("高峰 · 邻站引导");
    if(Plan==TEXT("outage"))return TEXT("故障 · 邻站引导");
    return Plan;
}
void ALabWorld::UpdateMoscowValues(){
    MoscowValues.Reset();if(!Result)return;
    for(const auto& Pair:Result->GetObjectField(TEXT("station_pack"))->GetObjectField(TEXT("stations"))->Values){
        auto& Values=MoscowValues.FindOrAdd(Pair.Key);auto Station=Pair.Value->AsObject();
        Values.Add(TEXT("ev"),0);Values.Add(TEXT("waiting"),0);Values.Add(TEXT("public_occupied"),0);Values.Add(TEXT("fault"),0);
        for(const auto& V:Station->GetArrayField(TEXT("vehicles"))){auto C=V->AsObject();
            Values[TEXT("ev")]+=LabVehiclePower(C,Minute);
            if(Minute>=C->GetNumberField(TEXT("arrival_min"))&&Minute<C->GetNumberField(TEXT("enter_min")))Values[TEXT("waiting")]++;
            if(!LabVehicleUnserved(C)&&Minute>=C->GetNumberField(TEXT("enter_min"))&&Minute<C->GetNumberField(TEXT("leave_min")))Values[TEXT("public_occupied")]++;
        }
        Values.Add(TEXT("grid"),Values[TEXT("ev")]/.96f+2);
        for(const auto& E:Station->GetArrayField(TEXT("faults"))){auto Event=E->AsObject();if(Event->GetNumberField(TEXT("time"))<=Minute)Values[TEXT("fault")]=Event->GetStringField(TEXT("kind"))==TEXT("fault")?1:0;}
    }
}
