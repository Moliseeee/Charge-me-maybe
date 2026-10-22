#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformProcess.h"
#include "LabWorld.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UCameraComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class UPrimitiveComponent;
class UFont;
class SWidget;
class UProceduralMeshComponent;
class ALabStationInterior;
struct FLabInteriorMarker;

struct FLabMapFlow {
    FString Route, Site;
    int32 Origin=0, Region=0;
    float Amount=0, Strength=0;
};

struct FLabPlanningCell {
    int32 Id=0,Region=0,Bucket=0,Instance=0;
    FVector Position;
    float Demand=0,Rank=0,Heat=0;
};
struct FLabPlanningRegion {
    FVector Centre;
    int32 Count=0;
    double Demand=0;
    bool Isolated=false;
    TArray<TArray<FVector>> Rings;
};
struct FLabChainCandidate {
    FString Uid;
    FVector Position;
    int32 Station=-1,Grid=0;
    bool Eligible=false,Screened=false,Active=false;
};
struct FLabChainStation {
    FString Id,Uid,Label,Grid;
    FVector Position;
    int32 Candidate=0,Units=0,Ports=0;
    double Allocated=0,Capacity=0,AllowedMVA=0;
};
struct FLabChainEdge { int32 Cell=0,Dest=0; double Amount=0,Travel=0; };
struct FLabFivePose { FVector Focus=FVector::ZeroVector; float Distance=16000000,Yaw=90,Pitch=64; };
struct FLabVisualGrid {
    FString Name,Status;
    FVector Position=FVector::ZeroVector;
    double Allowed=0,Used=0;
    TArray<int32> Stations;
};

UCLASS()
class HARBINCHARGE_API ALabWorld : public AActor {
    GENERATED_BODY()
public:
    ALabWorld();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void Action(const FString& Key);
    void SelectSite(const FString& Id);
    void OpenStation(const FString& Id);
    void EnterStation();
    void ExitStation();
    FString PlacementLabel() const;
    FVector DisplaySitePosition() const;
    FString InteriorBayState(const FString& Id) const;
    FString InteriorVehicleState(const FString& Id) const;
    float InteriorMetric(const FString& Field) const;
    TArray<FLabInteriorMarker> InteriorObjectMarkers() const;
    void PickStationDetailAt(FVector2D ViewportPosition);
    void RequestReplay();
    void RequestExperiment();
    void SetMinute(float Value);
    void DragMap(FVector2D FromViewport,FVector2D ToViewport);
    float Sample(const FString& Site,const FString& Field) const;
    bool Moscow=false;
    float Horizon() const { return Moscow?1800.f:10080.f; }
    FString ScenarioLabel() const;
    TMap<FString,TMap<FString,float>> MoscowValues;
    void UpdateMoscowValues();
    FString Description() const;
    FString SiteState(const FString& Id) const;
    FLinearColor SiteColor(const FString& Id) const;
    float FeederLoad(const FString& Id) const;
    float FeederCapacity(const FString& Id) const;
    FVector SitePosition(const FString& Id) const;
    const TMap<FString,TArray<FVector>>& MapRoutes() const { return Routes; }
    const TArray<FVector>& MapBusRoute() const { return BusRoute; }
    const TArray<FLabMapFlow>& MapFlows() const { return VisibleFlows; }
    const TMap<FString,FVector>& GridHubs() const { return FeederHubs; }
    const TMap<FString,FString>& SiteFeeders() const { return FeederBySite; }
    FVector BusPosition() const;
    bool BusIsVisible() const;
    bool SiteOperational(const FString& Id) const;
    float SelectionPulse() const;
    float SelectionPhase() const { return FMath::Fmod(VisualClock/3.f,1.f); }
    float TrafficPulse() const { return .5f+.5f*FMath::Sin((Moscow?FlowClock:VisualClock)*(2.f*PI/3.f)); }
    float FlowAnimationTime() const { return FlowClock; }
    FString ConstructionSummary(const FString& Id) const;
    float ViewDistance() const { return RenderDistance; }
    bool IsMapPointer() const;
    FVector4 MapPointerNormalized=FVector4(0,0,0,0);
    TSharedPtr<FJsonObject> LayoutEvidence;
    TSharedPtr<FJsonObject> UIClickEvidence;
    TSharedPtr<FJsonObject> UIHoverEvidence;
    TSharedPtr<FJsonObject> UIDragEvidence;
    TSharedPtr<FJsonObject> PickEvidence;
    FString LastAction,LastStationOpen;
    bool PlanningView=false,PlanningRunning=false,PlanningLocal=false;
    float PlanningProgress=0,PlanningDirection=1;
    int32 PlanningSelected=-1;
    TArray<FLabPlanningCell> PlanningCells;
    TArray<FLabPlanningRegion> PlanningRegions;
    TArray<TPair<int32,int32>> PlanningTree,PlanningCuts;
    double PlanningTotal=0;
    void LoadPlanning();
    void TickPlanning(float Dt);
    void PlanningAction(const FString& Key);
    void SetPlanningProgress(float Value);
    float PlanningCellProgress(const FLabPlanningCell& Cell)const;
    float PlanningReveal(const FLabPlanningCell& Cell)const;
    TSharedPtr<FJsonObject> PlanningEvidence()const;
    int32 ChainChapter=0,ChainCell=-1,ChainStation=-1,ChainCandidate=-1,ChainScenario=1,ChainHour=-1,ChainEdge=-1;
    bool ChainGuide=false,ChainShowAllCandidates=false,ChainPickCells=false;
    TSharedPtr<FJsonObject> ChainData;
    TArray<FLabChainCandidate> ChainCandidates;
    TArray<FLabChainStation> ChainStations;
    TArray<FLabChainEdge> ChainReach,ChainFixed,ChainAllocation;
    TArray<double> ChainAllocated,ChainUnassigned;
    void LoadChain();
    void ChainAction(const FString& Key);
    void TickChain(float Dt);
    bool ChainInScope(int32 CellIndex)const;
    float ChainReveal(int32 CellIndex,float Rank)const;
    TSharedPtr<FJsonObject> ChainEvidence()const;
    bool FiveMode=false,FiveRunning=false;
    int32 FiveStep=0,FiveSource=0,FiveHero=0,FiveRegion=0,FiveEquipment=0;
    float FiveTime=0,FiveApproach=2,FiveDuration=25;
    TSharedPtr<FJsonObject> FiveStory;
    TArray<int32> FiveChoices,FiveBackground,FiveEdges,FiveSourceEdges;
    TMap<int32,double> FiveGathered;
    void LoadFiveStory();
    void PlayFive(int32 Step);
    void TickFive(float Dt);
    TSharedPtr<FJsonObject> FiveEvidence()const;
    FVector FiveCurve(FVector A,FVector B,float U)const;
    bool ExploreMode=false,ExploreInspect=false,ExploreReturning=false;
    int32 ExploreCell=-1,ExploreRegion=-1,ExploreCandidate=-1,ExploreStation=-1,ExploreEdge=-1;
    FString ExploreKind,ExploreObject,ExploreHover;
    float ExploreClock=0,ExploreOpClock=0,ExploreTransition=0,ExploreChange=0;
    TArray<int32> ExploreReachable,ExploreChosen,ExploreVisibleEdges;
    TArray<float> ExploreTravel;
    TSharedPtr<FJsonObject> ExploreOperation;
    TSharedPtr<FJsonObject> ExploreContext;
    void LoadExplore();void TickExplore(float Dt);void ExploreAction(const FString& Key);
    void ExploreSource(int32 Index);void ExploreEnter(int32 Index);
    FString ExploreHeading()const;FString ExploreDescription()const;FString ExploreBasis()const;
    TArray<TPair<FString,FString>> ExploreRows()const;
    float ExploreFraction()const;
    TSharedPtr<FJsonObject> ExploreEvidence()const;
    bool VisualStory=false;
    int32 VisualGrid=-1;
    TArray<FLabVisualGrid> VisualGrids;
    TArray<int32> VisualGridScope,VisualRejected;
    float VisualLength(int32 Step)const;
    int32 VisualUnits(int32 Station)const;
    double VisualGridUse(int32 GridIndex)const;
    FVector VisualGridPosition(int32 GridIndex)const;
    void LoadVisualStory();void TickVisualStory(float Dt);void VisualAction(const FString& Key);
    TSharedPtr<FJsonObject> VisualEvidence()const;
    const TCHAR* BuildId() const { return Moscow?(VisualStory?TEXT("moscow-restored-20261022"):ExploreMode?TEXT("moscow-interactive-20261022"):FiveMode?TEXT("moscow-five-20261022"):TEXT("moscow-chain-20261022")):TEXT("harbin-energyfix-20261016"); }
    float WindowSum(const FString& Site,const FString& Field) const;
    float HeatValue(int32 Zone) const;
    float HeatMaximum(bool RequestsOnly=false) const;
    FString WindowLabel() const;
    FString MapMode=TEXT("region"),DetailTab=TEXT("flow"),BusState=TEXT("停场");
    bool HeatDaily=false,HeatEnergy=false,FollowBus=false;
    TSharedPtr<FJsonObject> Scene, Result, Catalog;
    FString Plan=TEXT("joint"),Node=TEXT("y28"),Selected=TEXT("s0"),Status,SelectionKind=TEXT("overview");
    FString Closed,Job;
    float Minute=9*60+43,Speed=12,Multiplier=1;
    bool Playing=false,PV=true,ESS=true,Busy=false,GridVisible=true,Touring=false;
    bool TrafficVisible=true,BoundariesVisible=true,ExperimentOpen=false;
    bool StationInterior=false,InteriorCanopy=false;
    FString InteriorSelection;
    TSharedPtr<FJsonObject> StationDetail;
    int32 Region=-1,Cell=-1;
    UPROPERTY() UCameraComponent* Camera;
private:
    UPROPERTY() UInstancedStaticMeshComponent* VisualGridLinks;
    UPROPERTY() UInstancedStaticMeshComponent* VisualGridRings;
    UPROPERTY() UInstancedStaticMeshComponent* VisualGridFill;
    UPROPERTY() UInstancedStaticMeshComponent* VisualGridBodies;
    UPROPERTY() UInstancedStaticMeshComponent* VisualCabinets;
    FLabFivePose VisualDistrict,VisualReach,VisualGather;
    int32 VisualCue=0,VisualQAAction=0,VisualFrames=0;
    float VisualWait=0;
    bool VisualFrozen=false;
    FString VisualQueued;
    FLabFivePose VisualPose()const;void VisualScope();void UpdateVisualGeometry();void TickVisualQA(float Dt);
    UPROPERTY() UProceduralMeshComponent* ExploreHeat;
    UPROPERTY() UMaterialInstanceDynamic* ExploreHeatMaterial;
    UPROPERTY() UProceduralMeshComponent* ExploreRegions;
    UPROPERTY() UMaterialInstanceDynamic* ExploreRegionMaterial;
    FLabFivePose ExploreWide,ExploreArea,ExploreReachPose,ExploreGatherPose,ExploreFrom,ExploreTarget;
    TArray<FLabFivePose> ExploreShots;
    FLabFivePose ExploreCurrent;
    TArray<int32> ExploreReachOffsets;
    TArray<FLabChainEdge> ExploreReachRecords;
    TSharedPtr<FJsonObject> ExploreReturn;
    int32 ExploreQACue=0,ExploreQAAction=0;
    float ExploreQAWait=0;
    bool ExploreQAFrozen=false;
    int32 ExploreRecordFrame=0;
    TArray<float> ExploreRecordTimes;
    FString ExploreQAQueued;
    void BuildExploreHeat();FLabFivePose ExplorePose()const;void ApplyExplorePose(const FLabFivePose& Pose);
    void TickExploreQA(float Dt);
    UPROPERTY() UInstancedStaticMeshComponent* FiveMarkers;
    UPROPERTY() UInstancedStaticMeshComponent* FiveParticles;
    UPROPERTY() UInstancedStaticMeshComponent* FiveLinks;
    UPROPERTY() TArray<UInstancedStaticMeshComponent*> FiveMembership;
    FLabFivePose FiveCity,FiveDistrict,FiveReachPose,FiveFrom;
    bool FivePrepared=false;
    float FiveLastHeat=-1,FiveLastMembership=-1,FiveQAWait=0;
    int32 FiveQAStep=-1,FiveQACue=0;
    bool FiveQACapturing=false;
    double FiveFrameMax=0,FiveFrameSum=0;
    int32 FiveFrames=0;
    void PrepareFiveInterior();
    FLabFivePose FivePose(float T)const;
    FLabFivePose FitFive(const TArray<FVector>& Points,float Yaw,float Pitch)const;
    UPROPERTY() TArray<UInstancedStaticMeshComponent*> PlanningHeat;
    UPROPERTY() UInstancedStaticMeshComponent* ChainCapacityMesh;
    float ChainQAElapsed=0;
    int32 ChainQAStage=0;
    TMap<UPrimitiveComponent*,bool> PlanningHidden;
    float PlanningLastProgress=-1,PlanningQAElapsed=0;
    int32 PlanningQAStage=0;
    UPROPERTY() ALabStationInterior* InteriorActor;
    UPROPERTY() UDirectionalLightComponent* InteriorFill;
    UPROPERTY() USkyLightComponent* AmbientSky;
    TSharedPtr<FJsonObject> StationPack;
    TSharedPtr<FJsonObject> StationPlacements,StationPlacement;
    FString StationPackKey;
    FString DetailedSite;
    TMap<FString,TArray<UStaticMeshComponent*>> CitySiteProxies;
    UPROPERTY() UInstancedStaticMeshComponent* CityRoads;
    UPROPERTY() UPrimitiveComponent* CityBuildings;
    bool CameraMoving=false;
    bool HasCityReturnPose=false;
    FString CameraMoveKind;
    float CameraMoveElapsed=0,CameraMoveDuration=1.8f;
    FVector MoveFromFocus;
    float MoveFromDistance=760000,MoveFromYaw=90,MoveFromPitch=64;
    void BeginCameraMove(const FString& Kind);
    void TakeCameraControl();
    void RestoreCitySite();
    void HideCitySite(const FString& Id);
    bool ConfigureInterior();
    float InteriorOverviewDistance(float CameraPitch,float CameraYaw)const;
    bool InteriorFollowVehicle=false;
    FVector CityFocus=FVector::ZeroVector;
    float CityDistance=760000,CityYaw=90,CityPitch=64;
    void LoadStationDetail();
    void RebuildInteriorMetrics();
    TMap<FString,FString> InteriorBayStates,InteriorVehicleStates;
    TMap<FString,float> InteriorMetrics;
    void PickStationDetail();
    void SaveStationEvidence(const FString& Name);
    float StationTestElapsed=0;
    int32 StationTestStage=0;
    float StationClickTestElapsed=0;
    int32 StationClickTestStage=0;
    float StationZoomTestElapsed=0;
    int32 StationZoomTestStage=0;
    float StationObjectTestElapsed=0;
    int32 StationObjectTestStage=0;
    float SidebarTestElapsed=0;
    int32 SidebarTestStage=0;
    int32 BackdropFrame=0;
    float MoscowTestElapsed=0;
    int32 MoscowTestStage=0;
    float RefinedTestElapsed=0;
    int32 RefinedTestStage=0;
    FString DataDir,Token,Endpoint;
    FProcHandle Backend;
    int32 RequestSerial=0,JobSerial=0;
    bool BackendReady=false;
    int32 HealthAttempts=0;
    float HealthTime=0;
    float PollTime=0,TourTime=0,Yaw=90,Pitch=64,Distance=760000;
    bool CaptureStarted=false;
    bool StartupWindowApplied=false;
    float CaptureElapsed=0;
    float VisualTestElapsed=0;
    int32 VisualTestStage=0;
    float LayoutTestElapsed=0;
    int32 LayoutTestStage=0;
    FVector Focus=FVector::ZeroVector;
    FVector RenderFocus=FVector::ZeroVector;
    float RenderDistance=760000,VisualClock=0,FlowClock=0,RenderYaw=90,RenderPitch=64;
    TMap<FString,TSharedPtr<FJsonObject>> YearAssets;
    FString AssetPlan;
    TMap<FString,TArray<UStaticMeshComponent*>> SiteStructures;
    TMap<FString,TArray<UMaterialInstanceDynamic*>> SiteAccentMaterials;
    UPROPERTY() TArray<UStaticMeshComponent*> BusParts;
    UPROPERTY() UStaticMeshComponent* BusSelectionFrame;
    UPROPERTY() TArray<UStaticMeshComponent*> BusSelectionEdges;
    void UpdateSelectionVisuals();
    TArray<FLabMapFlow> VisibleFlows;
    TMap<FString,FVector> FeederHubs;
    TMap<FString,FString> FeederBySite;
    int32 FlowSlot=-1;
    TMap<int32,UMaterialInstanceDynamic*> ZoneMaterials;
    void UpdateZoneColors();
    void BuildBus();
    UPROPERTY() UInstancedStaticMeshComponent* Cars;
    UPROPERTY() UStaticMeshComponent* Bus;
    UPROPERTY() TArray<UStaticMeshComponent*> StationMarkers;
    UPROPERTY() TArray<UMaterialInstanceDynamic*> StationMaterials;
    UPROPERTY() TArray<UInstancedStaticMeshComponent*> FeederLines;
    UPROPERTY() TArray<UMaterialInstanceDynamic*> FeederMaterials;
    TMap<FString,FVector> SiteLocations;
    TMap<FString,TArray<UStaticMeshComponent*>> Equipment;
    TMap<FString,UStaticMeshComponent*> Canopies;
    UPROPERTY() UStaticMeshComponent* SolarRoof;
    UPROPERTY() UStaticMeshComponent* BatteryCabinet;
    TMap<FString,TArray<FVector>> Routes;
    TArray<FVector> BusRoute;
    TArray<TSharedPtr<FJsonValue>> FlowRows;
    void BuildScene();
    void UpdateCamera();
    void UpdateState();
    void UpdateFlowWindow();
    void SaveVisualEvidence(const FString& Name);
    void AcceptResult(TSharedPtr<FJsonObject> Value);
    void Http(const FString& Path,const FString& Verb,const FString& Body,TFunction<void(TSharedPtr<FJsonObject>)> Callback);
    UMaterialInstanceDynamic* Mat(FLinearColor Color);
    UInstancedStaticMeshComponent* Instances(const FString& Name,FLinearColor Color);
    UStaticMeshComponent* Box(const FString& Name,FVector Position,FVector Size,FLinearColor Color);
};

UCLASS()
class HARBINCHARGE_API ALabHUD : public AHUD {
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;
    UPROPERTY() UFont* ChineseFont;
private:
    TSharedPtr<SWidget> Interface;
};

UCLASS()
class HARBINCHARGE_API ALabGameMode : public AGameModeBase {
    GENERATED_BODY()
public:
    ALabGameMode();
    virtual void BeginPlay() override;
};
