#include "LabGlassRenderer.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"
#include "PixelShaderUtils.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "RenderingThread.h"
#include "RenderDeferredCleanup.h"

class FLabLiquidGlassPS : public FGlobalShader {
public:
    DECLARE_GLOBAL_SHADER(FLabLiquidGlassPS);
    SHADER_USE_PARAMETER_STRUCT(FLabLiquidGlassPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,Background)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,FrostedBackground)
        SHADER_PARAMETER_SAMPLER(SamplerState,BackgroundSampler)
        SHADER_PARAMETER(FVector4f,GlassRect)
        SHADER_PARAMETER(FVector4f,SampleRect)
        SHADER_PARAMETER(FVector4f,GlassState)
        SHADER_PARAMETER(FVector4f,GlassOptics)
        SHADER_PARAMETER(FVector2f,Pointer)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P){return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);}
};
IMPLEMENT_GLOBAL_SHADER(FLabLiquidGlassPS,"/LabGlass/LiquidGlass.usf","MainPS",SF_Pixel);

class FLabGlassBlurPS : public FGlobalShader {
public:
    DECLARE_GLOBAL_SHADER(FLabGlassBlurPS);
    SHADER_USE_PARAMETER_STRUCT(FLabGlassBlurPS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D,BlurInput)
        SHADER_PARAMETER_SAMPLER(SamplerState,BlurSampler)
        SHADER_PARAMETER(FVector4f,FilterInfo)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P){return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);}
};
IMPLEMENT_GLOBAL_SHADER(FLabGlassBlurPS,"/LabGlass/LiquidGlass.usf","BlurPS",SF_Pixel);

namespace {
class FLabGlassDrawer final : public ICustomSlateElement {
public:
    FLabGlassPaint Paint;
    virtual void Draw_RenderThread(FRDGBuilder& Graph,const FDrawPassInputs& Inputs)override{
        if(!Inputs.OutputTexture||Inputs.OutputTexture->Desc.NumSamples!=1)return;
        const FIntPoint Extent=Inputs.OutputTexture->Desc.Extent;const FVector2f Offset=Inputs.ElementsOffset;
        const FVector4f Rect=Paint.Rect+FVector4f(Offset.X,Offset.Y,Offset.X,Offset.Y);
        const FVector4f Clip=Paint.Clip+FVector4f(Offset.X,Offset.Y,Offset.X,Offset.Y);
        FIntRect View(FMath::Max3(0,FMath::FloorToInt(Rect.X),FMath::FloorToInt(Clip.X)),FMath::Max3(0,FMath::FloorToInt(Rect.Y),FMath::FloorToInt(Clip.Y)),
                      FMath::Min3(Extent.X,FMath::CeilToInt(Rect.Z),FMath::CeilToInt(Clip.Z)),FMath::Min3(Extent.Y,FMath::CeilToInt(Rect.W),FMath::CeilToInt(Clip.W)));
        if(View.Width()<=0||View.Height()<=0)return;
        // Copy only this control's small footprint, with a halo for refraction.
        // Never read and write the same render target in the optical shader.
        const int Halo=FMath::CeilToInt(32*Paint.Scale);
        FIntRect Copy(FMath::Max(0,View.Min.X-Halo),FMath::Max(0,View.Min.Y-Halo),FMath::Min(Extent.X,View.Max.X+Halo),FMath::Min(Extent.Y,View.Max.Y+Halo));
        auto Desc=FRDGTextureDesc::Create2D(Copy.Size(),Inputs.OutputTexture->Desc.Format,FClearValueBinding::None,ETextureCreateFlags::ShaderResource|(Inputs.OutputTexture->Desc.Flags&ETextureCreateFlags::SRGB));
        auto* Background=Graph.CreateTexture(Desc,TEXT("LabGlass.Background"));
        FRHICopyTextureInfo CopyInfo;CopyInfo.SourcePosition=FIntVector(Copy.Min.X,Copy.Min.Y,0);CopyInfo.Size=FIntVector(Copy.Width(),Copy.Height(),1);
        AddCopyTexturePass(Graph,Inputs.OutputTexture,Background,CopyInfo);
        FRDGTextureRef Frost=Background;
        if(Paint.Panel){
            // The four large surfaces share the scattering stage with their
            // child controls. Quiet list rows do not repeat the blur.
            const FIntPoint BlurSize(FMath::Max(1,(Copy.Width()+1)/2),FMath::Max(1,(Copy.Height()+1)/2));
            auto BlurDesc=FRDGTextureDesc::Create2D(BlurSize,Desc.Format,FClearValueBinding::None,Desc.Flags|ETextureCreateFlags::RenderTargetable);
            auto* Horizontal=Graph.CreateTexture(BlurDesc,TEXT("LabGlass.BlurHorizontal"));
            auto* Vertical=Graph.CreateTexture(BlurDesc,TEXT("LabGlass.BlurVertical"));
            TShaderMapRef<FLabGlassBlurPS> BlurShader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
            for(int Axis=0;Axis<2;++Axis){
                auto* B=Graph.AllocParameters<FLabGlassBlurPS::FParameters>();B->BlurInput=Axis?Horizontal:Background;
                B->BlurSampler=TStaticSamplerState<SF_Bilinear,AM_Clamp,AM_Clamp>::GetRHI();
                B->FilterInfo=FVector4f(1.f/BlurSize.X,1.f/BlurSize.Y,Axis?0.f:5.5f*Paint.Scale/Copy.Width(),Axis?5.5f*Paint.Scale/Copy.Height():0.f);
                B->RenderTargets[0]=FRenderTargetBinding(Axis?Vertical:Horizontal,ERenderTargetLoadAction::ENoAction);
                FPixelShaderUtils::AddFullscreenPass(Graph,GetGlobalShaderMap(GMaxRHIFeatureLevel),RDG_EVENT_NAME("LabGlass.Scattering"),BlurShader,B,FIntRect(FIntPoint::ZeroValue,BlurSize));
            }
            Frost=Vertical;
        }
        auto* P=Graph.AllocParameters<FLabLiquidGlassPS::FParameters>();
        P->Background=Background;P->FrostedBackground=Frost;P->BackgroundSampler=TStaticSamplerState<SF_Bilinear,AM_Clamp,AM_Clamp>::GetRHI();
        P->GlassRect=FVector4f(Rect.X,Rect.Y,Rect.Z-Rect.X,Rect.W-Rect.Y);
        P->SampleRect=FVector4f(Copy.Min.X,Copy.Min.Y,1.f/Copy.Width(),1.f/Copy.Height());
        P->GlassState=FVector4f(Paint.Hover,Paint.Press,Paint.Selected,Paint.Panel?1.f:0.f);
        const float Radius=Paint.Panel?22.f:FMath::Min(15.f,(Rect.W-Rect.Y)/Paint.Scale*.5f);
        P->GlassOptics=FVector4f(Radius*Paint.Scale,Paint.Scale,Paint.Refraction?1.f:0.f,Paint.Opacity);
        P->Pointer=Paint.Pointer+Offset;
        P->RenderTargets[0]=FRenderTargetBinding(Inputs.OutputTexture,ERenderTargetLoadAction::ELoad);
        TShaderMapRef<FLabLiquidGlassPS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
        FPixelShaderUtils::AddFullscreenPass(Graph,GetGlobalShaderMap(GMaxRHIFeatureLevel),RDG_EVENT_NAME("LabGlass.Lensing"),Shader,P,View,
            TStaticBlendState<CW_RGBA,BO_Add,BF_SourceAlpha,BF_InverseSourceAlpha,BO_Add,BF_Zero,BF_One>::GetRHI());
    }
};
class FDeferredGlassDelete final : public FDeferredCleanupInterface {
public:
    explicit FDeferredGlassDelete(ICustomSlateElement* In):Drawer(In){}
    virtual ~FDeferredGlassDelete()override{delete Drawer;}
private:ICustomSlateElement* Drawer;
};
}
TSharedRef<ICustomSlateElement,ESPMode::ThreadSafe> MakeLabGlassDrawer(){
    // Station/vehicle rows are rebuilt during replay. Slate render batches keep
    // raw custom-drawer pointers, so widget destruction must retire the drawer
    // after the queued frame has completed, not immediately on the game thread.
    TSharedPtr<ICustomSlateElement,ESPMode::ThreadSafe> Drawer=MakeShareable(static_cast<ICustomSlateElement*>(new FLabGlassDrawer()),[](ICustomSlateElement* Raw){BeginCleanup(new FDeferredGlassDelete(Raw));});
    return Drawer.ToSharedRef();
}
void UpdateLabGlassDrawer(const TSharedRef<ICustomSlateElement,ESPMode::ThreadSafe>& Drawer,const FLabGlassPaint& Paint){
    // This command precedes the frame's Slate draw command; the render thread
    // never races the game-thread widget or its changing hover attributes.
    ENQUEUE_RENDER_COMMAND(LabGlassPaint)([Drawer,Paint](FRHICommandListImmediate&){static_cast<FLabGlassDrawer&>(Drawer.Get()).Paint=Paint;});
}
