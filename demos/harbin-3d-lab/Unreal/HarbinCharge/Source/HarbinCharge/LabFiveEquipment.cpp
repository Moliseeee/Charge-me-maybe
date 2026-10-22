#include "LabStationInterior.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

// One physical cabinet per two saved port records. Geometry and simulation
// preserve separate ports while the archived event model shares 150 kW.
void ALabStationInterior::BuildPairedBay(FLabInteriorBay& B,int32 I){
    const float Side=B.Facing>0?1.f:-1.f,GS=I%2==0?-1.f:1.f;
    const FLinearColor White(.78,.84,.82),Rubber(.025,.035,.043),Metal(.29,.36,.40);
    const FString Tag=TEXT("interior:charger:")+B.Id;
    Part(RootComponent,Cube,B.Center+FVector(0,0,2.6),FVector(BayWidth-12,BayLength-8,1.2),FLinearColor(.28,.35,.36),TEXT("interior:bay:")+B.Id);
    for(float X:{-BayWidth*.5f,BayWidth*.5f})StaticBox(TEXT("bay_paint_lines"),B.Center+FVector(X,0,4),FVector(6,BayLength,1),White);
    StaticBox(TEXT("bay_paint_lines"),B.Center+FVector(0,Side*BayLength*.5f,4),FVector(BayWidth,6,1),White);
    Label(B.Label,B.Center+FVector(0,-Side*(BayLength*.5f-40),5),FRotator(90,180,0),27,FColor(220,235,235));
    Arrow(B.Center+FVector(0,-Side*150,4),B.Facing,FLinearColor(.24,.53,.55));
    for(float X:{-70.f,70.f}){const auto P=B.Center+FVector(X,Side*(BayLength*.5f-65),10);RoundedBox(RootComponent,TEXT("wheel_stop"),P,FVector(84,22,18),3,Rubber);StaticBox(TEXT("reflector"),P+FVector(0,-Side*12,1),FVector(60,1,8),FLinearColor(.8,.66,.23));}
    if(I%2==0){
        RoundedBox(RootComponent,TEXT("dual_cabinet_plinth"),B.Charger+FVector(0,0,10),FVector(154,96,20),3,FLinearColor(.47,.52,.51),Tag);
        auto*Body=RoundedBox(RootComponent,TEXT("dual_cabinet_body"),B.Charger+FVector(0,0,108),FVector(126,66,180),6,FLinearColor(.75,.80,.78),Tag);Body->ComponentTags.Add(TEXT("five:cabinet_body"));
        RoundedBox(RootComponent,TEXT("dual_cabinet_door"),B.Charger+FVector(0,-Side*34,112),FVector(114,3,160),2,FLinearColor(.13,.27,.34),Tag);
        Label(FString::Printf(TEXT("UNIT %02d  /  150 kW"),I/2+1),B.Charger+FVector(0,-Side*37,177),FRotator(0,-90,0),5.5,FColor(216,231,225));
        for(int V=0;V<9;++V)StaticBox(TEXT("dual_vents"),B.Charger+FVector(0,-Side*36,40+V*3),FVector(96,1,1),Rubber);
        for(float X:{-98.f,98.f}){StaticCylinder(TEXT("bollard"),B.Charger+FVector(X,-Side*55,5),B.Charger+FVector(X,-Side*55,95),7,FLinearColor(.76,.62,.25));}
    }
    const FVector Screen=B.Charger+FVector(GS*29,-Side*38,141);
    RoundedBox(RootComponent,TEXT("port_screen_bezel"),Screen,FVector(50,4,50),2,Rubber,Tag);
    RoundedBox(RootComponent,TEXT("port_screen_glass"),Screen+FVector(0,-Side*3,0),FVector(44,1,44),.5,FLinearColor(.035,.10,.12),Tag);
    B.ScreenText=Label(TEXT("READY\n0 kW"),Screen+FVector(0,-Side*4,2),FRotator(0,-90,0),6,FColor(204,235,221));
    Label(I%2==0?TEXT("P1"):TEXT("P2"),Screen+FVector(0,-Side*4,-35),FRotator(0,-90,0),6,FColor(209,221,220));
    B.LampMaterial=Material(FString::Printf(TEXT("paired_lamp_%d"),I),FLinearColor(.2,.6,.4));
    Part(RootComponent,Cube,Screen+FVector(0,0,29),FVector(43,2,3),White,Tag,FRotator::ZeroRotator,B.LampMaterial);
    const FVector Socket=B.Charger+FVector(GS*67,0,144),Loop=B.Charger+FVector(GS*100,-Side*8,33),Dock=B.Charger+FVector(GS*68,-Side*34,119);
    const FRotator DockRotation=FVector(0,Side,0).Rotation();
    const FVector Boot=Dock+DockRotation.RotateVector(FVector(-28,0,-5));
    B.RestingCables={Cable(Socket,Loop,FVector(GS*55,0,-105),FVector(0,-Side*24,-35),2),Cable(Loop,Boot,FVector(-GS*45,-Side*18,25),FVector(0,Side*35,65),2)};
    B.DockedGun=Gun(Dock,DockRotation,Tag);
    const FVector Port=B.Center+FRotator(0,B.Facing,0).RotateVector(FVector(176,-88,72));
    const FVector Into=FRotator(0,B.Facing,0).RotateVector(FVector(0,1,0));
    const auto R=Into.Rotation();const FVector Origin=Port-Into*5;
    B.ConnectedCable=Cable(Socket,Origin+R.RotateVector(FVector(-28,0,-5)),FVector(GS*160,-Side*60,-160),Into*90+FVector(0,0,90),2);
    B.ConnectedCable->SetVisibility(false);B.ConnectedGun=Gun(Origin,R,Tag);B.ConnectedGun->SetVisibility(false,true);
}

void ALabStationInterior::SetEquipmentReveal(int32 Count){
    Count=FMath::Clamp(Count,0,EquipmentGroups.Num());if(Count==RevealedEquipment)return;RevealedEquipment=Count;
    TSet<UInstancedStaticMeshComponent*> Dirty;
    for(int G=0;G<EquipmentGroups.Num();++G){const bool Show=G<Count;auto& Group=EquipmentGroups[G];
        for(int P=0;P<Group.Parts.Num();++P)if(Group.Parts[P]){Group.Parts[P]->SetVisibility(Show&&Group.Visible[P]);if(VisualMotion)if(auto*Primitive=Cast<UPrimitiveComponent>(Group.Parts[P]))for(auto ComponentTag:Primitive->ComponentTags)if(ComponentTag.ToString().StartsWith(TEXT("interior:"))){Primitive->SetCollisionEnabled(Show?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);break;}}
        for(auto& R:Group.Instances){auto T=R.Transform;if(!Show)T.SetScale3D(FVector::ZeroVector);R.Mesh->UpdateInstanceTransform(R.Index,T,false,false,true);Dirty.Add(R.Mesh);}
    }
    for(auto* M:Dirty)M->MarkRenderStateDirty();
    if(VisualMotion)UpdateVisualSimulation(VisualMinute);
}

TSharedPtr<FJsonObject> ALabStationInterior::EquipmentEvidence()const{
    auto J=MakeShared<FJsonObject>();int Bodies=0,Visible=0;for(auto*P:OwnedComponents)if(P&&P->ComponentTags.Contains(TEXT("five:cabinet_body"))){++Bodies;if(P->IsVisible())++Visible;}
    J->SetNumberField(TEXT("cabinet_bodies"),Bodies);J->SetNumberField(TEXT("visible_bodies"),Visible);J->SetNumberField(TEXT("equipment_groups"),EquipmentGroups.Num());J->SetNumberField(TEXT("ports"),Bays.Num());
    TArray<TSharedPtr<FJsonValue>>Ports;for(auto&B:Bays){auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("id"),B.Id);R->SetStringField(TEXT("screen"),B.ScreenText?B.ScreenText->Text.ToString():FString());R->SetBoolField(TEXT("cable_visible"),B.ConnectedCable&&B.ConnectedCable->IsVisible());Ports.Add(MakeShared<FJsonValueObject>(R));}J->SetArrayField(TEXT("screens"),Ports);return J;
}
