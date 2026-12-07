#include "BoardPch.hpp"
// UiNekoWidget.cpp - WIC 解码内嵌 5 帧异瞳猫猫 + D2D 呼吸浮动与点击摸头弹跳
#include "UiNekoWidget.hpp"
#include "BoardResource.h"
#include "Theme.hpp"

#include <wincodec.h>
#include <objbase.h>
#include <cmath>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace {
    ID2D1Bitmap* LoadPngResourceBitmap(HRT rt, UINT resId) {
        if (!rt) return nullptr;
        HMODULE mod = GetModuleHandleW(nullptr);
        HRSRC rs = FindResourceW(mod, MAKEINTRESOURCEW(resId), RT_RCDATA);
        if (!rs) return nullptr;
        const DWORD sz = SizeofResource(mod, rs);
        HGLOBAL hg = LoadResource(mod, rs);
        if (!hg || sz == 0) return nullptr;
        const void* ptr = LockResource(hg);
        if (!ptr) return nullptr;

        HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sz);
        if (!mem) return nullptr;
        if (void* dst = GlobalLock(mem)) {
            memcpy(dst, ptr, sz);
            GlobalUnlock(mem);
        } else {
            GlobalFree(mem);
            return nullptr;
        }

        IStream* stream = nullptr;
        if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &stream)) || !stream) {
            GlobalFree(mem);
            return nullptr;
        }

        ID2D1Bitmap* bmp = nullptr;
        IWICImagingFactory* wic = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) && wic) {
            IWICBitmapDecoder* dec = nullptr;
            if (SUCCEEDED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &dec)) && dec) {
                IWICBitmapFrameDecode* frame = nullptr;
                if (SUCCEEDED(dec->GetFrame(0, &frame)) && frame) {
                    IWICFormatConverter* conv = nullptr;
                    if (SUCCEEDED(wic->CreateFormatConverter(&conv)) && conv) {
                        if (SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                                       WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                            rt->CreateBitmapFromWicBitmap(conv, nullptr, &bmp);
                        }
                        conv->Release();
                    }
                    frame->Release();
                }
                dec->Release();
            }
            wic->Release();
        }
        stream->Release();
        return bmp;
    }
} // namespace

class NekoWidgetCtl : public VertexUIControl {
public:
    enum Frame { Idle = 0, Grin = 1, Eat = 2, Wait = 3, Xd = 4, Count = 5 };

    ~NekoWidgetCtl() { ReleaseBitmaps(); }

    void Update(int ax, int ay, int sz, ULONGLONG nowMs, bool urgent) {
        x = ax; y = ay; cx = sz; cy = sz;
        nowMs_ = nowMs;
        urgent_ = urgent;
    }

    void Trigger(Frame f, ULONGLONG durationMs) {
        overrideFrame_ = f;
        overrideUntil_ = GetTickCount64() + durationMs;
    }

    void Pat() {
        const ULONGLONG t = GetTickCount64();
        overrideFrame_ = Xd;
        overrideUntil_ = t + 1200;
        patStart_ = t;
    }

    virtual VertexUIPos GetCurrentRect() { return { x, y, cx, cy }; }

    virtual void CreateInheritedCtl(HWND hWnd, HRT rt, std::shared_ptr<NekoWidgetCtl>) {
        hWnd_ = hWnd;
        Paint(rt);
    }

    virtual int AddEvent(const vinaPoint& pt, vinaEvent ev) {
        const bool inside = (pt.x >= x && pt.x < x + cx && pt.y >= y && pt.y < y + cy);
        if (ev == vinaEvent::mouseUnfocus) { IsHoverd = false; pressed_ = false; return 0; }
        if (ev == vinaEvent::mouseOver) { IsHoverd = inside; return 0; }
        if (ev == vinaEvent::mouseDown) { pressed_ = inside; return 0; }
        if (ev == vinaEvent::mouseUp) {
            const bool fire = pressed_ && inside;
            pressed_ = false;
            if (fire) {
                Pat();
                if (hWnd_) Refresh(hWnd_);
            }
        }
        return 0;
    }

private:
    void ReleaseBitmaps() {
        for (int i = 0; i < Count; ++i) {
            if (bmps_[i]) { bmps_[i]->Release(); bmps_[i] = nullptr; }
        }
        cachedRt_ = nullptr;
    }

    void EnsureLoaded(HRT rt) {
        if (!rt || cachedRt_ == rt) return;
        ReleaseBitmaps();
        static const UINT kIds[Count] = { IDR_NEKO_IDLE, IDR_NEKO_GRIN, IDR_NEKO_EAT, IDR_NEKO_WAIT, IDR_NEKO_XD };
        for (int i = 0; i < Count; ++i) bmps_[i] = LoadPngResourceBitmap(rt, kIds[i]);
        cachedRt_ = rt;
    }

    Frame PickFrame() const {
        if (nowMs_ < overrideUntil_) return overrideFrame_;
        if (urgent_) return Wait;
        // 每 9 秒偶尔露个微笑 0.45s
        if ((nowMs_ % 9000) < 450) return Grin;
        return Idle;
    }

    void Paint(HRT rt) {
        if (!rt) return;
        EnsureLoaded(rt);
        ID2D1Bitmap* bmp = bmps_[PickFrame()];
        if (!bmp) return;

        // 柔和上下呼吸浮动（周期 2.4s，振幅 ±2.8px）
        const double breathPhase = (double)(nowMs_ % 2400) / 2400.0;
        const float floatY = 2.8f * (float)std::sin(6.28318530718 * breathPhase);

        // 摸头弹性压扁回弹（450ms 阻尼正弦）
        float sx = 1.0f, sy = 1.0f;
        if (patStart_ > 0 && nowMs_ >= patStart_ && nowMs_ - patStart_ < 450) {
            const double t = (double)(nowMs_ - patStart_) / 450.0;
            const float bounce = (float)(std::exp(-5.0 * t) * std::sin(t * 14.0));
            sx = 1.0f + 0.14f * bounce;
            sy = 1.0f - 0.14f * bounce;
        } else if (IsHoverd) {
            sx = 1.04f; sy = 1.04f;
        }

        const float drawW = cx * sx;
        const float drawH = cy * sy;
        const float dx = (float)x + (cx - drawW) / 2.0f;
        const float dy = (float)y + (cy - drawH) + floatY; // 脚底对齐，压扁时不离地

        const D2D1_RECT_F dst = D2D1::RectF(dx, dy, dx + drawW, dy + drawH);
        rt->DrawBitmap(bmp, dst, 0.96f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    HWND hWnd_ = nullptr;
    HRT cachedRt_ = nullptr;
    ID2D1Bitmap* bmps_[Count]{};
    ULONGLONG nowMs_ = 0;
    ULONGLONG overrideUntil_ = 0;
    ULONGLONG patStart_ = 0;
    Frame overrideFrame_ = Idle;
    bool urgent_ = false;
    bool pressed_ = false;
};

UiNekoWidget::UiNekoWidget() : ctl_(std::make_shared<NekoWidgetCtl>()) {}
UiNekoWidget::~UiNekoWidget() = default;

void UiNekoWidget::Layout(int x, int y, int size) { x_ = x; y_ = y; size_ = size; }

void UiNekoWidget::Paint(HWND hWnd, HRT rt, D2DVertexUIPanel* panel, ULONGLONG nowMs, bool anyUrgent) {
    (void)hWnd; (void)rt;
    ctl_->Update(x_, y_, size_, nowMs, anyUrgent);
    panel->Add(ctl_);
}

void UiNekoWidget::TriggerHappy() { if (ctl_) ctl_->Trigger(NekoWidgetCtl::Grin, 1800); }
void UiNekoWidget::TriggerEat()   { if (ctl_) ctl_->Trigger(NekoWidgetCtl::Eat,  1600); }
