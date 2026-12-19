#include <d3d11_4.h>
#include <dxgi1_3.h>
#include <dcomp.h>
static volatile LONG gpuMode,gpuFailed,manualCPU,gpuReason;
static volatile LONG gpuTime,gpuCount,gpuMax;
static int renderW,renderH;
#define DX(x) do{HRESULT hdx=(x);if(FAILED(hdx)){gpuReason=hdx;return false;}}while(0)
struct Graphics{
 Ref<ID3D11Device> device;
 Ref<ID3D11DeviceContext> ctx;
 Ref<IMFDXGIDeviceManager> manager;
 Ref<ID3D11VideoDevice> vd;
 Ref<ID3D11VideoContext> vc;
 Ref<ID3D11VideoProcessorEnumerator> enumerator;
 Ref<ID3D11VideoProcessor> processor;
 Ref<IDXGISwapChain1> swap;
 Ref<IDCompositionDevice> composition;
 Ref<IDCompositionTarget> target;
 Ref<IDCompositionVisual> visual;
 bool connected=false;
 ~Graphics(){
  if(target.p&&composition.p){target->SetRoot(nullptr);composition->Commit();}
  gpuMode=0;
 }
 bool attach(IMFTransform *decoder){
  Ref<IMFAttributes> attr;
  DX(decoder->GetAttributes(attr.out()));
  UINT32 aware=0;DX(attr->GetUINT32(MF_SA_D3D11_AWARE,&aware));if(!aware)return false;
  D3D_FEATURE_LEVEL level;
  DX(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_VIDEO_SUPPORT|D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,device.out(),&level,ctx.out()));
  Ref<ID3D11Multithread> mt;
  DX(ctx->QueryInterface(IID_PPV_ARGS(mt.out())));mt->SetMultithreadProtected(TRUE);
  DX(device->QueryInterface(IID_PPV_ARGS(vd.out())));
  DX(ctx->QueryInterface(IID_PPV_ARGS(vc.out())));
  UINT cookie=0;
  DX(MFCreateDXGIDeviceManager(&cookie,manager.out()));
  DX(manager->ResetDevice(device.p,cookie));
  Ref<IDXGIDevice1> dx;
  DX(device->QueryInterface(IID_PPV_ARGS(dx.out())));dx->SetMaximumFrameLatency(1);
  Ref<IDXGIAdapter> adapter;Ref<IDXGIFactory2> factory;
  DX(dx->GetAdapter(adapter.out()));
  DX(adapter->GetParent(IID_PPV_ARGS(factory.out())));
  DXGI_SWAP_CHAIN_DESC1 sc={};
  sc.Width=renderW;sc.Height=renderH;sc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;sc.SampleDesc.Count=1;
  sc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sc.BufferCount=2;sc.Scaling=DXGI_SCALING_STRETCH;
  sc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;sc.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
  DX(factory->CreateSwapChainForComposition(device.p,&sc,nullptr,swap.out()));
  DX(DCompositionCreateDevice(dx.p,IID_PPV_ARGS(composition.out())));
  DX(composition->CreateTargetForHwnd(layer,TRUE,target.out()));
  DX(composition->CreateVisual(visual.out()));
  DX(visual->SetContent(swap.p));
  D3D11_VIDEO_PROCESSOR_CONTENT_DESC c={};
  c.InputFrameFormat=D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
  c.InputFrameRate=c.OutputFrameRate={60,1};
  c.InputWidth=W;c.InputHeight=H;c.OutputWidth=renderW;c.OutputHeight=renderH;
  c.Usage=D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
  DX(vd->CreateVideoProcessorEnumerator(&c,enumerator.out()));
  DX(vd->CreateVideoProcessor(enumerator.p,0,processor.out()));
  vc->VideoProcessorSetStreamAutoProcessingMode(processor.p,0,FALSE);
  vc->VideoProcessorSetStreamFrameFormat(processor.p,0,D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
  D3D11_VIDEO_PROCESSOR_COLOR_SPACE cs={};cs.YCbCr_Matrix=1;
  vc->VideoProcessorSetStreamColorSpace(processor.p,0,&cs);
  RECT src={0,0,W,H};
  int w=renderW,h=renderH,dw=w<h*16/9?w:h*16/9,dh=h<w*9/16?h:w*9/16;
  RECT dst={(w-dw)/2,(h-dh)/2,(w-dw)/2+dw,(h-dh)/2+dh};
  vc->VideoProcessorSetStreamSourceRect(processor.p,0,TRUE,&src);
  vc->VideoProcessorSetStreamDestRect(processor.p,0,TRUE,&dst);
  return bindDecoder(decoder);
 }
 bool bindDecoder(IMFTransform *decoder){
  DX(decoder->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,(ULONG_PTR)manager.p));return true;
 }
 bool present(IMFSample *sample,long long at){
  Ref<IMFMediaBuffer> buf;Ref<IMFDXGIBuffer> dx;
  Ref<ID3D11Texture2D> src,dst;UINT slice=0;
  DX(sample->GetBufferByIndex(0,buf.out()));DX(buf->QueryInterface(IID_PPV_ARGS(dx.out())));
  DX(dx->GetResource(IID_PPV_ARGS(src.out())));DX(dx->GetSubresourceIndex(&slice));
  D3D11_TEXTURE2D_DESC desc;src->GetDesc(&desc);
  if(desc.Format!=DXGI_FORMAT_NV12||desc.Width<W||desc.Height<H)return false;
  DX(swap->GetBuffer(0,IID_PPV_ARGS(dst.out())));
  D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC iv={};
  iv.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;iv.Texture2D.ArraySlice=slice;
  D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC ov={};
  ov.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
  Ref<ID3D11VideoProcessorInputView> in;Ref<ID3D11VideoProcessorOutputView> out;
  DX(vd->CreateVideoProcessorInputView(src.p,enumerator.p,&iv,in.out()));
  DX(vd->CreateVideoProcessorOutputView(dst.p,enumerator.p,&ov,out.out()));
  D3D11_VIDEO_PROCESSOR_STREAM stream={};stream.Enable=TRUE;stream.pInputSurface=in.p;
  DX(vc->VideoProcessorBlt(processor.p,out.p,0,1,&stream));
  DX(swap->Present(0,0));
  if(!connected){DX(target->SetRoot(visual.p));DX(composition->Commit());connected=true;}
  if(at){
   LONG dt=micros(at);
   if(dt>0&&dt<10000000){InterlockedExchangeAdd(&gpuTime,dt);InterlockedIncrement(&gpuCount);if(dt>gpuMax)InterlockedExchange(&gpuMax,dt);}
  }
  gpuMode=1;stage(7);InterlockedIncrement(&decoded);InterlockedIncrement((volatile LONG*)&shown);
  InterlockedIncrement((volatile LONG*)&drawn);PostMessageW(layer,WM_APP+3,0,0);
  return true;
 }
};
