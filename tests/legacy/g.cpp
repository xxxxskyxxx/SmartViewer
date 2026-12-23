
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
struct POINT{long x,y;}; struct RECT{long left,top,right,bottom;};
typedef int HWND;
struct Item{int bw,bh,rot=0;HWND hwnd=0;double scale=1;int x=0,y=0,w=1,h=1,ix=0,iy=0,zw=1,zh=1,offX=0,offY=0;bool cropX=false,cropY=false;bool full=false;RECT fullRc{};};
static int TW(const Item*it){return it->bw;} static int TH(const Item*it){return it->bh;}
static RECT WA{0,0,1920,1040};
static RECT WorkAreaOf(HWND){return WA;} static RECT WorkAreaAt(POINT){return WA;}
static void Render(Item*,bool){} static void ScheduleHQ(Item*){}
static std::vector<Item*> g_items;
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
static void GroupZoom(double k) {
    std::vector<Item*> items;
    for (auto* it : g_items) if (!it->full) items.push_back(it);
    if (items.empty()) return;
    double l = 1e18, t = 1e18, r = -1e18, b = -1e18, kmin = 0, kmax = 1e18;
    for (auto* it : items) {
        l = std::min(l, (double)it->ix); t = std::min(t, (double)it->iy);
        r = std::max(r, (double)it->ix + it->zw); b = std::max(b, (double)it->iy + it->zh);
        kmax = std::min(kmax, kMaxScale / it->scale);
        kmin = std::max(kmin, MinScale(it) / it->scale);
    }
    k = std::max(kmin, std::min(kmax, k));  // keep the group's proportions intact at the limits
    if (std::fabs(k - 1.0) < 1e-6) return;
    const double cx = (l + r) / 2, cy = (t + b) / 2;
    for (auto* it : items) {
        double ocx = it->ix + it->zw / 2.0, ocy = it->iy + it->zh / 2.0;
        double ns = it->scale * k;
        double nzw = TW(it) * ns, nzh = TH(it) * ns;
        double ncx = cx + (ocx - cx) * k, ncy = cy + (ocy - cy) * k;
        SetGeometry(it, (int)std::lround(ncx - nzw / 2), (int)std::lround(ncy - nzh / 2), ns, false);
    }
}

static void box(const char*tag){double l=1e9,t=1e9,r=-1e9,b=-1e9;for(auto*i:g_items){l=std::min(l,(double)i->ix);t=std::min(t,(double)i->iy);r=std::max(r,(double)i->ix+i->zw);b=std::max(b,(double)i->iy+i->zh);}
 printf("%s center %.1f,%.1f size %.0fx%.0f | ",tag,(l+r)/2,(t+b)/2,r-l,b-t); for(auto*i:g_items)printf("[%d,%d %dx%d %.3f] ",i->ix,i->iy,i->zw,i->zh,i->scale); printf("\n");}
int main(){
  int d[][4]={{1600,1000,100,100},{600,900,900,80},{500,500,1400,500}};
  for(auto&e:d){auto*i=new Item();i->bw=e[0];i->bh=e[1];g_items.push_back(i);SetGeometry(i,e[2],e[3],0.5,true);}
  box("start ");
  for(int k=0;k<5;k++) GroupZoom(1/1.12);
  box("out x5");
  for(int k=0;k<5;k++) GroupZoom(1.12);
  box("in x5 ");
}
