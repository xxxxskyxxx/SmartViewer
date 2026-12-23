
#include <cstdio>
#include <cmath>
#include <string>
#include <algorithm>
struct POINT{long x,y;}; struct RECT{long left,top,right,bottom;};
typedef int HWND;
struct VecDoc{int page=0,count=3;double pw[3]={595,595,842},ph[3]={842,842,595};};
static int VecPage(VecDoc*v){return v->page;} static int VecPageCount(VecDoc*v){return v->count;}
static bool VecSetPage(VecDoc*v,int p){v->page=p;return true;}
struct Item{VecDoc* vec;int rot=0;HWND hwnd=0;double scale=1;int x=0,y=0,w=1,h=1,ix=0,iy=0,zw=1,zh=1,offX=0,offY=0;bool cropX=false,cropY=false;bool full=false;RECT fullRc{};};
static int TW(const Item*it){return (int)it->vec->pw[it->vec->page];} static int TH(const Item*it){return (int)it->vec->ph[it->vec->page];}
static RECT WA{0,0,1920,1040};
static RECT WorkAreaOf(HWND){return WA;} static RECT WorkAreaAt(POINT){return WA;}
static void Render(Item*,bool){} static void ScheduleHQ(Item*){} static void InvalidateXf(Item*){}
static POINT CenterOf(Item*it){return POINT{it->x+it->w/2,it->y+it->h/2};}
static void ShowFullUi(Item*){} static void ShowToast(Item*,const wchar_t*){}
static void FitToScreen(Item*it);
static const wchar_t* T(const wchar_t*s){return s;}
static bool IsCropped(const Item* it) { return it->cropX || it->cropY; }
static double MinScale(Item* it) { return std::min(1.0, std::max(8.0 / TW(it), 8.0 / TH(it))); }
static const double kMaxScale = 32.0;
// Full screen "contain" fit: as large as possible while the whole picture stays visible.
static double FullFitScale(Item* it) {
    const RECT& m = it->fullRc;
    return std::min((double)(m.right - m.left) / TW(it), (double)(m.bottom - m.top) / TH(it));
}
static void SetGeometry(Item* it, int ix, int iy, double scale, bool hq) {
    const int tw = TW(it), th = TH(it);
    double maxS = it->full ? std::max(kMaxScale, FullFitScale(it)) : kMaxScale;
    scale = std::max(MinScale(it), std::min(maxS, scale));
    it->scale = scale;
    it->zw = std::max(1, (int)std::lround(tw * scale));
    it->zh = std::max(1, (int)std::lround(th * scale));
    if (it->full) {
        const RECT& m = it->fullRc;
        const int mw = m.right - m.left, mh = m.bottom - m.top;
        if (it->zw > mw) { ix = std::max((int)m.right - it->zw, std::min(ix, (int)m.left)); it->cropX = true; }
        else { ix = m.left + (mw - it->zw) / 2; it->cropX = false; }
        if (it->zh > mh) { iy = std::max((int)m.bottom - it->zh, std::min(iy, (int)m.top)); it->cropY = true; }
        else { iy = m.top + (mh - it->zh) / 2; it->cropY = false; }
        it->x = m.left; it->y = m.top; it->w = mw; it->h = mh;
        it->offX = m.left - ix; it->offY = m.top - iy;
        it->ix = ix; it->iy = iy;
        Render(it, hq);
        if (!hq) ScheduleHQ(it);
        return;
    }
    RECT wa;
    if (IsCropped(it)) wa = WorkAreaOf(it->hwnd);
    else {
        POINT c = {ix + std::min(it->zw, 4000) / 2, iy + std::min(it->zh, 4000) / 2};
        wa = WorkAreaAt(c);
    }
    const int waW = wa.right - wa.left, waH = wa.bottom - wa.top;
    if (it->zw > waW) {
        ix = std::max((int)wa.right - it->zw, std::min(ix, (int)wa.left));
        it->cropX = true; it->x = wa.left; it->w = waW; it->offX = wa.left - ix;
    } else {
        it->cropX = false; it->x = ix; it->w = it->zw; it->offX = 0;
    }
    if (it->zh > waH) {
        iy = std::max((int)wa.bottom - it->zh, std::min(iy, (int)wa.top));
        it->cropY = true; it->y = wa.top; it->h = waH; it->offY = wa.top - iy;
    } else {
        it->cropY = false; it->y = iy; it->h = it->zh; it->offY = 0;
    }
    it->ix = ix;
    it->iy = iy;
    Render(it, hq);
    if (!hq) ScheduleHQ(it);
}
static void GoToPage(Item* it, int page) {
    if (!it->vec || page < 0 || page >= VecPageCount(it->vec) || page == VecPage(it->vec)) return;
    // Keep the zoom the user chose; only the page changes (like turning pages in a PDF reader).
    const double s = it->scale;
    const bool fullFit = it->full && std::fabs(s - FullFitScale(it)) < 0.004;
    const POINT c = CenterOf(it);
    const int oldIx = it->ix;
    const bool wasCropX = it->cropX, wasCropY = it->cropY;
    if (!VecSetPage(it->vec, page)) return;
    InvalidateXf(it);
    wchar_t b[48];
    swprintf(b, 48, T(L"페이지 %d / %d"), page + 1, VecPageCount(it->vec));
    if (it->full) {
        ShowFullUi(it);
        if (fullFit) FitToScreen(it);                                 // was fitted: fit the new page too
        else SetGeometry(it, oldIx, it->fullRc.top, s, true);         // same zoom, top of the new page
    } else {
        RECT wa = WorkAreaAt(c);
        const int nw = std::max(1, (int)std::lround(TW(it) * s)), nh = std::max(1, (int)std::lround(TH(it) * s));
        // zoomed in past the screen: keep the horizontal position and start at the top of the page
        int x = wasCropX && nw > wa.right - wa.left ? oldIx : c.x - nw / 2;
        int y = (wasCropY || nh > wa.bottom - wa.top) ? (int)wa.top : c.y - nh / 2;
        SetGeometry(it, x, y, s, true);
    }
    ShowToast(it, b);
}

static void FitToScreen(Item*it){ SetGeometry(it,it->fullRc.left,it->fullRc.top,FullFitScale(it),true); }
int main(){
  VecDoc d; Item it; it.vec=&d;
  SetGeometry(&it,600,100,0.9,true); printf("start page1 scale %.2f win %d,%d %dx%d\n",it.scale,it.x,it.y,it.w,it.h);
  // zoom to 250% and scroll down/right
  SetGeometry(&it,-400,-900,2.5,true); printf("zoomed: scale %.2f off %d,%d crop %d%d\n",it.scale,it.offX,it.offY,it.cropX,it.cropY);
  GoToPage(&it,1); printf("page2: scale %.2f off %d,%d (top=%d) crop %d%d\n",it.scale,it.offX,it.offY,it.offY==0,it.cropX,it.cropY);
  GoToPage(&it,2); printf("page3 (landscape): scale %.2f off %d,%d zoom %dx%d\n",it.scale,it.offX,it.offY,it.zw,it.zh);
  // not zoomed: stays same scale, centered
  Item j; VecDoc d2; j.vec=&d2; SetGeometry(&j,600,100,0.8,true); POINT c0=CenterOf(&j); GoToPage(&j,1); POINT c1=CenterOf(&j);
  printf("unzoomed: scale %.2f center %ld,%ld -> %ld,%ld\n",j.scale,c0.x,c0.y,c1.x,c1.y);
  // full screen fitted -> stays fitted
  Item k; VecDoc d3; k.vec=&d3; k.full=true; k.fullRc=RECT{0,0,1920,1080}; FitToScreen(&k); GoToPage(&k,2); printf("full fit p3: scale %.3f fit %.3f\n",k.scale,FullFitScale(&k));
  // full screen zoomed -> keeps zoom, top
  Item m; VecDoc d4; m.vec=&d4; m.full=true; m.fullRc=RECT{0,0,1920,1080}; SetGeometry(&m,-300,-800,3.0,true); GoToPage(&m,1); printf("full zoomed p2: scale %.2f offY %d\n",m.scale,m.offY);
}
