#include "LabWorld.h"
#include "LabInterface.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void ALabWorld::LoadPlanning(){
    FString Text;if(!Moscow||!FFileHelper::LoadFileToString(Text,*(DataDir/TEXT("planning_regions.json"))))return;
    TSharedPtr<FJsonObject> J;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),J)||!J)return;
    PlanningTotal=J->GetNumberField(TEXT("total_kwh"));
    auto Point=[](const TSharedPtr<FJsonValue>& V){const auto&A=V->AsArray();return FVector(A[0]->AsNumber()*100,-A[1]->AsNumber()*100,1000);};
    TMap<int32,int32> Index;
    for(const auto& V:J->GetArrayField(TEXT("cells"))){auto O=V->AsObject();FLabPlanningCell C;
        C.Id=O->GetIntegerField(TEXT("id"));C.Region=O->GetIntegerField(TEXT("region"));C.Position=Point(O->GetField<EJson::Array>(TEXT("xy")));
        C.Demand=O->GetNumberField(TEXT("demand_kwh"));C.Heat=O->GetNumberField(TEXT("heat"));C.Rank=O->GetNumberField(TEXT("rank"));C.Bucket=FMath::Clamp(FMath::FloorToInt(C.Heat*9),0,9);
        Index.Add(C.Id,PlanningCells.Num());PlanningCells.Add(C);}
    for(const auto& V:J->GetArrayField(TEXT("regions"))){auto O=V->AsObject();FLabPlanningRegion R;R.Centre=Point(O->GetField<EJson::Array>(TEXT("centre")));R.Count=O->GetIntegerField(TEXT("count"));R.Demand=O->GetNumberField(TEXT("demand_kwh"));R.Isolated=O->GetBoolField(TEXT("isolated_component"));
        for(const auto& Ring:O->GetArrayField(TEXT("rings"))){TArray<FVector>P;for(const auto& Q:Ring->AsArray())P.Add(Point(Q));R.Rings.Add(P);}PlanningRegions.Add(R);}
    for(const FString Field:{TEXT("tree_edges"),TEXT("cuts")})for(const auto& V:J->GetArrayField(Field)){
        int A,B;if(Field==TEXT("cuts")){A=V->AsObject()->GetIntegerField(TEXT("a"));B=V->AsObject()->GetIntegerField(TEXT("b"));}
        else{A=V->AsArray()[0]->AsNumber();B=V->AsArray()[1]->AsNumber();}
        if(Index.Contains(A)&&Index.Contains(B))(Field==TEXT("cuts")?PlanningCuts:PlanningTree).Add({Index[A],Index[B]});}
    for(int I=0;I<10;I++){
        float U=I/9.f;auto Color=U<.5?FMath::Lerp(FLinearColor(.06,.18,.23),FLinearColor(.85,.58,.19),U*2):FMath::Lerp(FLinearColor(.85,.58,.19),FLinearColor(.9,.17,.11),(U-.5)*2);
        auto* M=Instances(FString::Printf(TEXT("PlanningHeat_%d"),I),Color);M->SetCastShadow(false);PlanningHeat.Add(M);}
    for(auto& C:PlanningCells)C.Instance=PlanningHeat[C.Bucket]->AddInstance(FTransform(FRotator::ZeroRotator,C.Position,FVector(330,330,2)));
    LoadChain();
    const bool QA=FParse::Param(FCommandLine::Get(),TEXT("LabEnergyQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabMoscowQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabBilingualQA"));
    PlanningAction(FParse::Param(FCommandLine::Get(),TEXT("LabOperations"))||QA?TEXT("planning:close"):TEXT("planning:open"));
}
float ALabWorld::PlanningCellProgress(const FLabPlanningCell& C)const{return ChainChapter>0?1.f:PlanningLocal&&C.Region!=PlanningSelected?1.f:PlanningProgress;}
float ALabWorld::PlanningReveal(const FLabPlanningCell& C)const{return FMath::Clamp(((PlanningCellProgress(C)-.38f)/.42f-C.Rank*.85f)*8.f,0.f,1.f);}
void ALabWorld::SetPlanningProgress(float V){PlanningProgress=FMath::Clamp(V,0.f,1.f);PlanningLastProgress=-1;}
void ALabWorld::PlanningAction(const FString& Key){
    LastAction=Key;
    if(Key==TEXT("planning:open")){
        if(PlanningCells.IsEmpty())return;
        if(StationInterior)ExitStation();PlanningView=true;Playing=false;PlanningRunning=true;PlanningLastProgress=-1;
        Focus=RenderFocus=FVector::ZeroVector;Distance=RenderDistance=16000000;Pitch=RenderPitch=64;Yaw=RenderYaw=90;CameraMoving=false;
        TInlineComponentArray<UPrimitiveComponent*> Components;GetComponents(Components);
        for(auto* P:Components){FString N=P->GetName();if(N.StartsWith(TEXT("Cell_"))||(N.Len()>1&&N[0]=='s'&&FChar::IsDigit(N[1]))){if(!PlanningHidden.Contains(P))PlanningHidden.Add(P,P->IsVisible());P->SetVisibility(false);}}
        for(auto* M:PlanningHeat)M->SetVisibility(true);UpdateCamera();
    }else if(Key==TEXT("planning:close")){
        PlanningView=false;PlanningRunning=false;for(auto* M:PlanningHeat)M->SetVisibility(false);for(auto& P:PlanningHidden)if(IsValid(P.Key))P.Key->SetVisibility(P.Value);PlanningHidden.Reset();UpdateState();
    }else if(Key==TEXT("planning:play"))PlanningRunning=!PlanningRunning;
    else if(Key==TEXT("planning:reverse")){PlanningDirection=-1;PlanningRunning=true;}
    else if(Key==TEXT("planning:forward")){PlanningDirection=1;PlanningRunning=true;}
    else if(Key==TEXT("planning:restart")){PlanningLocal=false;PlanningSelected=-1;PlanningDirection=1;SetPlanningProgress(0);PlanningRunning=true;}
    else if(Key==TEXT("planning:local")&&PlanningSelected>=0){PlanningLocal=true;PlanningDirection=1;SetPlanningProgress(0);PlanningRunning=true;}
    else if(Key==TEXT("planning:all")){PlanningLocal=false;PlanningSelected=-1;PlanningRunning=false;SetPlanningProgress(1);}
    else if(Key==TEXT("planning:overview")){Focus=RenderFocus=FVector::ZeroVector;Distance=RenderDistance=16000000;Pitch=RenderPitch=64;Yaw=RenderYaw=90;CameraMoving=false;UpdateCamera();}
    else if(Key.StartsWith(TEXT("planning:select:"))){int R=FCString::Atoi(*Key.Mid(16));if(PlanningRegions.IsValidIndex(R)){if(PlanningLocal&&R!=PlanningSelected){PlanningLocal=false;SetPlanningProgress(1);}PlanningSelected=R;}}
    UE_LOG(LogTemp,Display,TEXT("Planning action: %s progress=%.5f selected=%d local=%d"),*Key,PlanningProgress,PlanningSelected,PlanningLocal);
}
TSharedPtr<FJsonObject> ALabWorld::PlanningEvidence()const{
    auto J=MakeShared<FJsonObject>();J->SetObjectField(TEXT("chain"),ChainEvidence());J->SetBoolField(TEXT("view"),PlanningView);J->SetBoolField(TEXT("running"),PlanningRunning);J->SetBoolField(TEXT("local"),PlanningLocal);J->SetNumberField(TEXT("progress"),PlanningProgress);J->SetNumberField(TEXT("direction"),PlanningDirection);J->SetNumberField(TEXT("selected"),PlanningSelected);J->SetNumberField(TEXT("total_kwh"),PlanningTotal);
    TArray<TSharedPtr<FJsonValue>> Regions;
    for(int R=0;R<PlanningRegions.Num();R++){auto O=MakeShared<FJsonObject>();int N=0;double D=0;for(const auto& C:PlanningCells)if(C.Region==R&&PlanningReveal(C)>.999f){N++;D+=C.Demand;}
        O->SetNumberField(TEXT("id"),R);O->SetNumberField(TEXT("count"),PlanningRegions[R].Count);O->SetNumberField(TEXT("demand_kwh"),PlanningRegions[R].Demand);O->SetNumberField(TEXT("revealed_count"),N);O->SetNumberField(TEXT("revealed_kwh"),D);Regions.Add(MakeShared<FJsonValueObject>(O));}
    J->SetArrayField(TEXT("regions"),Regions);J->SetNumberField(TEXT("heat_instances"),PlanningCells.Num());
    TArray<TSharedPtr<FJsonValue>> Samples;
    for(int I=0;I<PlanningCells.Num();I+=157){const auto& C=PlanningCells[I];FTransform T;PlanningHeat[C.Bucket]->GetInstanceTransform(C.Instance,T,true);auto O=MakeShared<FJsonObject>();
        O->SetNumberField(TEXT("id"),C.Id);O->SetNumberField(TEXT("z_cm"),T.GetLocation().Z);O->SetNumberField(TEXT("scale_z"),T.GetScale3D().Z);O->SetNumberField(TEXT("scale_x"),T.GetScale3D().X);O->SetBoolField(TEXT("visible"),PlanningHeat[C.Bucket]->IsVisible());Samples.Add(MakeShared<FJsonValueObject>(O));}
    J->SetArrayField(TEXT("world_heat_samples"),Samples);return J;
}
void ALabWorld::TickPlanning(float Dt){
    if(FiveMode)return;
    if(!PlanningView&&!FParse::Param(FCommandLine::Get(),TEXT("LabPlanningQA")))return;
    if(PlanningView){
    if(PlanningRunning){SetPlanningProgress(PlanningProgress+PlanningDirection*Dt/(ChainChapter>0?14.f:24.f));if(PlanningProgress<=0||PlanningProgress>=1)PlanningRunning=false;}
    if(FMath::Abs(PlanningLastProgress-PlanningProgress)>.0001f){PlanningLastProgress=PlanningProgress;
        for(const auto& C:PlanningCells){const float T=PlanningCellProgress(C),Growth=FMath::Clamp(T/.18f,0.f,1.f);const float Height=8+Growth*(40+220*C.Heat);
            PlanningHeat[C.Bucket]->UpdateInstanceTransform(C.Instance,FTransform(FRotator::ZeroRotator,C.Position+FVector(0,0,Height*50),FVector(330*(.2f+.8f*Growth),330*(.2f+.8f*Growth),Height)),false,false,true);}
        for(auto* M:PlanningHeat)M->MarkRenderStateDirty();}
    if(Cars)Cars->SetVisibility(false);
    for(const auto& P:PlanningHidden)if(IsValid(P.Key))P.Key->SetVisibility(false);
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("LabPlanningQA"))){PlanningQAElapsed+=Dt;
        if(PlanningQAElapsed>1.3f){PlanningQAElapsed=0;int S=PlanningQAStage++;
            auto Click=[this](const FString& K){if(!ClickPlanningInterface(GetWorld(),K)){UE_LOG(LogTemp,Error,TEXT("Planning QA click failed: %s"),*K);}};
            if(S==0){PlanningRunning=false;SetPlanningProgress(0);}
            if(S==1)SaveStationEvidence(TEXT("planning-heat"));
            if(S==2)DragPlanningInterface(GetWorld(),.25);
            if(S==3)SaveStationEvidence(TEXT("planning-tree"));
            if(S==4)DragPlanningInterface(GetWorld(),.62);
            if(S==5)SaveStationEvidence(TEXT("planning-membership"));
            if(S==6)Click(TEXT("planning:play"));
            if(S==7)Click(TEXT("planning:play"));
            if(S==8)SaveStationEvidence(TEXT("planning-paused-a"));
            if(S==9)SaveStationEvidence(TEXT("planning-paused-b"));
            if(S==10)Click(TEXT("planning:reverse"));
            if(S==11)SaveStationEvidence(TEXT("planning-reverse"));
            if(S==12)Click(TEXT("planning:play"));
            if(S==13)SaveStationEvidence(TEXT("planning-reverse-stop"));
            if(S==14)DragPlanningInterface(GetWorld(),1);
            if(S==15)Click(TEXT("planning:map:1"));
            if(S==16)SaveStationEvidence(TEXT("planning-selected"));
            if(S==17)Click(TEXT("planning:local"));
            if(S==18)SaveStationEvidence(TEXT("planning-local-start"));
            if(S==19)DragPlanningInterface(GetWorld(),.55);
            if(S==20)SaveStationEvidence(TEXT("planning-local-mid"));
            if(S==21)DragPlanningInterface(GetWorld(),1);
            if(S==22)SaveStationEvidence(TEXT("planning-local-done"));
            if(S==23)Click(TEXT("planning:all"));
            if(S==24)SaveStationEvidence(TEXT("planning-all"));
            if(S==25)Click(TEXT("planning:language"));
            if(S==26)SaveStationEvidence(TEXT("planning-en"));
            if(S==27)Click(TEXT("planning:close"));
            if(S==28)SaveStationEvidence(TEXT("planning-operations"));
            if(S==29&&!ClickLabInterface(GetWorld(),TEXT("planning:open"))){UE_LOG(LogTemp,Error,TEXT("Planning QA click failed: operations return"));}
            if(S==30)SaveStationEvidence(TEXT("planning-reenter"));
            if(S==31)FPlatformMisc::RequestExit(false);
        }}
}
