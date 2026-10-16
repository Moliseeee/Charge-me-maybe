#include "LabBackdropComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshSceneProxy.h"

namespace {
class FLabBackdropProxy final : public FStaticMeshSceneProxy {
public:
    explicit FLabBackdropProxy(UStaticMeshComponent* Component):FStaticMeshSceneProxy(Component,false){}
    virtual bool CanBeOccluded()const override{return false;}
};
}
FPrimitiveSceneProxy* ULabBackdropComponent::CreateSceneProxy(){
    return GetStaticMesh()&&GetStaticMesh()->GetRenderData()?new FLabBackdropProxy(this):nullptr;
}
