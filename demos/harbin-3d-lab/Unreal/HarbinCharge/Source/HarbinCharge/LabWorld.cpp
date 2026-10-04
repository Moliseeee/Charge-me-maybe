#include "LabWorld.h"
#include "GameFramework/GameUserSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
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
    auto* Mesh=NewObject<UStaticMeshComponent>(this,*Name); Mesh->SetupAttachment(RootComponent);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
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
    BuildScene();
    auto* PC=GetWorld()->GetFirstPlayerController();
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetViewTarget(this); PC->bShowMouseCursor=true;
    PC->bEnableClickEvents=true;
    FInputModeGameAndUI InputMode;
    InputMode.SetHideCursorDuringCapture(false);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(InputMode);
    Result=Load(DataDir/TEXT("replay_joint_y28.json")); if(Result) AcceptResult(Result);
    Token=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    int32 Port=8766;FParse::Value(FCommandLine::Get(),TEXT("LabPort="),Port);
    Endpoint=FString::Printf(TEXT("http://127.0.0.1:%d"),Port);
    FString BackendPath=FPaths::ConvertRelativePathToFull(DataDir/TEXT("../dist/HarbinRuntime/HarbinRuntime.exe"));
    if(!FPaths::FileExists(BackendPath))
        BackendPath=FPaths::ConvertRelativePathToFull(DataDir/TEXT("../HarbinRuntime.exe"));
    FParse::Value(FCommandLine::Get(),TEXT("LabBackend="),BackendPath);
    if(FPaths::FileExists(BackendPath)) {
        FString Args=FString::Printf(TEXT("--port %d --token %s"),Port,*Token);
        Backend=FPlatformProcess::CreateProc(*BackendPath,*Args,true,true,true,nullptr,0,nullptr,nullptr);
        Status=Backend.IsValid()?TEXT("离线回放已就绪，计算服务正在启动"):TEXT("计算服务未启动；回放仍可使用");
    } else Status=TEXT("离线回放模式：尚未找到本地计算程序");
    UpdateCamera();
    Playing=FParse::Param(FCommandLine::Get(),TEXT("LabAutoplay"));
    UE_LOG(LogTemp,Display,TEXT("Harbin scene ready: %d cells, %d buildings, %d sites"),Scene->GetArrayField(TEXT("zones")).Num(),Scene->GetArrayField(TEXT("buildings")).Num(),StationMarkers.Num());
}
void ALabWorld::EndPlay(const EEndPlayReason::Type Reason) {
    if(Backend.IsValid()) { FPlatformProcess::TerminateProc(Backend,true); FPlatformProcess::CloseProc(Backend); }
    Super::EndPlay(Reason);
}
void ALabWorld::BuildScene() {
    auto* Ground=Box(TEXT("Base"),FVector(0,0,-600),FVector(8000,8000,10),FLinearColor(.008,.013,.023));
    for(const auto& Value:Scene->GetArrayField(TEXT("zones"))) {
        auto Z=Value->AsObject(); auto P=Points(Z->GetArrayField(TEXT("polygon")));
        FBox Bounds(P); const auto Color=RegionColor(Z->GetIntegerField(TEXT("region")))*.65f+FLinearColor(.055,.07,.07,0);
        auto* Floor=Box(FString::Printf(TEXT("Cell_%d"),Z->GetIntegerField(TEXT("id"))),Bounds.GetCenter()+FVector(0,0,5),FVector(Bounds.GetSize().X/100-1,Bounds.GetSize().Y/100-1,.1),Color);
        ZoneMaterials.Add(Z->GetIntegerField(TEXT("id")),Cast<UMaterialInstanceDynamic>(Floor->GetMaterial(0)));
    }
    auto* Roads=Instances(TEXT("Roads"),FLinearColor(.065,.087,.105));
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
    }
    for(const auto& Pair:Scene->GetObjectField(TEXT("routes"))->Values) Routes.Add(Pair.Key,Points(Pair.Value->AsObject()->GetArrayField(TEXT("points")),120));
    BusRoute=Points(Scene->GetObjectField(TEXT("bus_route"))->GetArrayField(TEXT("points")),190);
    Cars=Instances(TEXT("Aggregate flow glyphs"),FLinearColor(.05,.73,.57));
    Cars->SetCastShadow(false);
    BuildBus();
    auto Case=Load(DataDir/TEXT("case.json"));
    if(Case) {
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
    auto* Sky=GetWorld()->SpawnActor<ASkyLight>(); Sky->GetLightComponent()->SetIntensity(.35);
    Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable); Sky->GetLightComponent()->RecaptureSky();
}

void ALabWorld::BuildBus() {
    // A metre-scale, multi-part city bus; the root has no geometry or nonuniform scale.
    Bus=NewObject<UStaticMeshComponent>(this,TEXT("BusRoot"));Bus->SetupAttachment(RootComponent);
    Bus->SetMobility(EComponentMobility::Movable);Bus->RegisterComponent();AddInstanceComponent(Bus);
    auto Part=[&](const FString& Name,FVector P,FVector S,FLinearColor C){
        auto* M=Box(TEXT("Bus_")+Name,FVector::ZeroVector,S,C);M->SetMobility(EComponentMobility::Movable);
        M->AttachToComponent(Bus,FAttachmentTransformRules::KeepRelativeTransform);M->SetRelativeLocation(P);BusParts.Add(M);return M;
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
    UpdateState();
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
void ALabWorld::SetMinute(float Value) { Minute=FMath::Clamp(Value,0.f,10079.99f); UpdateState(); }
float ALabWorld::Sample(const FString& Site,const FString& Field) const {
    if(!Result) return 0;
    const auto& A=Result->GetObjectField(TEXT("sites"))->GetObjectField(Site)->GetArrayField(Field);
    int32 H=FMath::Clamp((int32)(Minute/30),0,A.Num()-1); return A[H]->AsNumber();
}
void ALabWorld::SelectSite(const FString& Id) {
    if(!SiteLocations.Contains(Id)) return; FollowBus=false;Selected=Id; Region=Cell=-1;SelectionKind=TEXT("site"); Focus=SiteLocations[Id]; Distance=52000;
    DetailTab=SiteOperational(Id)?TEXT("flow"):TEXT("build");UpdateZoneColors();UpdateCamera();
}
void ALabWorld::Action(const FString& Key) {
    UE_LOG(LogTemp,Display,TEXT("Harbin action: %s"),*Key);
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
    if(Key==TEXT("overview")) { FollowBus=false;Focus=FVector(0,0,0); Distance=760000;Pitch=64;Yaw=90; Region=Cell=-1;SelectionKind=TEXT("overview");DetailTab=TEXT("flow");UpdateZoneColors(); UpdateCamera(); return; }
    if(Key.StartsWith(TEXT("map:"))) {MapMode=Key.Mid(4);UpdateZoneColors();return;}
    if(Key.StartsWith(TEXT("detail:"))) {DetailTab=Key.Mid(7);return;}
    if(Key==TEXT("heat-hour")||Key==TEXT("heat-day")) {HeatDaily=Key==TEXT("heat-day");FlowSlot=-1;UpdateState();return;}
    if(Key==TEXT("heat-count")||Key==TEXT("heat-energy")) {HeatEnergy=Key==TEXT("heat-energy");UpdateZoneColors();return;}
    if(Key==TEXT("bus")) {FollowBus=true;SelectionKind=TEXT("bus");Cell=Region=-1;Distance=4800;Pitch=64;UpdateState();Focus=BusPosition();Yaw=Bus->GetComponentRotation().Yaw+55;return;}
    if(Key==TEXT("grid")) { GridVisible=!GridVisible; return; }
    if(Key==TEXT("traffic")) {TrafficVisible=!TrafficVisible;return;}
    if(Key==TEXT("boundaries")) {BoundariesVisible=!BoundariesVisible;return;}
    if(Key==TEXT("experiment")) {ExperimentOpen=!ExperimentOpen;return;}
    if(Key==TEXT("tour")) { Touring=!Touring; TourTime=0; return; }
    if(Key.StartsWith(TEXT("site:"))) { SelectSite(Key.Mid(5)); return; }
    if(Key.StartsWith(TEXT("region:"))) { FollowBus=false;Pitch=64;Region=FCString::Atoi(*Key.Mid(7)); Cell=-1; SelectionKind=TEXT("region"); FVector Sum(0); int N=0;
        for(const auto& V:Scene->GetArrayField(TEXT("zones"))) {auto Z=V->AsObject(); if(Z->GetIntegerField(TEXT("region"))==Region) {Sum+=Point(Z->GetField<EJson::Array>(TEXT("centre")));N++;}}
        if(N){Focus=Sum/N;Distance=530000;DetailTab=TEXT("flow");UpdateZoneColors();UpdateCamera();} return; }
    if(Key.StartsWith(TEXT("cell:"))) { FollowBus=false;Cell=FCString::Atoi(*Key.Mid(5));SelectionKind=TEXT("cell");
        for(const auto& V:Scene->GetArrayField(TEXT("zones"))) {auto Z=V->AsObject(); if(Z->GetIntegerField(TEXT("id"))==Cell) {Region=Z->GetIntegerField(TEXT("region"));Focus=Point(Z->GetField<EJson::Array>(TEXT("centre")));Distance=135000;DetailTab=TEXT("flow");UpdateZoneColors();UpdateCamera();}} return; }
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
void ALabWorld::DragMap(FVector2D FromViewport,FVector2D ToViewport){
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return;
    auto GroundPoint=[&](FVector2D P,FVector& Out){FVector O,D;if(!PC->DeprojectScreenPositionToWorld(P.X,P.Y,O,D)||FMath::Abs(D.Z)<.04f)return false;float T=-O.Z/D.Z;if(T<0)return false;Out=O+D*T;return true;};
    FVector A,B;if(!GroundPoint(FromViewport,A)||!GroundPoint(ToViewport,B))return;
    // Dragging works in the camera's current ground plane, independent of yaw and zoom.
    Focus=RenderFocus+(A-B);RenderFocus=Focus;Distance=RenderDistance;Yaw=RenderYaw;Pitch=RenderPitch;FollowBus=false;UpdateCamera();
}
void ALabWorld::UpdateFlowWindow() {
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
    if(Playing&&!Busy)FlowClock+=Dt;
    if(FollowBus)Focus=BusPosition();
    RenderFocus=FMath::VInterpTo(RenderFocus,Focus,Dt,5.f);
    RenderDistance=FMath::FInterpTo(RenderDistance,Distance,Dt,5.f);
    RenderYaw=FMath::FixedTurn(RenderYaw,Yaw,FMath::Abs(FMath::FindDeltaAngleDegrees(RenderYaw,Yaw))*FMath::Min(1.f,Dt*5.f));
    RenderPitch=FMath::FInterpTo(RenderPitch,Pitch,Dt,5.f);
    UpdateSelectionVisuals();
    UpdateCamera();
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
                    Status=TEXT("协调车流回放 · 本地计算服务就绪");
                    UE_LOG(LogTemp,Display,TEXT("Harbin local computation service ready"));
                }
            });
        }
    }
    auto* PC=GetWorld()->GetFirstPlayerController(); float MX,MY;
    // F11 / Alt+Enter are handled once by GameViewportClient, before PlayerController input.
    if(IsMapPointer()) {
        if(PC->IsInputKeyDown(EKeys::RightMouseButton)) { PC->GetInputMouseDelta(MX,MY); Yaw+=MX*.25;Pitch=FMath::Clamp(Pitch+MY*.2f,20.f,85.f); }
        if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Distance=FMath::Max(6500.f,Distance*.85f);
        if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Distance=FMath::Min(1100000.f,Distance/.85f);
    }
    FVector Pan(0); if(PC->IsInputKeyDown(EKeys::W))Pan.X+=1;if(PC->IsInputKeyDown(EKeys::S))Pan.X-=1;
    if(PC->IsInputKeyDown(EKeys::D))Pan.Y+=1;if(PC->IsInputKeyDown(EKeys::A))Pan.Y-=1;
    if(!Pan.IsZero()){Focus+=Pan*Distance*.3f*Dt;UpdateCamera();}
    if(Playing && !Busy) {Minute=FMath::Fmod(Minute+Dt*Speed,10080.f);UpdateState();}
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
        if(Step==2){Plan=TEXT("energy");Node=TEXT("root");RequestReplay();SelectSite(TEXT("s5"));}
        if(Step==3){Plan=TEXT("energy");Node=TEXT("y28");RequestReplay();SelectSite(TEXT("s5"));SetMinute(2010);Playing=true;}
    }}
}
void ALabWorld::SaveVisualEvidence(const FString& Name) {
    const FString Folder=FPaths::ProjectSavedDir()/TEXT("VisualQA");IFileManager::Get().MakeDirectory(*Folder,true);
    auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("view"),Name);J->SetStringField(TEXT("plan"),Plan);J->SetStringField(TEXT("node"),Node);
    J->SetNumberField(TEXT("minute"),Minute);J->SetStringField(TEXT("mode"),Result->GetStringField(TEXT("mode")));
    J->SetStringField(TEXT("map_mode"),MapMode);J->SetBoolField(TEXT("daily"),HeatDaily);J->SetBoolField(TEXT("kwh"),HeatEnergy);J->SetNumberField(TEXT("heat_max"),HeatMaximum());
    J->SetStringField(TEXT("selection_kind"),SelectionKind);J->SetStringField(TEXT("selected_site"),Selected);J->SetNumberField(TEXT("selected_region"),Region);J->SetNumberField(TEXT("selected_cell"),Cell);
    J->SetStringField(TEXT("detail_tab"),DetailTab);J->SetNumberField(TEXT("pulse"),SelectionPulse());J->SetNumberField(TEXT("flow_clock"),FlowClock);
    J->SetNumberField(TEXT("traffic_pulse"),TrafficPulse());
    TArray<TSharedPtr<FJsonValue>> Heat;for(int I=0;I<12;I++)Heat.Add(MakeShared<FJsonValueNumber>(HeatValue(I)));J->SetArrayField(TEXT("heat_values"),Heat);
    TArray<TSharedPtr<FJsonValue>> Flows;
    for(const auto&F:VisibleFlows){auto V=MakeShared<FJsonObject>();V->SetStringField(TEXT("route"),F.Route);V->SetNumberField(TEXT("amount"),F.Amount);Flows.Add(MakeShared<FJsonValueObject>(V));}
    J->SetArrayField(TEXT("map_flows"),Flows);
    if(LayoutEvidence)J->SetObjectField(TEXT("layout"),LayoutEvidence);
    auto Stations=MakeShared<FJsonObject>();for(const auto&Pair:SiteLocations){auto V=MakeShared<FJsonObject>();V->SetStringField(TEXT("state"),SiteState(Pair.Key));for(const FString Field:{TEXT("ev"),TEXT("grid"),TEXT("waiting"),TEXT("soc"),TEXT("pv")})V->SetNumberField(Field,Sample(Pair.Key,Field));Stations->SetObjectField(Pair.Key,V);}J->SetObjectField(TEXT("stations"),Stations);
    auto Grid=MakeShared<FJsonObject>();for(const auto&Pair:FeederHubs){auto V=MakeShared<FJsonObject>();V->SetNumberField(TEXT("load"),FeederLoad(Pair.Key));V->SetNumberField(TEXT("capacity"),FeederCapacity(Pair.Key));Grid->SetObjectField(Pair.Key,V);}J->SetObjectField(TEXT("feeders"),Grid);
    FString Text;FJsonSerializer::Serialize(J,TJsonWriterFactory<>::Create(&Text));FFileHelper::SaveStringToFile(Text,*(Folder/(Name+TEXT(".json"))));
    FScreenshotRequest::RequestScreenshot(Folder/(Name+TEXT(".png")),true,false);
    UE_LOG(LogTemp,Display,TEXT("Harbin visual evidence saved: %s"),*Name);
}
bool ALabWorld::IsMapPointer() const {
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return false;
    int W=0,H=0;float X=0,Y=0;PC->GetViewportSize(W,H);PC->GetMousePosition(X,Y);
    if(W<=0||H<=0)return false;X/=W;Y/=H;
    return X>MapPointerNormalized.X&&X<MapPointerNormalized.Z&&Y>MapPointerNormalized.Y&&Y<MapPointerNormalized.W;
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
bool ALabWorld::BusIsVisible() const {return Bus && Bus->IsVisible();}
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
            (*M)->SetScalarParameterValue(TEXT("Glow"),Chosen?.10f+.6f*Pulse:.18f);
            if(Chosen){FLinearColor Base=RegionColor(R)*.09f+FLinearColor(.009,.014,.023,0);(*M)->SetVectorParameterValue(TEXT("Tint"),Base*1.25f+Highlight*(.008f+.16f*Pulse));}
        }
    }
    for(const auto& P:SiteAccentMaterials){
        const bool SelectedSite=SelectionKind==TEXT("site")&&Selected==P.Key;
        const FLinearColor State=SiteColor(P.Key);
        for(auto* M:P.Value)if(M){M->SetVectorParameterValue(TEXT("Tint"),SelectedSite?FMath::Lerp(State,Highlight,Pulse*.35f):State);M->SetScalarParameterValue(TEXT("Glow"),SelectedSite?.25f+Pulse*3.5f:.55f);}
    }
    if(BusSelectionFrame){BusSelectionFrame->SetVisibility(SelectionKind==TEXT("bus"));
        if(auto* M=Cast<UMaterialInstanceDynamic>(BusSelectionFrame->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Glow"),.7f+Pulse*.7f);
    }
    for(auto* Edge:BusSelectionEdges)if(Edge){Edge->SetVisibility(SelectionKind==TEXT("bus"));if(auto* M=Cast<UMaterialInstanceDynamic>(Edge->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Glow"),.2f+Pulse*3.5f);}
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
    if(!Result)return 0;const auto& A=Result->GetObjectField(TEXT("feeders"))->GetObjectField(Id)->GetArrayField(TEXT("load_kw"));
    return A[FMath::Clamp((int32)(Minute/30),0,A.Num()-1)]->AsNumber();
}
float ALabWorld::FeederCapacity(const FString& Id) const {
    return Result?Result->GetObjectField(TEXT("feeders"))->GetObjectField(Id)->GetNumberField(TEXT("capacity_kw")):1;
}
FString ALabWorld::SiteState(const FString& Id) const {
    if(!Result)return TEXT("加载中");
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
    return TEXT("真实 OSM 道路/建筑；需求、站网、电气连接均为实验情景。\n车辆图标仅示流量，等效占枪量不是实测逐枪状态。");
}
ALabGameMode::ALabGameMode() { HUDClass=ALabHUD::StaticClass();DefaultPawnClass=nullptr; }
void ALabGameMode::BeginPlay() { Super::BeginPlay();GetWorld()->SpawnActor<ALabWorld>(); }
