#include "BoardPch.hpp"
// BoardText.hpp - 文字测量 + 左对齐单行绘制
//
// 【为什么测量不用 VinaUI 的 VuiMeasureStringWidth】
// 那个函数（LegacyUtils.hpp）把字体族硬编码成 L"Segoe UI"，跟我们实际绘制的字体
// 不一致，量出来的宽度偏小 -> 省略号算不准 -> 中文标题折行。
//
// 【为什么绘制不用 VinaUI 的 D2DDrawText2】
// 它只在 center==true 时才调 SetTextAlignment(CENTER)；center==false 时**什么都不设**，
// 于是沿用 DirectWrite 的默认排版 —— 实测在宽矩形里中文会被摆到矩形中间（看起来像居中），
// 排版完全不可控（踩过：待办文字全都居中）。
// 这里自己建 IDWriteTextFormat 并**显式**指定：
//   * DWRITE_TEXT_ALIGNMENT_LEADING   —— 左对齐（全界面默认）
//   * DWRITE_WORD_WRAPPING_NO_WRAP     —— 绝不换行（需要截断的地方先自己 Ellipsize）
//   * TRIMMING + 省略号                —— 万一还是超宽，出省略号而不是溢出
#pragma once
#include "Theme.hpp"

namespace BoardText {
    // 格式与渲染目标无关，可以复用；限定 32 种组合，避免内容越多缓存越大。
    inline IDWriteTextFormat* Format(float size,DWRITE_FONT_WEIGHT weight,bool align, bool wrap = false, bool numFont = false) {
        using Ptr=std::shared_ptr<IDWriteTextFormat>;
        static std::map<int,Ptr> formats;
        const int key=(int)(size*10)*10000+(int)weight*4+(align?1:0)+(numFont?2:0)+(wrap?10000000:0);
        auto it=formats.find(key);if(it!=formats.end())return it->second.get();
        IDWriteTextFormat* f=nullptr;
        const wchar_t* family = numFont ? BoardTheme::kFontNum : BoardTheme::kFont;
        if(FAILED(pDWriteFactory->CreateTextFormat(family,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"",&f))) {
            if(FAILED(pDWriteFactory->CreateTextFormat(BoardTheme::kFont,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"",&f))) return nullptr;
        }
        f->SetTextAlignment(align?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        if (wrap) f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 20.0f, 15.0f);
        IDWriteInlineObject* ell=nullptr;
        if(SUCCEEDED(pDWriteFactory->CreateEllipsisTrimmingSign(f,&ell))) {
            DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};f->SetTrimming(&tr,ell);ell->Release();
        }
        if(formats.size()>=48)formats.erase(formats.begin());
        formats[key]=Ptr(f,[](IDWriteTextFormat* p){p->Release();});return f;
    }

    // 按实际使用的字体量一段文字的宽度（单位与绘制坐标一致）
    inline float MeasureW(const std::wstring& s, int fontSize, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL) {
        if (s.empty()) return 0.0f;
        IDWriteTextLayout* layout = nullptr;
        IDWriteTextFormat* format = Format((float)fontSize,weight,false);
        float width = 0.0f;
        if (format) {
            if (SUCCEEDED(pDWriteFactory->CreateTextLayout(
                    s.c_str(), (UINT32)s.size(), format, 10000.0f, 1000.0f, &layout))) {
                DWRITE_TEXT_METRICS m{};
                layout->GetMetrics(&m);
                width = m.width;
            }
        }
        if (layout) layout->Release();
        return width;
    }

    // 按**真实测量**把一段文字截到指定宽度，超出部分换成省略号。
    //
    // 【为什么不用"按字数估"】
    // 早先用 availWidth / (fontSize * 1.06) 估能放几个字，等于假设每个字都是全角。
    // 标题里夹着 "2026"、"" 这类半角字符时估算严重偏小 —— 实测标题右边白白空出
    // 一百多像素就打了省略号。这里改成：整段先量一次，放得下就直接返回；放不下
    // 就按平均字宽估个长度，再左右微调到刚好。
    inline std::wstring FitToWidth(const std::wstring& s, float maxW, int fontSize) {
        if (s.empty() || maxW <= 1.0f) return std::wstring();

        const float full = MeasureW(s, fontSize);
        if (full <= maxW) return s;            // 放得下，一次测量就够

        const std::wstring ell = L"\u2026";
        const float ellW = MeasureW(ell, fontSize);
        if (maxW <= ellW) return std::wstring();

        size_t n = (size_t)((float)s.size() * ((maxW - ellW) / full));
        if (n > s.size()) n = s.size();

        // 收缩到放得下
        while (n > 0 && MeasureW(s.substr(0, n) + ell, fontSize) > maxW) --n;
        // 再尽量多放一个字
        while (n < s.size() && MeasureW(s.substr(0, n + 1) + ell, fontSize) <= maxW) ++n;

        if (n == 0) return std::wstring();
        return s.substr(0, n) + ell;
    }

    // 左对齐单行文字（对齐方式自己控制，不依赖 DirectWrite 默认行为）
    //   x, y  : 左上角（窗口坐标，与其它绘制调用一致）
    //   maxW  : 可用宽度，超出出省略号，绝不换行、绝不溢出
    //   align : true = 在 maxW 内水平居中（只用于页签/角标这类对称场景）
    inline void Draw(HRT rt, const std::wstring& text, float x, float y, float maxW,
                     float fontSize, unsigned long clr, float alpha = 1.0f,
                     DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL,
                     bool align = false, bool twoLines = false, bool numFont = false) {
        if (!rt || text.empty() || maxW <= 1.0f) return;

        IDWriteTextFormat* fmt = Format(fontSize,weight,align,twoLines,numFont);
        if(!fmt) return;

        ID2D1SolidColorBrush* brush = nullptr;
        if (SUCCEEDED(rt->CreateSolidColorBrush(
                D2D1::ColorF(D2D1::ColorF(RGBToHex(clr), alpha)), &brush)) && brush) {
            // 盒子高度给 fontSize 的两倍，够放一行；NO_WRAP 保证不会溢出成两行
            const D2D1_RECT_F box = D2D1::RectF(x, y, x + maxW, y + (twoLines ? 40.0f : fontSize * 2.0f));
            rt->DrawText(text.c_str(), (UINT32)text.size(), fmt, box, brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
            brush->Release();
        }
    }

} // namespace BoardText
