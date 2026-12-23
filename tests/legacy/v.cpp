
#include <cstdio>
#include <cmath>
#include <algorithm>
struct POINT{long x,y;}; struct RECT{long left,top,right,bottom;};
typedef int HWND;
struct Item{int bw,bh,rot=0;HWND hwnd=0;double scale=1;int x=0,y=0,w=1,h=1,ix=0,iy=0,zw=1,zh=1,offX=0,offY=0;bool cropX=false,cropY=false;};
static int TW(const Item*it){return it->bw;} static int TH(const Item*it){return it->bh;}
static RECT WA{0,0,1920,1040};
static RECT WorkAreaOf(HWND){return WA;} static RECT WorkAreaAt(POINT){return WA;}
static int renders=0; static void Render(Item*,bool){renders++;} static void ScheduleHQ(Item*){}
static bool IsCropped(const Item* it) { return it->cropX || it->cropY; }
static double MinScale(Item* it) { return std::min(1.0, std::max(8.0 / TW(it), 8.0 / TH(it))); }
static const double kMaxScale = 32.0;
static void SetGeometry(Item* it, int ix, int iy, double scale, bool hq) {
    const int tw = TW(it), th = TH(it);
    scale = std::max(MinScale(it), std::min(kMaxScale, scale));
    it->scale = scale;
    it->zw = std::max(1, (int)std::lround(tw * scale));
    it->zh = std::max(1, (int)std::lround(th * scale));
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
  Item it; it.bw=4000; it.bh=3000;
  SetGeometry(&it, 200,100, 0.25, true);
  printf("start win %d,%d %dx%d crop %d%d\n",it.x,it.y,it.w,it.h,it.cropX,it.cropY);
  POINT a{900,500}; int bad=0;
  // image coordinate under anchor before
  for(int k=0;k<40;k++){
    double ux=(a.x-it.ix)/(double)it.zw*it.bw, uy=(a.y-it.iy)/(double)it.zh*it.bh;
    ZoomAt(&it, it.scale*1.12, a, false);
    double vx=(a.x-it.ix)/(double)it.zw*it.bw, vy=(a.y-it.iy)/(double)it.zh*it.bh;
    bool inWA = (!it.cropX || (it.x>=0 && it.x+it.w<=1920)) && (!it.cropY || (it.y>=0 && it.y+it.h<=1040));
    bool offOk = it.offX>=0 && it.offY>=0 && it.offX+it.w<=it.zw && it.offY+it.h<=it.zh;
    if((it.cropX||it.cropY) && (!inWA||!offOk)){bad++;printf("V1 k%d win %d,%d %dx%d off %d,%d zoom %dx%d\n",k,it.x,it.y,it.w,it.h,it.offX,it.offY,it.zw,it.zh);}
    if(!it.cropX && !it.cropY && (fabs(ux-vx)>2||fabs(uy-vy)>2)){bad++;printf("V2 k%d drift %.1f %.1f\n",k,vx-ux,vy-uy);}
    if(k%8==0||k==39) printf("scale %.3f win %d,%d %dx%d off %d,%d zoom %dx%d crop %d%d anchorDrift %.1f,%.1f\n",it.scale,it.x,it.y,it.w,it.h,it.offX,it.offY,it.zw,it.zh,it.cropX,it.cropY,vx-ux,vy-uy);
  }
  // pan far beyond edges -> clamped
  SetGeometry(&it, it.ix-100000, it.iy+100000, it.scale, false);
  printf("pan clamp: off %d,%d (max %d,%d)\n", it.offX,it.offY, it.zw-it.w, it.zh-it.h);
  // zoom back out
  for(int k=0;k<60;k++) ZoomAt(&it, it.scale/1.12, a, false);
  printf("back: scale %.3f win %d,%d %dx%d crop %d%d\n",it.scale,it.x,it.y,it.w,it.h,it.cropX,it.cropY);
  printf("violations %d\n",bad);
}
