
#include <cstdio>
#include <cmath>
#include <algorithm>
struct POINT{long x,y;}; struct RECT{long left,top,right,bottom;};
typedef int HWND;
struct Item{int bw,bh,rot=0;HWND hwnd=0;double scale=1;int x=0,y=0,w=1,h=1,ix=0,iy=0,zw=1,zh=1,offX=0,offY=0;bool cropX=false,cropY=false;bool full=false;RECT fullRc{};};
static int TW(const Item*it){return it->bw;} static int TH(const Item*it){return it->bh;}
static RECT WA{0,0,1920,1040};
static RECT WorkAreaOf(HWND){return WA;} static RECT WorkAreaAt(POINT){return WA;}
static void Render(Item*,bool){} static void ScheduleHQ(Item*){}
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

int main(){
  int dims[][2]={{300,200},{16,16},{1080,1920},{6000,4000},{640,360}};
  for(auto&d:dims){ Item it; it.bw=d[0]; it.bh=d[1]; it.full=true; it.fullRc=RECT{0,0,2560,1440};
    SetGeometry(&it,0,0,FullFitScale(&it),true);
    bool fills = (it.zw==2560 || it.zh==1440) && it.zw<=2560 && it.zh<=1440;
    bool centered = std::abs((it.ix*2+it.zw)-2560)<=1 && std::abs((it.iy*2+it.zh)-1440)<=1;
    double ar0=(double)d[0]/d[1], ar1=(double)it.zw/it.zh;
    printf("%5dx%-5d -> %4dx%-4d scale %6.3f fills=%d centered=%d aspect err %.4f\n",d[0],d[1],it.zw,it.zh,it.scale,fills,centered,fabs(ar0-ar1)/ar0);
  }
}
