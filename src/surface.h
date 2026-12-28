#pragma once
#include "links.h"
#include <gdiplus.h>
#include <map>


namespace gp = Gdiplus;
constexpr int None = -1, Add = -2, Back = -3, More = -4;
constexpr int cellW = 102, cellH = 98;

// Layout is in device-independent pixels. Rebuild the wallpaper only on a
// screen change or a fresh show. The hidden window retains no desktop bitmap.
struct Surface {
    HWND hwnd{};
    Links links;
    int width = 0, height = 0, rows = 1, cols = 1, page = 0;
    int hot = None, selected = None;
    float scale = 1.f;
    std::wstring keyName = L"Alt + W";
    int desktopNumber = 0;
    bool waitingForDesktop = false;
    HICON logo{};
    HBITMAP backdrop{};
    std::map<std::wstring, HICON> icons;

    int capacity() const { return rows * cols; }
    int pages() const { return std::max(1, (int(links.entries.size()) + capacity() - 1) / capacity()); }
    int dockX() const { return (width - 400) / 2; }
    int dockY() const { return height - 80; }
    RECT bounds(int target) const {
        int k = target - page * capacity();
        int x = 16+k/rows*cellW, y = 16+k%rows*cellH;
        return {LONG(x*scale),LONG(y*scale),LONG((x+cellW)*scale)+1,LONG((y+cellH)*scale)+1};
    }
    void hover(int next) {
        if (hot==next) return;
        for (int index : {hot,next}) {
            if (index==None) continue;
            RECT r = index>=0 ? bounds(index) : RECT{0,LONG((dockY()-2)*scale),LONG(width*scale),LONG(height*scale)};
            InvalidateRect(hwnd,&r,FALSE);
        }
        hot=next;
    }
    void releaseIcons() {
        for (auto& p : icons) if (p.second) DestroyIcon(p.second);
        icons.clear();
    }
    void release() {
        releaseIcons();
        if (backdrop) DeleteObject(backdrop);
        backdrop = nullptr;
    }
    ~Surface() { release(); }

    void resize(int w, int h, UINT dpi) {
        release();
        scale = dpi / 96.f;
        width = int(w / scale);
        height = int(h / scale);
        cols = std::max(1, (width - 32) / cellW);
        rows = std::max(1, (height - 134) / cellH);
        page = std::min(page, pages() - 1);
        hot = selected = None;
    }

    int hit(int x, int y) const {
        x = int(x / scale); y = int(y / scale);
        int u = x - dockX(), v = y - dockY();
        if (v >= 6 && v < 50) {
            if (u >= 148 && u < 224) return Add;
            if (u >= 224 && u < 350) return Back;
            if (u >= 350 && u < 397) return More;
        }
        x -= 16; y -= 16;
        if (x < 0 || y < 0 || x / cellW >= cols || y / cellH >= rows) return None;
        int index = page * capacity() + x / cellW * rows + y / cellH;
        return index < int(links.entries.size()) ? index : None;
    }

    static void pill(gp::Graphics& g, int x, int y, int w, int h, int radius, gp::Color c) {
        gp::GraphicsPath p;
        int d = 2 * radius;
        p.AddArc(x,y,d,d,180,90); p.AddArc(x+w-d,y,d,d,270,90);
        p.AddArc(x+w-d,y+h-d,d,d,0,90); p.AddArc(x,y+h-d,d,d,90,90);
        p.CloseFigure();
        gp::SolidBrush b(c);
        g.FillPath(&b, &p);
    }

    static void text(gp::Graphics& g, const std::wstring& str, int x, int y, int w, int h,
                     int size, gp::Color c, bool brand = false, bool wrap = false) {
        gp::Font font(brand ? L"Segoe UI Semibold" : L"Microsoft YaHei UI", float(size),
                      gp::FontStyleRegular, gp::UnitPixel);
        gp::StringFormat format;
        format.SetAlignment(gp::StringAlignmentCenter);
        format.SetLineAlignment(wrap ? gp::StringAlignmentNear : gp::StringAlignmentCenter);
        format.SetFormatFlags(wrap ? gp::StringFormatFlagsLineLimit : gp::StringFormatFlagsNoWrap);
        format.SetTrimming(gp::StringTrimmingEllipsisCharacter);
        gp::SolidBrush b(c);
        g.DrawString(str.c_str(), -1, &font, gp::RectF(float(x),float(y),float(w),float(h)), &format, &b);
    }

    void wallpaper(HDC dc, int w, int h, bool useSystem) {
        gp::Graphics g(dc);
        if (useSystem) {
            wchar_t path[32768]{};
            if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, ARRAYSIZE(path), path, 0) &&
                path[0] && path[1] == L':') {
                gp::Image source(path);
                int sw = int(source.GetWidth()), sh = int(source.GetHeight());
                if (sw > 0 && sh > 0) {
                    double ratio = std::max(double(w)/sw, double(h)/sh);
                    int dw = int(sw * ratio + .5), dh = int(sh * ratio + .5);
                    g.Clear(gp::Color(19,49,67));
                    if (g.DrawImage(&source, (w-dw)/2, (h-dh)/2, dw, dh) == gp::Ok) return;
                }
            }
        }
        // Offline fallback for inaccessible or non-image backgrounds.
        gp::LinearGradientBrush sky(gp::Point(0,0), gp::Point(0,h),
            gp::Color(30,68,98), gp::Color(145,212,195));
        g.FillRectangle(&sky, 0, 0, w,h);
        g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
        gp::SolidBrush sun(gp::Color(255,229,173));
        g.FillEllipse(&sun, w*7/10, h*21/100, h/8, h/8);
        for (int i=0; i<4; ++i) {
            gp::GraphicsPath p;
            int y = h*(47 + 10*i)/100;
            p.AddBezier(0,y, w/4, y+(i%2? -h/4:h/3), w*2/3,y+(i%2?h/3:-h/5), w,y-h/10);
            p.AddLine(w,h,0,h); p.CloseFigure();
            gp::SolidBrush hill(gp::Color(BYTE(80 + i*25),8,45,65));
            g.FillPath(&hill, &p);
        }
    }

    HICON iconFor(const std::wstring& path) {
        auto it = icons.find(path);
        if (it != icons.end()) return it->second;
        SHFILEINFOW info{};
        UINT flags = SHGFI_ICON | SHGFI_LARGEICON;
        // Avoid waking a network share simply to display its icon.
        if (path[0] == L'\\') flags |= SHGFI_USEFILEATTRIBUTES;
        if (!SHGetFileInfoW(path.c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof(info), flags))
            SHGetFileInfoW(L"item", FILE_ATTRIBUTE_NORMAL, &info, sizeof(info), flags | SHGFI_USEFILEATTRIBUTES);
        icons.emplace(path, info.hIcon);
        return info.hIcon;
    }

    void render(HDC dc, int w, int h, bool useSystem = true, const RECT* dirty = nullptr) {
        HDC back = CreateCompatibleDC(dc);
        if (!backdrop) {
            backdrop = CreateCompatibleBitmap(dc, w, h);
            HGDIOBJ old = SelectObject(back, backdrop);
            wallpaper(back,w,h,useSystem);
            SelectObject(back,old);
        }
        HGDIOBJ old = SelectObject(back, backdrop);
        RECT clip=dirty ? *dirty : RECT{0,0,w,h};
        BitBlt(dc,clip.left,clip.top,clip.right-clip.left,clip.bottom-clip.top,
               back,clip.left,clip.top,SRCCOPY);
        SelectObject(back,old);
        DeleteDC(back);
        int x = dockX(), y = dockY();
        gp::Color white(250,252,255), mint(144,238,212);
        {
            gp::Graphics g(dc);
            g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(gp::TextRenderingHintAntiAliasGridFit);
            g.ScaleTransform(scale,scale);
            pill(g,x-1,y+2,402,57,24,gp::Color(36,0,10,25));
            pill(g,x-1,y-1,402,58,24,gp::Color(80,255,255,255));
            pill(g,x,y,400,56,23,gp::Color(237,14,31,43));
            text(g,L"DeskGlade",x+49,y,90,56,16,white,true);
            gp::Pen line(gp::Color(65,220,235,240),1.f);
            g.DrawLine(&line,x+144,y+15,x+144,y+41);
            if (hot == Add || hot == Back || hot == More) {
                int start = hot == Add ? 150 : hot == Back ? 225 : 350;
                pill(g,x+start,y+7,hot==Add?73:hot==Back?124:42,42,16,gp::Color(35,255,255,255));
            }
            gp::Pen plus(mint,2.f);
            g.DrawLine(&plus,x+163,y+28,x+177,y+28);
            g.DrawLine(&plus,x+170,y+21,x+170,y+35);
            text(g,L"添加",x+180,y,40,56,14,mint);
            if (desktopNumber) {
                text(g,L"桌面 "+std::to_wstring(desktopNumber),x+223,y,51,56,13,white);
                pill(g,x+275,y+16,71,24,7,gp::Color(26,235,248,250));
                text(g,L"Win Ctrl ↔",x+275,y,71,56,12,gp::Color(211,224,234),true);
            } else {
                text(g,L"返回",x+229,y,40,56,14,white);
                pill(g,x+273,y+16,70,24,7,gp::Color(26,235,248,250));
                text(g,keyName,x+273,y,70,56,keyName.size()>8 ? 10 : 12,gp::Color(211,224,234),true);
            }
            gp::SolidBrush dot(white);
            for (int n=0;n<3;++n) g.FillEllipse(&dot,x+361+8*n,y+26,4,4);
            if (waitingForDesktop) {
                pill(g,(width-410)/2,y-44,410,30,15,gp::Color(225,14,31,43));
                text(g,L"按 Win + Ctrl + D 新建桌面，DeskGlade 会跟过去。Esc 取消",
                     0,y-44,width,30,13,white);
            } else if (links.entries.empty() || pages() > 1) {
                std::wstring hint = links.entries.empty() ? L"拖入文件或文件夹，添加快捷方式" :
                    L"滚轮翻页    " + std::to_wstring(page+1) + L" / " + std::to_wstring(pages());
                int span = links.entries.empty() ? 236 : 158;
                pill(g,(width-span)/2,y-44,span,30,15,gp::Color(155,14,31,43));
                text(g,hint,0,y-44,width,30,13,white);
            }
            for (int k=0;k<capacity();++k) {
                int index=page*capacity()+k;
                if (index >= int(links.entries.size())) break;
                RECT rect=bounds(index), overlap;
                if (!IntersectRect(&overlap,&rect,&clip)) continue;
                int left=16+k/rows*cellW, top=16+k%rows*cellH;
                if (index==selected || index==hot)
                    pill(g,left+1,top,cellW-2,cellH-3,10,gp::Color(index==selected?128:80,17,47,65));
                const auto label=Links::label(links.entries[index]);
                for (int dx=-1;dx<=1;++dx) for (int dy=0;dy<=2;++dy)
                    text(g,label,left+dx,top+54+dy,cellW,38,13,gp::Color(135,0,0,0),false,true);
                text(g,label,left,top+54,cellW,38,13,white,false,true);
            }
        }
        auto draw = [this,dc](HICON ic,int px,int py,int size) {
            if (ic) DrawIconEx(dc,int(px*scale),int(py*scale),ic,int(size*scale),int(size*scale),0,nullptr,DI_NORMAL);
        };
        draw(logo,x+14,y+12,32);
        for (int k=0;k<capacity();++k) {
            int index=page*capacity()+k;
            if (index>=int(links.entries.size())) break;
            RECT rect=bounds(index), overlap;
            if (!IntersectRect(&overlap,&rect,&clip)) continue;
            draw(iconFor(links.entries[index]),16+k/rows*cellW+(cellW-40)/2,24+k%rows*cellH,40);
        }
    }
};
