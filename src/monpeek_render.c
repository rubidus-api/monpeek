#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#define COBJMACROS

#include <stdint.h>
#include <windows.h>

#include <initguid.h> /* define the interface IDs here; no uuid library */

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_3.h>

#include "monpeek_calc.h"
#include "monpeek_render.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#define MP_ACQUIRE_MS 33        /* longest wait for a new desktop image */
#define MP_LOST_GRACE_MS 2000u  /* keep the last GPU image this long before using GDI */
#define MP_RETRY_SOON_MS 250u   /* secure desktop, mode change */
#define MP_RETRY_LATER_MS 2000u /* device removed, too many duplications */
#define MP_NEVER UINT64_MAX
#define MP_GDI_SLOW_MS 20.0 /* CPU per frame above which smooth GDI scaling is given up */
#define MP_GDI_SAMPLE 16    /* frames per CPU sample: thread times tick every 15.6 ms */

#define MP_RELEASE(p)                          \
    do {                                       \
        if (p) {                               \
            IUnknown_Release((IUnknown *)(p)); \
            (p) = NULL;                        \
        }                                      \
    } while (0)

typedef HRESULT(WINAPI *MpCreateFactory)(REFIID, void **);

typedef enum { MP_DREW, MP_NOTHING, MP_LOST } MpFrameResult;

typedef struct {
    BOOL shown;
    MpPoint at;
    COLORREF color;
} MpCross;

/* Matches cbuffer C in mp_shader. */
typedef struct {
    float m[4];
    float off[2];
    float step[2];
    float color[4]; /* alpha 0 = sample the desktop */
} MpConstants;

typedef struct {
    ID3D11Device *dev;
    ID3D11DeviceContext *ctx;
    IDXGIOutput1 *output;
    IDXGIOutputDuplication *dup;
    IDXGISwapChain2 *swap;
    HANDLE latency;
    BOOL may_present; /* the latency wait was taken and not yet spent */
    ID3D11RenderTargetView *rtv;
    UINT swap_w, swap_h;
    ID3D11Texture2D *image; /* last desktop image */
    ID3D11ShaderResourceView *image_view;
    UINT image_w, image_h;
    DXGI_FORMAT image_format;
    BOOL have_image;
    int rotation;
    ID3D11VertexShader *vs;
    ID3D11PixelShader *ps;
    ID3D11SamplerState *sampler;
    ID3D11Buffer *constants;
} MpGpu;

typedef struct {
    HDC dc;
    HBITMAP bmp;
    HGDIOBJ old;
    int w, h;
    BOOL fast_scaling;
    int sampled;       /* frames since cpu_mark */
    uint64_t cpu_mark; /* thread CPU time, 100 ns units */
    double cpu_ms;     /* CPU per frame in the last sample */
} MpGdi;

struct MpRender {
    HWND parent, view;
    HANDLE thread, wake;

    SRWLOCK lock; /* guards the next four */
    MpRenderView next;
    BOOL redraw, reset, stop;

    volatile LONG has_frame;

    /* Render thread only. */
    HMODULE d3d11_dll, dxgi_dll, compiler_dll;
    PFN_D3D11_CREATE_DEVICE create_device;
    MpCreateFactory create_factory;
    pD3DCompile compile;
    MpRenderView v;
    MpCross cross; /* as last drawn */
    int mode;      /* -1 none yet, 0 GDI, 1 GPU */
    MpGpu gpu;
    MpGdi gdi;
#ifdef MP_BENCH
    UINT_PTR frames;
#endif
};

/* One triangle over the viewport. The pixel shader averages 4x4 bilinear samples
 * over the preview pixel's footprint, so 4K text shrinks without shimmering. */
static const char mp_shader[] = "cbuffer C : register(b0) { float4 m; float2 off; float2 stp; float4 color; };\n"
                                "Texture2D t : register(t0); SamplerState s : register(s0);\n"
                                "void vs(uint i : SV_VertexID, out float4 p : SV_Position, out float2 uv : TEXCOORD0) {\n"
                                "  uv = float2((i << 1) & 2, i & 2);\n"
                                "  p = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);\n"
                                "}\n"
                                "float4 ps(float4 p : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n"
                                "  if (color.a > 0) return color;\n"
                                "  float3 sum = 0;\n"
                                "  [unroll] for (int y = 0; y < 4; ++y) [unroll] for (int x = 0; x < 4; ++x) {\n"
                                "    float2 q = uv + (float2(x, y) - 1.5) * 0.25 * stp;\n"
                                "    float2 c = float2(dot(m.xy, q), dot(m.zw, q)) + off;\n"
                                "    sum += t.SampleLevel(s, c, 0).rgb;\n"
                                "  }\n"
                                "  return float4(sum / 16, 1);\n"
                                "}\n";

/* ---- shared by both paths ------------------------------------------------ */

static double mp_ms_since(LARGE_INTEGER from)
{
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    return (double)(now.QuadPart - from.QuadPart) * 1000.0 / (double)freq.QuadPart;
}

/* Sleeps until the wake event or the time is up. Ordinary waits round up to the
 * 15.6 ms system tick, which would halve a 30 fps pace. */
static void mp_pause(HANDLE wake, HANDLE timer, double ms)
{
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(ms * 10000.0) - 1;
    HANDLE both[2] = {wake, timer};
    if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE))
        WaitForMultipleObjects(2, both, FALSE, INFINITE);
    else
        WaitForSingleObject(wake, (DWORD)ms + 1u);
}

static BOOL mp_layout(const MpRenderView *v, MpRect *view, MpRect *mon)
{
    MpRect client = {0, 0, (int32_t)v->client_w, (int32_t)v->client_h};
    mon->left = (int32_t)v->monitor.left;
    mon->top = (int32_t)v->monitor.top;
    mon->right = (int32_t)v->monitor.right;
    mon->bottom = (int32_t)v->monitor.bottom;
    if (v->client_w <= 0 || v->client_h <= 0 || !v->device[0] || mon->right <= mon->left || mon->bottom <= mon->top)
        return FALSE;
    *view = mp_fit(client, mon->right - mon->left, mon->bottom - mon->top);
    return view->right > view->left && view->bottom > view->top;
}

static MpCross mp_cross_now(MpRect view, MpRect mon)
{
    MpCross c;
    ZeroMemory(&c, sizeof(c));
    POINT p = {0, 0};
    if (!GetCursorPos(&p) || !mp_screen_to_view(view, mon, (MpPoint){(int32_t)p.x, (int32_t)p.y}, &c.at))
        return c;
    c.shown = TRUE;
    c.color = RGB(255, 0, 0);
    if (GetAsyncKeyState(VK_MBUTTON) < 0)
        c.color = RGB(255, 255, 0);
    else if (GetAsyncKeyState(VK_RBUTTON) < 0)
        c.color = RGB(0, 0, 255);
    else if (GetAsyncKeyState(VK_LBUTTON) < 0)
        c.color = RGB(0, 255, 0);
    return c;
}

static BOOL mp_cross_same(const MpCross *a, const MpCross *b)
{
    return a->shown == b->shown &&
           (!a->shown || (a->at.x == b->at.x && a->at.y == b->at.y && a->color == b->color));
}

/* The crosshair as four bars: 3 px black backing, then the 1 px core. */
static void mp_cross_bars(const MpCross *c, UINT dpi, RECT bars[4])
{
    int len = MulDiv(8, (int)dpi, 96);
    int x = (int)c->at.x, y = (int)c->at.y;
    SetRect(&bars[0], x - len - 1, y - 1, x + len + 2, y + 2);
    SetRect(&bars[1], x - 1, y - len - 1, x + 2, y + len + 2);
    SetRect(&bars[2], x - len, y, x + len + 1, y + 1);
    SetRect(&bars[3], x, y - len, x + 1, y + len + 1);
}

static void mp_drew(MpRender *r, int mode, const MpCross *cross)
{
    r->cross = *cross;
    InterlockedExchange(&r->has_frame, 1);
    if (r->mode != mode) {
        r->mode = mode;
        PostMessageW(r->parent, MP_WM_RENDER_MODE, (WPARAM)mode, 0);
    }
#ifdef MP_BENCH
    SetPropW(r->parent, L"mp_frames", (HANDLE)++r->frames);
    SetPropW(r->parent, L"mp_mode", (HANDLE)(UINT_PTR)(mode + 1));
#endif
}

/* ---- GPU path ------------------------------------------------------------ */

static void mp_gpu_drop_duplication(MpGpu *g)
{
    MP_RELEASE(g->dup);
}

static void mp_gpu_close(MpGpu *g)
{
    mp_gpu_drop_duplication(g);
    MP_RELEASE(g->rtv);
    MP_RELEASE(g->image_view);
    MP_RELEASE(g->image);
    MP_RELEASE(g->vs);
    MP_RELEASE(g->ps);
    MP_RELEASE(g->sampler);
    MP_RELEASE(g->constants);
    MP_RELEASE(g->output);
    if (g->latency)
        CloseHandle(g->latency);
    if (g->ctx)
        ID3D11DeviceContext_ClearState(g->ctx);
    MP_RELEASE(g->swap);
    /* A window takes one flip-model swap chain at a time, and destruction is
     * deferred until a flush. */
    if (g->ctx)
        ID3D11DeviceContext_Flush(g->ctx);
    MP_RELEASE(g->ctx);
    MP_RELEASE(g->dev);
    ZeroMemory(g, sizeof(*g));
}

static BOOL mp_gpu_load(MpRender *r)
{
    if (r->create_device && r->create_factory && r->compile)
        return TRUE;
    if (!r->d3d11_dll)
        r->d3d11_dll = LoadLibraryExW(L"d3d11.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!r->dxgi_dll)
        r->dxgi_dll = LoadLibraryExW(L"dxgi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!r->compiler_dll)
        r->compiler_dll = LoadLibraryExW(L"d3dcompiler_47.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!r->d3d11_dll || !r->dxgi_dll || !r->compiler_dll)
        return FALSE;
    r->create_device =
        (PFN_D3D11_CREATE_DEVICE)(void (*)(void))GetProcAddress(r->d3d11_dll, "D3D11CreateDevice");
    r->create_factory = (MpCreateFactory)(void (*)(void))GetProcAddress(r->dxgi_dll, "CreateDXGIFactory1");
    r->compile = (pD3DCompile)(void (*)(void))GetProcAddress(r->compiler_dll, "D3DCompile");
    return r->create_device && r->create_factory && r->compile;
}

/* The adapter that drives the monitor: duplication works only from there. */
static HRESULT mp_gpu_find_output(IDXGIFactory2 *factory, const WCHAR *device, IDXGIAdapter1 **adapter,
                                  IDXGIOutput1 **output)
{
    IDXGIAdapter1 *a = NULL;
    for (UINT i = 0; IDXGIFactory2_EnumAdapters1(factory, i, &a) == S_OK; ++i) {
        IDXGIOutput *o = NULL;
        for (UINT j = 0; IDXGIAdapter1_EnumOutputs(a, j, &o) == S_OK; ++j) {
            DXGI_OUTPUT_DESC d;
            if (SUCCEEDED(IDXGIOutput_GetDesc(o, &d)) && !lstrcmpiW(d.DeviceName, device)) {
                HRESULT hr = IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput1, (void **)output);
                IDXGIOutput_Release(o);
                if (SUCCEEDED(hr))
                    *adapter = a;
                else
                    IDXGIAdapter1_Release(a);
                return hr;
            }
            IDXGIOutput_Release(o);
        }
        IDXGIAdapter1_Release(a);
    }
    return DXGI_ERROR_NOT_FOUND;
}

static HRESULT mp_gpu_shaders(MpRender *r, MpGpu *g)
{
    ID3DBlob *code = NULL;
    HRESULT hr = r->compile(mp_shader, sizeof(mp_shader) - 1u, NULL, NULL, NULL, "vs", "vs_4_0", 0, 0, &code, NULL);
    if (SUCCEEDED(hr))
        hr = ID3D11Device_CreateVertexShader(g->dev, ID3D10Blob_GetBufferPointer(code),
                                             ID3D10Blob_GetBufferSize(code), NULL, &g->vs);
    MP_RELEASE(code);
    if (FAILED(hr))
        return hr;
    hr = r->compile(mp_shader, sizeof(mp_shader) - 1u, NULL, NULL, NULL, "ps", "ps_4_0", 0, 0, &code, NULL);
    if (SUCCEEDED(hr))
        hr = ID3D11Device_CreatePixelShader(g->dev, ID3D10Blob_GetBufferPointer(code),
                                            ID3D10Blob_GetBufferSize(code), NULL, &g->ps);
    MP_RELEASE(code);
    if (FAILED(hr))
        return hr;

    D3D11_SAMPLER_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    hr = ID3D11Device_CreateSamplerState(g->dev, &sd, &g->sampler);
    if (FAILED(hr))
        return hr;

    D3D11_BUFFER_DESC bd;
    ZeroMemory(&bd, sizeof(bd));
    bd.ByteWidth = sizeof(MpConstants);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return ID3D11Device_CreateBuffer(g->dev, &bd, NULL, &g->constants);
}

static HRESULT mp_gpu_swap_chain(MpRender *r, MpGpu *g, IDXGIFactory2 *factory)
{
    DXGI_SWAP_CHAIN_DESC1 d;
    ZeroMemory(&d, sizeof(d));
    d.Width = (UINT)r->v.client_w;
    d.Height = (UINT)r->v.client_h;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    IDXGISwapChain1 *sc = NULL;
    HRESULT hr = IDXGIFactory2_CreateSwapChainForHwnd(factory, (IUnknown *)g->dev, r->view, &d, NULL, NULL, &sc);
    if (FAILED(hr))
        return hr;
    (void)IDXGIFactory2_MakeWindowAssociation(factory, r->view, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
    hr = IDXGISwapChain1_QueryInterface(sc, &IID_IDXGISwapChain2, (void **)&g->swap);
    IDXGISwapChain1_Release(sc);
    if (FAILED(hr))
        return hr;
    (void)IDXGISwapChain2_SetMaximumFrameLatency(g->swap, 1);
    g->latency = IDXGISwapChain2_GetFrameLatencyWaitableObject(g->swap);
    g->swap_w = d.Width;
    g->swap_h = d.Height;
    return S_OK;
}

static HRESULT mp_gpu_duplicate(MpGpu *g)
{
    HRESULT hr = IDXGIOutput1_DuplicateOutput(g->output, (IUnknown *)g->dev, &g->dup);
    if (FAILED(hr))
        return hr;
    DXGI_OUTDUPL_DESC d;
    IDXGIOutputDuplication_GetDesc(g->dup, &d);
    g->rotation = (int)d.Rotation;
    return S_OK;
}

/* Opens what is missing: everything, or just a lost duplication. */
static HRESULT mp_gpu_open(MpRender *r)
{
    static const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                               D3D_FEATURE_LEVEL_10_0};
    MpGpu *g = &r->gpu;
#ifdef MP_BENCH_NO_GPU
    return DXGI_ERROR_UNSUPPORTED;
#endif
    if (g->dev) {
        HRESULT again = mp_gpu_duplicate(g);
        if (SUCCEEDED(again) || again == E_ACCESSDENIED)
            return again;
        mp_gpu_close(g); /* the output may be stale: start over */
    }
    if (!mp_gpu_load(r))
        return DXGI_ERROR_UNSUPPORTED;

    IDXGIFactory2 *factory = NULL;
    IDXGIAdapter1 *adapter = NULL;
    HRESULT hr = r->create_factory(&IID_IDXGIFactory2, (void **)&factory);
    if (SUCCEEDED(hr))
        hr = mp_gpu_find_output(factory, r->v.device, &adapter, &g->output);
    if (SUCCEEDED(hr))
        hr = r->create_device((IDXGIAdapter *)adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL,
                              D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, &g->dev,
                              NULL, &g->ctx);
    if (SUCCEEDED(hr))
        hr = mp_gpu_duplicate(g); /* the likeliest refusal: ask before the rest */
    if (SUCCEEDED(hr))
        hr = mp_gpu_shaders(r, g);
    if (SUCCEEDED(hr))
        hr = mp_gpu_swap_chain(r, g, factory);
    MP_RELEASE(adapter);
    MP_RELEASE(factory);
    if (FAILED(hr))
        mp_gpu_close(g);
    return hr;
}

static uint64_t mp_gpu_retry_at(HRESULT hr, uint64_t now)
{
    switch (hr) {
    case E_ACCESSDENIED:         /* UAC prompt, lock screen */
    case DXGI_ERROR_ACCESS_LOST: /* desktop switch, mode change */
    case DXGI_ERROR_NOT_FOUND:   /* display list in flux */
        return now + MP_RETRY_SOON_MS;
    case DXGI_ERROR_DEVICE_REMOVED:
    case DXGI_ERROR_DEVICE_RESET:
    case DXGI_ERROR_SESSION_DISCONNECTED:
    case DXGI_ERROR_NOT_CURRENTLY_AVAILABLE:
        return now + MP_RETRY_LATER_MS;
    default:
        return MP_NEVER; /* until the display configuration changes */
    }
}

static HRESULT mp_gpu_keep_image(MpGpu *g, IDXGIResource *res)
{
    ID3D11Texture2D *tex = NULL;
    HRESULT hr = IDXGIResource_QueryInterface(res, &IID_ID3D11Texture2D, (void **)&tex);
    if (FAILED(hr))
        return hr;
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D_GetDesc(tex, &d);
    if (!g->image || d.Width != g->image_w || d.Height != g->image_h || d.Format != g->image_format) {
        MP_RELEASE(g->image_view);
        MP_RELEASE(g->image);
        g->have_image = FALSE;
        g->image_w = d.Width;
        g->image_h = d.Height;
        g->image_format = d.Format;
        d.MipLevels = 1;
        d.ArraySize = 1;
        d.SampleDesc.Count = 1;
        d.SampleDesc.Quality = 0;
        d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d.CPUAccessFlags = 0;
        d.MiscFlags = 0;
        hr = ID3D11Device_CreateTexture2D(g->dev, &d, NULL, &g->image);
        if (SUCCEEDED(hr))
            hr = ID3D11Device_CreateShaderResourceView(g->dev, (ID3D11Resource *)g->image, NULL, &g->image_view);
    }
    if (SUCCEEDED(hr))
        ID3D11DeviceContext_CopyResource(g->ctx, (ID3D11Resource *)g->image, (ID3D11Resource *)tex);
    ID3D11Texture2D_Release(tex);
    return hr;
}

static HRESULT mp_gpu_target(MpGpu *g, UINT w, UINT h)
{
    if (w != g->swap_w || h != g->swap_h) {
        ID3D11DeviceContext_OMSetRenderTargets(g->ctx, 0, NULL, NULL);
        MP_RELEASE(g->rtv);
        HRESULT hr = IDXGISwapChain2_ResizeBuffers(g->swap, 0, w, h, DXGI_FORMAT_UNKNOWN,
                                                   DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
        if (FAILED(hr))
            return hr;
        g->swap_w = w;
        g->swap_h = h;
    }
    if (g->rtv)
        return S_OK;
    ID3D11Texture2D *back = NULL;
    HRESULT hr = IDXGISwapChain2_GetBuffer(g->swap, 0, &IID_ID3D11Texture2D, (void **)&back);
    if (FAILED(hr))
        return hr;
    hr = ID3D11Device_CreateRenderTargetView(g->dev, (ID3D11Resource *)back, NULL, &g->rtv);
    ID3D11Texture2D_Release(back);
    return hr;
}

/* Fills a rectangle of the target with the desktop, or with constants->color. */
static void mp_gpu_fill(MpGpu *g, RECT area, const MpConstants *c)
{
    D3D11_VIEWPORT vp = {(float)area.left,
                         (float)area.top,
                         (float)(area.right - area.left),
                         (float)(area.bottom - area.top),
                         0.0f,
                         1.0f};
    ID3D11DeviceContext_UpdateSubresource(g->ctx, (ID3D11Resource *)g->constants, 0, NULL, c, 0, 0);
    ID3D11DeviceContext_RSSetViewports(g->ctx, 1, &vp);
    ID3D11DeviceContext_Draw(g->ctx, 3, 0);
}

static HRESULT mp_gpu_draw(MpRender *r, MpRect view, MpRect mon, const MpCross *cross)
{
    static const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    MpGpu *g = &r->gpu;
    HRESULT hr = mp_gpu_target(g, (UINT)r->v.client_w, (UINT)r->v.client_h);
    if (FAILED(hr))
        return hr;

    ID3D11DeviceContext_OMSetRenderTargets(g->ctx, 1, &g->rtv, NULL);
    ID3D11DeviceContext_ClearRenderTargetView(g->ctx, g->rtv, black);
    ID3D11DeviceContext_IASetPrimitiveTopology(g->ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(g->ctx, g->vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(g->ctx, g->ps, NULL, 0);
    ID3D11DeviceContext_PSSetSamplers(g->ctx, 0, 1, &g->sampler);
    ID3D11DeviceContext_PSSetConstantBuffers(g->ctx, 0, 1, &g->constants);
    ID3D11DeviceContext_PSSetShaderResources(g->ctx, 0, 1, &g->image_view);

    MpConstants c;
    ZeroMemory(&c, sizeof(c));
    int32_t vw = view.right - view.left, vh = view.bottom - view.top;
    mp_rotation_uv(g->rotation, c.m, c.off);
    c.step[0] = mp_sample_spread(vw, mon.right - mon.left) / (float)vw;
    c.step[1] = mp_sample_spread(vh, mon.bottom - mon.top) / (float)vh;
    RECT area = {view.left, view.top, view.right, view.bottom};
    mp_gpu_fill(g, area, &c);

    if (cross->shown) {
        RECT bars[4];
        mp_cross_bars(cross, r->v.dpi, bars);
        c.color[3] = 1.0f;
        mp_gpu_fill(g, bars[0], &c);
        mp_gpu_fill(g, bars[1], &c);
        c.color[0] = (float)GetRValue(cross->color) / 255.0f;
        c.color[1] = (float)GetGValue(cross->color) / 255.0f;
        c.color[2] = (float)GetBValue(cross->color) / 255.0f;
        mp_gpu_fill(g, bars[2], &c);
        mp_gpu_fill(g, bars[3], &c);
    }
    hr = IDXGISwapChain2_Present(g->swap, 1, 0);
    g->may_present = FALSE;
    return hr;
}

static MpFrameResult mp_gpu_frame(MpRender *r, BOOL redraw, HRESULT *error)
{
    MpGpu *g = &r->gpu;
    MpRect view, mon;
    if (!mp_layout(&r->v, &view, &mon)) {
        WaitForSingleObject(r->wake, MP_ACQUIRE_MS);
        return MP_NOTHING;
    }
    /* Wait for the display first, then take the newest image: lowest latency. */
    if (!g->may_present && g->latency) {
        if (WaitForSingleObject(g->latency, 100) != WAIT_OBJECT_0)
            return MP_NOTHING;
        g->may_present = TRUE;
    }

    DXGI_OUTDUPL_FRAME_INFO info;
    IDXGIResource *res = NULL;
    ZeroMemory(&info, sizeof(info));
    HRESULT hr = IDXGIOutputDuplication_AcquireNextFrame(g->dup, redraw && g->have_image ? 0 : MP_ACQUIRE_MS, &info, &res);
    BOOL fresh = FALSE;
    if (SUCCEEDED(hr)) {
        /* The first image can arrive without a present time; keep taking images
         * until a real one has been seen. */
        if (info.LastPresentTime.QuadPart != 0 || !g->have_image) {
            hr = mp_gpu_keep_image(g, res);
            fresh = SUCCEEDED(hr);
            if (fresh && info.LastPresentTime.QuadPart != 0)
                g->have_image = TRUE;
        }
        MP_RELEASE(res);
        HRESULT released = IDXGIOutputDuplication_ReleaseFrame(g->dup);
        if (SUCCEEDED(hr))
            hr = released;
    } else if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        hr = S_OK;
    }
    if (FAILED(hr)) {
        *error = hr;
        return MP_LOST;
    }

    MpCross cross = mp_cross_now(view, mon);
    if (!g->image_view || (!fresh && !redraw && mp_cross_same(&cross, &r->cross)))
        return MP_NOTHING;
    hr = mp_gpu_draw(r, view, mon, &cross);
    if (FAILED(hr)) {
        *error = hr;
        return MP_LOST;
    }
    mp_drew(r, 1, &cross);
    return MP_DREW;
}

/* ---- GDI path ------------------------------------------------------------ */

static void mp_gdi_free(MpGdi *g)
{
    if (g->dc) {
        if (g->old)
            SelectObject(g->dc, g->old);
        DeleteDC(g->dc);
    }
    if (g->bmp)
        DeleteObject(g->bmp);
    ZeroMemory(g, sizeof(*g));
}

static BOOL mp_gdi_buffer(MpGdi *g, HDC like, int w, int h)
{
    if (g->dc && g->w == w && g->h == h)
        return TRUE;
    mp_gdi_free(g);
    g->dc = CreateCompatibleDC(like);
    g->bmp = CreateCompatibleBitmap(like, w, h);
    if (g->dc && g->bmp)
        g->old = SelectObject(g->dc, g->bmp);
    if (!g->old) {
        mp_gdi_free(g);
        return FALSE;
    }
    g->w = w;
    g->h = h;
    return TRUE;
}

static void mp_gdi_bar(HDC dc, const RECT *r, COLORREF color)
{
    SetDCBrushColor(dc, color);
    FillRect(dc, r, (HBRUSH)GetStockObject(DC_BRUSH));
}

static uint64_t mp_thread_cpu(void)
{
    FILETIME made, ended, k, u;
    if (!GetThreadTimes(GetCurrentThread(), &made, &ended, &k, &u))
        return 0;
    return (((uint64_t)k.dwHighDateTime << 32) | k.dwLowDateTime) +
           (((uint64_t)u.dwHighDateTime << 32) | u.dwLowDateTime);
}

/* CPU time, not elapsed time: reading the screen also waits for the desktop's
 * next refresh, which costs nothing. */
static void mp_gdi_sample(MpGdi *g)
{
    if (g->sampled++ == 0) {
        g->cpu_mark = mp_thread_cpu();
    } else if (g->sampled > MP_GDI_SAMPLE) {
        g->cpu_ms = (double)(mp_thread_cpu() - g->cpu_mark) / 10000.0 / MP_GDI_SAMPLE;
        g->sampled = 0;
        if (g->cpu_ms > MP_GDI_SLOW_MS)
            g->fast_scaling = TRUE; /* until the size or monitor changes */
    }
}

static void mp_gdi_frame(MpRender *r)
{
    MpGdi *g = &r->gdi;
    MpRect view, mon;
    if (!mp_layout(&r->v, &view, &mon))
        return;
    HDC out = GetDC(r->parent);
    HDC screen = GetDC(NULL);
    if (out && screen && mp_gdi_buffer(g, out, r->v.client_w, r->v.client_h)) {
        RECT all = {0, 0, r->v.client_w, r->v.client_h};
        FillRect(g->dc, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
        SetStretchBltMode(g->dc, g->fast_scaling ? COLORONCOLOR : HALFTONE);
        SetBrushOrgEx(g->dc, 0, 0, NULL);
        StretchBlt(g->dc, view.left, view.top, view.right - view.left, view.bottom - view.top, screen, mon.left,
                   mon.top, mon.right - mon.left, mon.bottom - mon.top, SRCCOPY);
        MpCross cross = mp_cross_now(view, mon);
        if (cross.shown) {
            RECT bars[4];
            mp_cross_bars(&cross, r->v.dpi, bars);
            mp_gdi_bar(g->dc, &bars[0], RGB(0, 0, 0));
            mp_gdi_bar(g->dc, &bars[1], RGB(0, 0, 0));
            mp_gdi_bar(g->dc, &bars[2], cross.color);
            mp_gdi_bar(g->dc, &bars[3], cross.color);
        }
        BitBlt(out, 0, r->v.top, r->v.client_w, r->v.client_h, g->dc, 0, 0, SRCCOPY);
        GdiFlush();
        mp_gdi_sample(g);
        mp_drew(r, 0, &cross);
    }
    if (screen)
        ReleaseDC(NULL, screen);
    if (out)
        ReleaseDC(r->parent, out);
}

/* ---- the thread ---------------------------------------------------------- */

static DWORD WINAPI mp_render_main(LPVOID param)
{
    MpRender *r = (MpRender *)param;
    BOOL redraw = TRUE;
    uint64_t retry_at = 0, gpu_ok_at = 0;
    LARGE_INTEGER last;
    ZeroMemory(&last, sizeof(last));
    /* NULL before Windows 10 1803: mp_pause then uses ordinary waits. */
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);

    for (;;) {
        AcquireSRWLockExclusive(&r->lock);
        BOOL stop = r->stop, reset = r->reset;
        redraw = redraw || r->redraw;
        r->redraw = r->reset = FALSE;
        r->v = r->next;
        ReleaseSRWLockExclusive(&r->lock);
        if (stop)
            break;
        if (reset) {
            mp_gpu_close(&r->gpu);
            mp_gdi_free(&r->gdi);
            retry_at = gpu_ok_at = 0;
            redraw = TRUE;
        }

        BOOL gpu = r->gpu.dup != NULL;
        int interval = mp_frame_interval_ms(r->v.visible, r->v.covered, r->v.on_shown_monitor, gpu);
#ifdef MP_BENCH_UNCAPPED
        if (r->v.visible)
            interval = mp_frame_interval_ms(1, 0, 0, gpu);
#endif
        if (interval < 0) {
            mp_gpu_drop_duplication(&r->gpu); /* let Windows use overlays again */
            redraw = TRUE;
            WaitForSingleObject(r->wake, INFINITE);
            continue;
        }

        uint64_t now = GetTickCount64();
        if (!gpu && now >= retry_at && r->v.device[0] && r->v.client_w > 0 && r->v.client_h > 0) {
            HRESULT hr = mp_gpu_open(r);
            if (SUCCEEDED(hr)) {
                redraw = TRUE;
                gpu_ok_at = now;
                continue;
            }
            retry_at = mp_gpu_retry_at(hr, now);
        }

        if (!gpu && r->gdi.cpu_ms > (double)interval / 2.0)
            interval = (int)(r->gdi.cpu_ms * 2.0); /* never more than half of one core */
        double since = mp_ms_since(last);
        if (interval > 0 && since < (double)interval && (!redraw || !gpu)) {
            mp_pause(r->wake, timer, (double)interval - since);
            continue;
        }

        QueryPerformanceCounter(&last);
        if (gpu) {
            HRESULT error = S_OK;
            MpFrameResult result = mp_gpu_frame(r, redraw, &error);
            if (result == MP_LOST) {
                if (error == DXGI_ERROR_ACCESS_LOST)
                    mp_gpu_drop_duplication(&r->gpu);
                else
                    mp_gpu_close(&r->gpu);
                /* A lost duplication usually reopens at once. */
                retry_at = error == DXGI_ERROR_ACCESS_LOST ? 0 : now + MP_RETRY_LATER_MS;
            } else {
                gpu_ok_at = now;
                if (result == MP_DREW)
                    redraw = FALSE;
            }
        } else if (gpu_ok_at != 0 && now - gpu_ok_at < MP_LOST_GRACE_MS) {
            WaitForSingleObject(r->wake, 50);
        } else {
            mp_gdi_frame(r);
            redraw = FALSE;
        }
    }

    mp_gpu_close(&r->gpu);
    mp_gdi_free(&r->gdi);
    if (timer)
        CloseHandle(timer);
    if (r->compiler_dll)
        FreeLibrary(r->compiler_dll);
    if (r->d3d11_dll)
        FreeLibrary(r->d3d11_dll);
    if (r->dxgi_dll)
        FreeLibrary(r->dxgi_dll);
    return 0;
}

/* ---- called from the window's thread ------------------------------------- */

MpRender *mp_render_start(HWND parent, HWND view)
{
    MpRender *r = (MpRender *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*r));
    if (!r)
        return NULL;
    r->parent = parent;
    r->view = view;
    r->mode = -1;
    InitializeSRWLock(&r->lock);
    r->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (r->wake)
        r->thread = CreateThread(NULL, 0, mp_render_main, r, 0, NULL);
    if (!r->thread) {
        if (r->wake)
            CloseHandle(r->wake);
        HeapFree(GetProcessHeap(), 0, r);
        return NULL;
    }
    return r;
}

static BOOL mp_render_view_same(const MpRenderView *a, const MpRenderView *b)
{
    return !lstrcmpW(a->device, b->device) && EqualRect(&a->monitor, &b->monitor) && a->top == b->top &&
           a->client_w == b->client_w &&
           a->client_h == b->client_h && a->dpi == b->dpi && a->visible == b->visible && a->covered == b->covered &&
           a->on_shown_monitor == b->on_shown_monitor;
}

void mp_render_update(MpRender *r, const MpRenderView *v)
{
    if (!r || !v)
        return;
    AcquireSRWLockExclusive(&r->lock);
    BOOL changed = !mp_render_view_same(&r->next, v);
    if (changed) {
        if (lstrcmpW(r->next.device, v->device) || !EqualRect(&r->next.monitor, &v->monitor))
            r->reset = TRUE;
        r->next = *v;
        r->redraw = TRUE;
    }
    ReleaseSRWLockExclusive(&r->lock);
    if (changed)
        SetEvent(r->wake);
}

void mp_render_redraw(MpRender *r)
{
    if (!r)
        return;
    AcquireSRWLockExclusive(&r->lock);
    r->redraw = TRUE;
    ReleaseSRWLockExclusive(&r->lock);
    SetEvent(r->wake);
}

void mp_render_reset(MpRender *r)
{
    if (!r)
        return;
    AcquireSRWLockExclusive(&r->lock);
    r->reset = TRUE;
    ReleaseSRWLockExclusive(&r->lock);
    SetEvent(r->wake);
}

BOOL mp_render_has_frame(const MpRender *r)
{
    return r && r->has_frame != 0;
}

void mp_render_stop(MpRender *r)
{
    if (!r)
        return;
    AcquireSRWLockExclusive(&r->lock);
    r->stop = TRUE;
    ReleaseSRWLockExclusive(&r->lock);
    SetEvent(r->wake);

    /* DXGI may send messages to the window while the swap chain goes away, so
     * keep answering them instead of blocking. */
    uint64_t deadline = GetTickCount64() + 5000u;
    for (;;) {
        uint64_t now = GetTickCount64();
        if (now >= deadline)
            return; /* a hung driver: leak it, the process is exiting */
        DWORD w = MsgWaitForMultipleObjects(1, &r->thread, FALSE, (DWORD)(deadline - now), QS_SENDMESSAGE);
        if (w != WAIT_OBJECT_0 + 1)
            break;
        MSG m;
        PeekMessageW(&m, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
    if (WaitForSingleObject(r->thread, 0) != WAIT_OBJECT_0)
        return;
    CloseHandle(r->thread);
    CloseHandle(r->wake);
    HeapFree(GetProcessHeap(), 0, r);
}
