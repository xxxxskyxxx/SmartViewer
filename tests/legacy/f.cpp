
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
static void SetGeometry(Item* it, int ix, int iy, double scale, bool hq) {
    const int tw = TW(it), th = TH(it);
    scale = std::max(MinScale(it), std::min(kMaxScale, scale));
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
static void ZoomAt(Item* it, double newScale, POINT anchor, bool hq) {
    newScale = std::max(MinScale(it), std::min(kMaxScale, newScale));
    if (std::fabs(newScale - it->scale) < 1e-9) return;
    const int tw = TW(it), th = TH(it);
    int nw = std::max(1, (int)std::lround(tw * newScale)), nh = std::max(1, (int)std::lround(th * newScale));
    double fx = it->zw ? (double)(anchor.x - it->ix) / it->zw : 0.5;
    double fy = it->zh ? (double)(anchor.y - it->iy) / it->zh : 0.5;
    SetGeometry(it, anchor.x - (int)std::lround(fx * nw), anchor.y - (int)std::lround(fy * nh), newScale, hq);
}

int main(){
  Item it; it.bw=1200; it.bh=800; it.full=true; it.fullRc=RECT{1920,0,1920+2560,1440};
  SetGeometry(&it,0,0,1.0,true);
  printf("small centered: win %d,%d %dx%d img %d,%d %dx%d crop %d%d\n",it.x,it.y,it.w,it.h,it.ix,it.iy,it.zw,it.zh,it.cropX,it.cropY);
  int bad=0;
  POINT a{1920+2000,300};
  for(int k=0;k<30;k++){ ZoomAt(&it,it.scale*1.15,a,false);
    // image must cover screen on cropped axis, be centered on non-cropped axis
    if(it.cropX && (it.ix>1920 || it.ix+it.zw<1920+2560)) bad++;
    if(!it.cropX && std::abs((it.ix-1920)*2+it.zw-2560)>1) bad++;
    if(it.cropY && (it.iy>0 || it.iy+it.zh<1440)) bad++;
    if(!it.cropY && std::abs(it.iy*2+it.zh-1440)>1) bad++;
    if(it.x!=1920||it.w!=2560||it.h!=1440) bad++;
  }
  printf("zoomed: scale %.2f img %d,%d %dx%d crop %d%d\n",it.scale,it.ix,it.iy,it.zw,it.zh,it.cropX,it.cropY);
  SetGeometry(&it,it.ix+999999,it.iy-999999,it.scale,false);
  printf("pan clamp: img %d,%d (left edge %d, bottom %d)\n",it.ix,it.iy, it.ix==1920, it.iy+it.zh==1440);
  printf("violations %d\n",bad);
}
