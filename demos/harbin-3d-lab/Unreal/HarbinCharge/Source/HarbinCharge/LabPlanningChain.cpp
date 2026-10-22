#include "LabWorld.h"
#include "LabInterface.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void ALabWorld::LoadChain(){
    FString Text;if(!Moscow||!FFileHelper::LoadFileToString(Text,*(DataDir/TEXT("planning_chain.json"))))return;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),ChainData)||!ChainData)return;
    auto Position=[](const TArray<TSharedPtr<FJsonValue>>&A){return FVector(A[0]->AsNumber()*100,-A[1]->AsNumber()*100,1000);};
    for(const auto&V:ChainData->GetArrayField(TEXT("candidates"))){auto J=V->AsObject();FLabChainCandidate C;
        C.Uid=J->GetStringField(TEXT("uid"));C.Position=Position(J->GetArrayField(TEXT("xy")));C.Station=J->GetIntegerField(TEXT("station"));C.Grid=J->GetIntegerField(TEXT("grid"));
        C.Eligible=J->GetBoolField(TEXT("eligible"));C.Screened=J->GetBoolField(TEXT("screened"));C.Active=J->GetBoolField(TEXT("active"));ChainCandidates.Add(C);}
    for(const auto&V:ChainData->GetArrayField(TEXT("stations"))){auto J=V->AsObject();FLabChainStation S;
        S.Id=J->GetStringField(TEXT("id"));S.Uid=J->GetStringField(TEXT("uid"));S.Label=J->GetStringField(TEXT("label"));S.Grid=J->GetStringField(TEXT("grid"));S.Position=Position(J->GetArrayField(TEXT("xy")));
        S.Units=J->GetIntegerField(TEXT("units"));S.Ports=J->GetIntegerField(TEXT("ports"));S.Candidate=J->GetIntegerField(TEXT("candidate"));S.Allocated=J->GetNumberField(TEXT("daily_allocated_kwh"));S.Capacity=J->GetNumberField(TEXT("daily_capacity_kwh"));S.AllowedMVA=J->GetNumberField(TEXT("allowed_mva"));ChainStations.Add(S);}
    for(int I=0;I<3;I++)for(const auto&V:ChainData->GetArrayField(I==0?TEXT("candidate_edges"):I==1?TEXT("fixed_edges"):TEXT("allocation"))){const auto&A=V->AsArray();FLabChainEdge E;E.Cell=A[0]->AsNumber();E.Dest=A[1]->AsNumber();E.Amount=I==2?A[2]->AsNumber():0;E.Travel=A[I==2?3:2]->AsNumber();(I==0?ChainReach:I==1?ChainFixed:ChainAllocation).Add(E);}
    for(const auto&V:ChainData->GetArrayField(TEXT("cells"))){auto J=V->AsObject();ChainAllocated.Add(J->GetNumberField(TEXT("allocated_kwh")));ChainUnassigned.Add(J->GetNumberField(TEXT("unassigned_kwh")));}
    ChainCapacityMesh=Instances(TEXT("PlanningCapacity"),FLinearColor(.12,.53,.46));ChainCapacityMesh->SetCastShadow(false);ChainCapacityMesh->SetVisibility(false);
    for(const auto&S:ChainStations)ChainCapacityMesh->AddInstance(FTransform(FRotator::ZeroRotator,S.Position,FVector(160,160,1)));
}
bool ALabWorld::ChainInScope(int32 I)const{
    if(!PlanningCells.IsValidIndex(I))return false;
    if(ChainCell>=0)return I==ChainCell;
    return PlanningSelected<0||PlanningCells[I].Region==PlanningSelected;
}
float ALabWorld::ChainReveal(int32 I,float Rank)const{
    const float T=PlanningLocal&&!ChainInScope(I)?1.f:PlanningProgress;
    return FMath::Clamp((T-Rank*.7f)*4.f,0.f,1.f);
}
void ALabWorld::ChainAction(const FString& K){
    LastAction=K;
    if(K!=TEXT("chain:guide"))ChainGuide=false;
    if(!K.StartsWith(TEXT("chain:edge:")))ChainEdge=-1;
    if(K.StartsWith(TEXT("chain:chapter:"))){ChainChapter=FMath::Clamp(FCString::Atoi(*K.Mid(14)),0,5);ChainPickCells=false;PlanningLocal=false;PlanningDirection=1;SetPlanningProgress(0);PlanningRunning=ChainChapter<4;PlanningView=true;Playing=false;ChainGuide=false;}
    else if(K==TEXT("chain:guide")){ChainGuide=true;ChainChapter=0;ChainCell=ChainStation=ChainCandidate=-1;PlanningAction(TEXT("planning:restart"));}
    else if(K==TEXT("chain:next")){const int Next=FMath::Min(4,ChainChapter+1);ChainAction(FString::Printf(TEXT("chain:chapter:%d"),Next));}
    else if(K==TEXT("chain:clear")){ChainCell=ChainStation=ChainCandidate=-1;PlanningSelected=-1;PlanningLocal=false;SetPlanningProgress(1);PlanningRunning=false;}
    else if(K==TEXT("chain:candidates"))ChainShowAllCandidates=!ChainShowAllCandidates;
    else if(K==TEXT("chain:pickcells"))ChainPickCells=!ChainPickCells;
    else if(K.StartsWith(TEXT("chain:edge:"))){const int I=FCString::Atoi(*K.Mid(11));const auto&Edges=ChainChapter==1?ChainReach:ChainAllocation;if(Edges.IsValidIndex(I)){ChainEdge=I;ChainCell=Edges[I].Cell;ChainCandidate=ChainChapter==1?Edges[I].Dest:ChainStations[Edges[I].Dest].Candidate;ChainStation=ChainCandidates[ChainCandidate].Station;PlanningSelected=PlanningCells[ChainCell].Region;}}
    else if(K==TEXT("chain:local")){PlanningLocal=true;PlanningDirection=1;SetPlanningProgress(0);PlanningRunning=true;ChainGuide=false;}
    else if(K.StartsWith(TEXT("chain:cell:"))){const int I=FCString::Atoi(*K.Mid(11));if(PlanningCells.IsValidIndex(I)){ChainCell=I;ChainStation=ChainCandidate=-1;PlanningSelected=PlanningCells[I].Region;PlanningLocal=false;}}
    else if(K.StartsWith(TEXT("chain:station:"))){const int I=FCString::Atoi(*K.Mid(14));if(ChainStations.IsValidIndex(I)){ChainStation=I;ChainCandidate=ChainStations[I].Candidate;ChainCell=-1;PlanningSelected=-1;PlanningLocal=false;}}
    else if(K.StartsWith(TEXT("chain:candidate:"))){const int I=FCString::Atoi(*K.Mid(16));if(ChainCandidates.IsValidIndex(I)){ChainCandidate=I;ChainStation=ChainCandidates[I].Station;ChainCell=-1;PlanningSelected=-1;PlanningLocal=false;}}
    else if(K.StartsWith(TEXT("chain:region:"))){ChainCell=ChainStation=ChainCandidate=-1;PlanningAction(TEXT("planning:select:")+K.Mid(13));}
    else if(K.StartsWith(TEXT("chain:hour:"))){ChainHour=FMath::Clamp(FCString::Atoi(*K.Mid(11)),-1,23);}
    else if(K.StartsWith(TEXT("chain:scenario:"))){ChainScenario=FMath::Clamp(FCString::Atoi(*K.Mid(15)),0,3);}
    else if(K==TEXT("chain:enter")||K==TEXT("chain:issue")){
        int S=ChainStation;if(S<0)S=23;if(!ChainStations.IsValidIndex(S))return;
        const auto Scenario=ChainData->GetArrayField(TEXT("scenarios"))[ChainScenario]->AsObject();Plan=Scenario->GetStringField(TEXT("id"));Node=TEXT("root");
        const auto Metrics=Scenario->GetArrayField(TEXT("stations"))[S]->AsObject();const float Time=K==TEXT("chain:issue")?Metrics->GetNumberField(TEXT("issue_min")):1110.f;
        PlanningAction(TEXT("planning:close"));SetMinute(Time);RequestReplay();OpenStation(ChainStations[S].Id);Playing=false;ChainGuide=false;
    }
    UE_LOG(LogTemp,Display,TEXT("Chain action: %s chapter=%d cell=%d station=%d"),*K,ChainChapter,ChainCell,ChainStation);
}
TSharedPtr<FJsonObject> ALabWorld::ChainEvidence()const{
    auto J=MakeShared<FJsonObject>();J->SetBoolField(TEXT("available"),ChainData.IsValid());J->SetNumberField(TEXT("chapter"),ChainChapter);J->SetNumberField(TEXT("cell"),ChainCell);J->SetNumberField(TEXT("edge"),ChainEdge);J->SetNumberField(TEXT("station"),ChainStation);J->SetNumberField(TEXT("candidate"),ChainCandidate);J->SetNumberField(TEXT("scenario"),ChainScenario);J->SetNumberField(TEXT("hour"),ChainHour);J->SetBoolField(TEXT("guide"),ChainGuide);
    if(!ChainData)return J;
    J->SetStringField(TEXT("case_sha256"),ChainData->GetStringField(TEXT("case_sha256")));J->SetNumberField(TEXT("total_kwh"),ChainData->GetNumberField(TEXT("total_kwh")));J->SetNumberField(TEXT("allocated_kwh"),ChainData->GetNumberField(TEXT("allocated_kwh")));J->SetNumberField(TEXT("unassigned_kwh"),ChainData->GetNumberField(TEXT("unassigned_kwh")));
    double Scope=0,Assigned=0,Unassigned=0,Revealed=0;int Count=0;
    for(int I=0;I<PlanningCells.Num();I++)if(ChainInScope(I)){Scope+=PlanningCells[I].Demand;Assigned+=ChainAllocated[I];Unassigned+=ChainUnassigned[I];Count++;}
    for(int E=0;E<ChainAllocation.Num();E++){const auto&A=ChainAllocation[E];if(ChainInScope(A.Cell)&&(ChainStation<0||A.Dest==ChainStation))Revealed+=A.Amount*ChainReveal(A.Cell,float(E)/ChainAllocation.Num());}
    J->SetNumberField(TEXT("scope_cells"),Count);J->SetNumberField(TEXT("scope_kwh"),Scope);J->SetNumberField(TEXT("scope_allocated_kwh"),Assigned);J->SetNumberField(TEXT("scope_unassigned_kwh"),Unassigned);J->SetNumberField(TEXT("revealed_allocation_kwh"),Revealed);
    TArray<TSharedPtr<FJsonValue>> Bars;
    if(ChainCapacityMesh)for(int I=0;I<ChainStations.Num();I+=17){FTransform T;ChainCapacityMesh->GetInstanceTransform(I,T,true);auto O=MakeShared<FJsonObject>();O->SetNumberField(TEXT("station"),I);O->SetNumberField(TEXT("scale_z"),T.GetScale3D().Z);O->SetBoolField(TEXT("visible"),ChainCapacityMesh->IsVisible());Bars.Add(MakeShared<FJsonValueObject>(O));}
    J->SetArrayField(TEXT("capacity_samples"),Bars);return J;
}
void ALabWorld::TickChain(float Dt){
    if(FiveMode)return;
    if(!ChainData)return;
    if(ChainCapacityMesh){const bool Visible=PlanningView&&ChainChapter==3;ChainCapacityMesh->SetVisibility(Visible);if(Visible)for(int I=0;I<ChainStations.Num();I++){
        const auto&S=ChainStations[I];const float T=PlanningLocal&&ChainStation>=0&&I!=ChainStation?1:PlanningProgress;const float Growth=FMath::Clamp((T-float(I)/ChainStations.Num()*.6f)*3.f,0.f,1.f);const float H=1+S.Units*150*Growth;
        ChainCapacityMesh->UpdateInstanceTransform(I,FTransform(FRotator::ZeroRotator,S.Position+FVector(0,0,H*50),FVector(160,160,H)),false,false,true);}if(Visible)ChainCapacityMesh->MarkRenderStateDirty();}
    if(PlanningView&&ChainGuide&&!PlanningRunning&&PlanningProgress>=1&&ChainChapter<4){ChainChapter++;SetPlanningProgress(0);PlanningRunning=ChainChapter<4;}
    if(!FParse::Param(FCommandLine::Get(),TEXT("LabChainQA")))return;
    ChainQAElapsed+=Dt;if(ChainQAElapsed<1.4f)return;ChainQAElapsed=0;int S=ChainQAStage++;
    auto Click=[this](const FString&K){if(!ClickPlanningInterface(GetWorld(),K)){UE_LOG(LogTemp,Error,TEXT("Chain QA click failed: %s"),*K);}};
    if(S==19){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);for(int I=0;I<ChainAllocation.Num();I++)if(ChainAllocation[I].Cell==ChainCell){Click(FString::Printf(TEXT("chain:edge:%d"),I));break;}return;}
    if(S==20){SaveStationEvidence(TEXT("chain-edge"));return;}if(S>20)S-=2;
    if(S==3){Click(TEXT("chain:pickcells"));return;}if(S>3)S--;
    if(S==0)Click(TEXT("chain:chapter:1"));
    if(S==1){PlanningRunning=false;DragPlanningInterface(GetWorld(),.65);}
    if(S==2)SaveStationEvidence(TEXT("chain-reach"));
    if(S==3)Click(TEXT("chain:mapcell"));
    if(S==4)SaveStationEvidence(TEXT("chain-cell"));
    if(S==5)Click(TEXT("chain:chapter:2"));
    if(S==6){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);}
    if(S==7)SaveStationEvidence(TEXT("chain-allocation"));
    if(S==8)Click(TEXT("chain:hour:8"));
    if(S==9)SaveStationEvidence(TEXT("chain-hour"));
    if(S==10)Click(TEXT("chain:hour:-1"));
    if(S==11)Click(TEXT("chain:local"));
    if(S==12)SaveStationEvidence(TEXT("chain-local-start"));
    if(S==13){PlanningRunning=false;DragPlanningInterface(GetWorld(),.7);}
    if(S==14)SaveStationEvidence(TEXT("chain-paused-a"));
    if(S==15)SaveStationEvidence(TEXT("chain-paused-b"));
    if(S==16)Click(TEXT("planning:reverse"));
    if(S==17)SaveStationEvidence(TEXT("chain-reverse"));
    if(S==18)Click(TEXT("chain:chapter:3"));
    if(S==19){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);}
    if(S==20)Click(TEXT("chain:mapstation"));
    if(S==21)SaveStationEvidence(TEXT("chain-capacity"));
    if(S==22)Click(TEXT("chain:local"));
    if(S==23)SaveStationEvidence(TEXT("chain-capacity-local"));
    if(S==24)Click(TEXT("chain:chapter:4"));
    if(S==25)SaveStationEvidence(TEXT("chain-feedback"));
    if(S==26)Click(TEXT("chain:scenario:2"));
    if(S==27)SaveStationEvidence(TEXT("chain-balanced"));
    if(S==28)Click(TEXT("chain:chapter:5"));
    if(S==29)SaveStationEvidence(TEXT("chain-inputs"));
    if(S==30)Click(TEXT("planning:language"));
    if(S==31)SaveStationEvidence(TEXT("chain-en"));
    if(S==32)Click(TEXT("chain:chapter:3"));
    if(S==33){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);Click(TEXT("chain:mapstation"));}
    if(S==34)Click(TEXT("chain:enter"));
    if(S==38)SaveStationEvidence(TEXT("chain-interior"));
    if(S==39&&!ClickLabInterface(GetWorld(),TEXT("planning:open"))){UE_LOG(LogTemp,Error,TEXT("Chain QA click failed: return"));}
    if(S==40)SaveStationEvidence(TEXT("chain-return"));
    if(S==41)Click(TEXT("chain:guide"));
    if(S==42){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);}
    if(S==43)SaveStationEvidence(TEXT("chain-guide-reach"));
    if(S==44){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);}
    if(S==45)SaveStationEvidence(TEXT("chain-guide-allocation"));
    if(S==46){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);}
    if(S==47)SaveStationEvidence(TEXT("chain-guide-capacity"));
    if(S==48){PlanningRunning=false;DragPlanningInterface(GetWorld(),1);}
    if(S==49)SaveStationEvidence(TEXT("chain-guide-feedback"));
    if(S==50)FPlatformMisc::RequestExit(false);
}
