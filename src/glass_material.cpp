#include "glass_material.h"
#include "graphics_failure.h"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>
namespace fpv
{
using Microsoft::WRL::ComPtr;
namespace
{
constexpr char source[] = R"hlsl(
cbuffer Material : register(b0) { float2 resolution; float strength; float padding; };
struct Vertex { float4 position : SV_Position; float2 uv : TEXCOORD0; };
Vertex vertex_main(uint id : SV_VertexID) {
    Vertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2,-2) + float2(-1,1), 0, 1);
    return v;
}
float4 pixel_main(Vertex v) : SV_Target {
    float2 p = v.uv;
    // Broad, blurred light fields and extremely fine frosting, without a moving glow.
    float2 a = (p-float2(.12,.06))*float2(1.05,1.35);
    float2 b = (p-float2(.93,.92))*float2(1.35,1.05);
    float cool = exp(-dot(a,a)*3.2);
    float warm = exp(-dot(b,b)*4.0);
    float reflection = exp(-pow((p.x+p.y*.32-.48)*2.7,2));
    float grain = frac(sin(dot(floor(p*resolution),float2(12.9898,78.233)))*43758.5453)-.5;
    float3 base = float3(.108,.132,.170);
    float3 light = cool*float3(.026,.034,.044) + warm*float3(.019,.017,.016)
                 + reflection*float3(.011,.013,.016) + grain*.0018;
    return float4(base + saturate(strength)*light,1);
}
)hlsl";
void checked(HRESULT result) { if(FAILED(result)) throw GraphicsFailure(result,"glass material"); }
}
struct GlassMaterial::Impl
{
    ComPtr<ID3D11Device> owner;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11RasterizerState> raster;
    bool disabled{};
    void initialize(ID3D11Device* device)
    {
        if(owner.Get()==device && vertex) return;
        owner=device;
        ComPtr<ID3DBlob> vs,ps,error;
        checked(D3DCompile(source,sizeof(source)-1,"AerisFPV glass",nullptr,nullptr,"vertex_main","vs_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vs,&error));
        checked(D3DCompile(source,sizeof(source)-1,"AerisFPV glass",nullptr,nullptr,"pixel_main","ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&ps,&error));
        checked(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertex));
        checked(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixel));
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth=16; buffer.Usage=D3D11_USAGE_DEFAULT; buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        checked(device->CreateBuffer(&buffer,nullptr,&constants));
        D3D11_RASTERIZER_DESC description{};
        description.FillMode=D3D11_FILL_SOLID; description.CullMode=D3D11_CULL_NONE; description.DepthClipEnable=TRUE;
        checked(device->CreateRasterizerState(&description,&raster));
    }
};
GlassMaterial::GlassMaterial() : impl_(std::make_unique<Impl>()) {}
GlassMaterial::~GlassMaterial()=default;
void GlassMaterial::reset() { impl_=std::make_unique<Impl>(); }
bool GlassMaterial::draw(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11RenderTargetView* target,int width,int height,float strength) noexcept
{
    if(impl_->disabled || !device || !context || !target || width<=0 || height<=0) return false;
    try
    {
        impl_->initialize(device);
        const float values[]={float(width),float(height),std::clamp(strength,0.f,1.f),0};
        context->UpdateSubresource(impl_->constants.Get(),0,nullptr,values,0,0);
        const D3D11_VIEWPORT viewport{0,0,float(width),float(height),0,1};
        context->RSSetViewports(1,&viewport);
        context->RSSetState(impl_->raster.Get());
        context->OMSetRenderTargets(1,&target,nullptr);
        context->OMSetBlendState(nullptr,nullptr,0xffffffff);
        context->OMSetDepthStencilState(nullptr,0);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(impl_->vertex.Get(),nullptr,0);
        context->GSSetShader(nullptr,nullptr,0);
        context->PSSetShader(impl_->pixel.Get(),nullptr,0);
        auto* constants=impl_->constants.Get();
        context->PSSetConstantBuffers(0,1,&constants);
        context->Draw(3,0);
        return true;
    }
    catch(...) { impl_->disabled=true; return false; }
}
const std::string& launcher_glass_pixels(int width,int height) noexcept
{
    struct Cache
    {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        GlassMaterial glass;
        int width{},height{};
        bool disabled{};
        std::string pixels;
    };
    thread_local Cache cache;
    try
    {
        if(cache.disabled || width<=0 || height<=0 || width>4096 || height>4096) return cache.pixels;
        if(cache.width==width && cache.height==height) return cache.pixels;
        if(!cache.device)
        {
            auto result=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr,0,D3D11_SDK_VERSION,&cache.device,nullptr,&cache.context);
            if(FAILED(result))
            {
                cache.device.Reset(); cache.context.Reset();
                result=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    nullptr,0,D3D11_SDK_VERSION,&cache.device,nullptr,&cache.context);
            }
            checked(result);
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=UINT(width); desc.Height=UINT(height); desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM; desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> texture,readback;
        ComPtr<ID3D11RenderTargetView> target;
        checked(cache.device->CreateTexture2D(&desc,nullptr,&texture));
        checked(cache.device->CreateRenderTargetView(texture.Get(),nullptr,&target));
        if(!cache.glass.draw(cache.device.Get(),cache.context.Get(),target.Get(),width,height,1)) throw std::runtime_error("glass shader unavailable");
        cache.context->OMSetRenderTargets(0,nullptr,nullptr);
        desc.Usage=D3D11_USAGE_STAGING; desc.BindFlags=0; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        checked(cache.device->CreateTexture2D(&desc,nullptr,&readback));
        cache.context->CopyResource(readback.Get(),texture.Get());
        cache.context->Flush();
        D3D11_MAPPED_SUBRESOURCE map{};
        checked(map_graphics_readback([&]{return cache.context->Map(readback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&map);},std::chrono::milliseconds(20)));
        std::string pixels(size_t(width)*height*4,'\0');
        for(int y=0;y<height;++y) std::memcpy(pixels.data()+size_t(y)*width*4,static_cast<const char*>(map.pData)+size_t(y)*map.RowPitch,size_t(width)*4);
        cache.context->Unmap(readback.Get(),0);
        cache.pixels=std::move(pixels); cache.width=width; cache.height=height;
    }
    catch(...) { cache.pixels.clear(); cache.disabled=true; }
    return cache.pixels;
}
}
