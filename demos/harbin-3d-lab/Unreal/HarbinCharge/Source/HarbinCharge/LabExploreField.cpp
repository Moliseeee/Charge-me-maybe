#include "LabWorld.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

void ALabWorld::BuildExploreHeat(){
    const int N=160,Stride=N+1;FBox Bounds(ForceInit);for(auto&C:PlanningCells)Bounds+=C.Position;Bounds=Bounds.ExpandBy(160000);
    const FVector Size=Bounds.GetSize();const double DX=Size.X/N,DY=Size.Y/N,Sigma=85000;
    TArray<float> Field;Field.Init(0,Stride*Stride);
    // Gaussian display interpolation preserves the original per-cell values.
    // The inspection panel always reads the un-interpolated daily source data.
    for(auto&C:PlanningCells){const int X=FMath::RoundToInt((C.Position.X-Bounds.Min.X)/DX),Y=FMath::RoundToInt((C.Position.Y-Bounds.Min.Y)/DY);
        const int RX=FMath::CeilToInt(2.8*Sigma/DX),RY=FMath::CeilToInt(2.8*Sigma/DY);
        for(int J=FMath::Max(0,Y-RY);J<=FMath::Min(N,Y+RY);++J)for(int I=FMath::Max(0,X-RX);I<=FMath::Min(N,X+RX);++I){double A=Bounds.Min.X+I*DX-C.Position.X,B=Bounds.Min.Y+J*DY-C.Position.Y;Field[J*Stride+I]+=C.Demand*FMath::Exp(-(A*A+B*B)/(2*Sigma*Sigma));}}
    auto Sorted=Field;Sorted.Sort();const float Maximum=FMath::Max(1.f,Sorted[FMath::FloorToInt(Sorted.Num()*.965f)]);
    TArray<FVector> Vertices,Normals;TArray<FVector2D>UV;TArray<FLinearColor> HeatColors,RegionColors;TArray<int32>Triangles;
    const FLinearColor RegionPalette[]={FLinearColor(.12,.48,.45),FLinearColor(.17,.32,.65),FLinearColor(.49,.26,.64),FLinearColor(.65,.43,.15),FLinearColor(.65,.22,.28),FLinearColor(.27,.32,.37)};
    for(int Y=0;Y<=N;++Y)for(int X=0;X<=N;++X){const FVector P(Bounds.Min.X+X*DX,Bounds.Min.Y+Y*DY,65);Vertices.Add(P);Normals.Add(FVector::UpVector);UV.Add(FVector2D(float(X)/N,float(Y)/N));
        const float U=FMath::Clamp(Field[Y*Stride+X]/Maximum,0.f,1.f),V=FMath::Pow(U,.75f);
        FLinearColor Color=V<.42f?FMath::Lerp(FLinearColor(.025,.10,.15),FLinearColor(.08,.52,.49),V/.42f):V<.77f?FMath::Lerp(FLinearColor(.08,.52,.49),FLinearColor(1,.66,.24),(V-.42f)/.35f):FMath::Lerp(FLinearColor(1,.66,.24),FLinearColor(1,.28,.13),(V-.77f)/.23f);
        Color.R*=.16f;Color.G*=.16f;Color.B*=.16f;Color.A=FMath::Clamp(V*.85f,0.f,.56f);HeatColors.Add(Color);
        double Best=MAX_dbl;int FieldRegion=0;for(auto&C:PlanningCells){double D=FVector::DistSquared2D(P,C.Position);if(D<Best){Best=D;FieldRegion=C.Region;}}
        auto RC=RegionPalette[FieldRegion%6]*(VisualStory?.5f:.32f);RC.A=Best<180000.*180000.? (VisualStory?.32f:.18f):0.f;RegionColors.Add(RC);
        if(X<N&&Y<N){int A=Y*Stride+X;Triangles.Append({A,A+1,A+Stride,A+1,A+Stride+1,A+Stride});}
    }
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_PresentationField.M_PresentationField"));
    auto Make=[&](const TCHAR*Name,const TArray<FLinearColor>&Colors,float Z,UProceduralMeshComponent*& Mesh,UMaterialInstanceDynamic*& MID){
        Mesh=NewObject<UProceduralMeshComponent>(this,FName(Name));Mesh->SetupAttachment(RootComponent);Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetCastShadow(false);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->bUseAsOccluder=false;
        Mesh->CreateMeshSection_LinearColor(0,Vertices,Triangles,Normals,UV,Colors,TArray<FProcMeshTangent>(),false);Mesh->SetRelativeLocation(FVector(0,0,Z));Mesh->RegisterComponent();AddInstanceComponent(Mesh);MID=UMaterialInstanceDynamic::Create(Material,this);Mesh->SetMaterial(0,MID);
    };
    Make(TEXT("Continuous_Demand_Field"),HeatColors,0,ExploreHeat,ExploreHeatMaterial);Make(TEXT("Continuous_Region_Field"),RegionColors,-5,ExploreRegions,ExploreRegionMaterial);
}
