
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <utility>
struct Pixels{int w=0,h=0;std::vector<uint32_t> px;};
struct POINT{long x,y;}; struct RECT{long left,top,right,bottom;};
static int MulDiv(int a,int b,int c){return (int)std::lround((double)a*b/c);}
struct Item{int bw,bh,rot=0;int x=0,y=0,w=0,h=0;double scale=1;};
static int TW(const Item*it){return (it->rot&1)?it->bh:it->bw;}
static int TH(const Item*it){return (it->rot&1)?it->bw:it->bh;}
static RECT WorkAreaAt(POINT){return RECT{0,0,1920,1040};}
static int MonitorDpi(POINT){return 96;}
static void SetGeometry(Item*it,int x,int y,double s,bool){it->x=x;it->y=y;it->scale=s;it->w=(int)std::lround(TW(it)*s);it->h=(int)std::lround(TH(it)*s);}
void TransformPixels(const Pixels& in, Pixels& out, int rot, bool flipH, bool flipV) {
    rot = ((rot % 4) + 4) % 4;
    const int W = in.w, H = in.h;
    const int ow = (rot & 1) ? H : W;
    const int oh = (rot & 1) ? W : H;
    Pixels tmp;
    tmp.w = ow; tmp.h = oh;
    tmp.px.resize((size_t)ow * oh);
    const uint32_t* s = in.px.data();
    uint32_t* d = tmp.px.data();
    for (int oy = 0; oy < oh; ++oy) {
        int fy = flipV ? (oh - 1 - oy) : oy;   // coordinate in rotated (pre-flip) space
        uint32_t* row = d + (size_t)oy * ow;
        for (int ox = 0; ox < ow; ++ox) {
            int fx = flipH ? (ow - 1 - ox) : ox;
            int sx, sy;
            switch (rot) {
                case 0: sx = fx; sy = fy; break;
                case 1: sx = fy; sy = H - 1 - fx; break;          // 90 cw
                case 2: sx = W - 1 - fx; sy = H - 1 - fy; break;  // 180
                default: sx = W - 1 - fy; sy = fx; break;         // 270 cw
            }
            row[ox] = s[(size_t)sy * W + sx];
        }
    }
    out = std::move(tmp);
}
static void ArrangeItems(const std::vector<Item*>& items, POINT where) {
    if (items.empty()) return;
    RECT wa = WorkAreaAt(where);
    int dpi = MonitorDpi(where);
    const double margin = MulDiv(18, dpi, 96), gap = MulDiv(10, dpi, 96);
    const double W = (wa.right - wa.left) - 2 * margin, H = (wa.bottom - wa.top) - 2 * margin;
    const int n = (int)items.size();
    std::vector<double> asp(n), th(n), pre(n + 1, 0.0);
    for (int i = 0; i < n; ++i) {
        th[i] = TH(items[i]);
        asp[i] = (double)TW(items[i]) / th[i];
        pre[i + 1] = pre[i] + asp[i];
    }
    const double A = pre[n];
    // Row height that makes the row fill W, never upscaling an image beyond 100%.
    auto rowHeight = [&](int s, int e) {
        double maxTh = 0;
        for (int i = s; i < e; ++i) maxTh = std::max(maxTh, th[i]);
        double avail = W - gap * (e - s - 1);
        auto width = [&](double h) { double w = 0; for (int i = s; i < e; ++i) w += asp[i] * std::min(h, th[i]); return w; };
        if (width(maxTh) <= avail) return maxTh;
        double lo = 0, hi = maxTh;
        for (int k = 0; k < 40; ++k) { double mid = (lo + hi) / 2; if (width(mid) > avail) hi = mid; else lo = mid; }
        return lo;
    };
    struct Layout { std::vector<int> starts; std::vector<double> rowH; double f = 1, score = -1; };
    Layout best;
    const int maxR = std::min(n, 40);
    const double INF = 1e300;
    for (int r = 1; r <= maxR; ++r) {
        // optimal contiguous partition into r rows with balanced aspect sums
        double target = A / r;
        std::vector<std::vector<double>> dp(r + 1, std::vector<double>(n + 1, INF));
        std::vector<std::vector<int>> from(r + 1, std::vector<int>(n + 1, -1));
        dp[0][0] = 0;
        for (int k = 1; k <= r; ++k)
            for (int i = k; i <= n - (r - k); ++i)
                for (int j = k - 1; j < i; ++j) {
                    if (dp[k - 1][j] >= INF) continue;
                    double d = (pre[i] - pre[j]) - target;
                    double c = dp[k - 1][j] + d * d;
                    if (c < dp[k][i]) { dp[k][i] = c; from[k][i] = j; }
                }
        if (dp[r][n] >= INF) continue;
        Layout L;
        L.starts.assign(r + 1, n);
        for (int k = r, i = n; k > 0; --k) { int j = from[k][i]; L.starts[k - 1] = j; i = j; }
        double sumH = gap * (r - 1);
        for (int k = 0; k < r; ++k) { double h = rowHeight(L.starts[k], L.starts[k + 1]); L.rowH.push_back(h); sumH += h; }
        L.f = std::min(1.0, H / sumH);
        double score = 0;
        for (int k = 0; k < r; ++k)
            for (int i = L.starts[k]; i < L.starts[k + 1]; ++i) {
                double dh = std::min(L.rowH[k], th[i]) * L.f;
                score += dh * dh * asp[i];
            }
        L.score = score;
        if (score > best.score * 1.0001) best = std::move(L);
    }
    if (best.score < 0) return;
    const int R = (int)best.rowH.size();
    double totalH = gap * (R - 1);
    for (double h : best.rowH) totalH += h * best.f;
    double y = wa.top + margin + (H - totalH) / 2;
    for (int k = 0; k < R; ++k) {
        double hh = best.rowH[k] * best.f;
        int s = best.starts[k], e = best.starts[k + 1];
        double rowW = gap * (e - s - 1);
        for (int i = s; i < e; ++i) rowW += asp[i] * std::min(best.rowH[k], th[i]) * best.f;
        double x = wa.left + margin + (W - rowW) / 2;
        for (int i = s; i < e; ++i) {
            Item* it = items[i];
            double dh = std::min(best.rowH[k], th[i]) * best.f;
            double dw = asp[i] * dh;
            SetGeometry(it, (int)std::lround(x), (int)std::lround(y + (hh - dh) / 2), dh / th[i], true);
            x += dw + gap;
        }
        y += hh + gap;
    }
}

int main(){
 // transform test: 3x2 image ids
 Pixels p; p.w=3;p.h=2; for(int i=0;i<6;i++)p.px.push_back(i);
 auto show=[&](const char*n,int r,bool fh,bool fv){Pixels o;TransformPixels(p,o,r,fh,fv);printf("%s %dx%d:",n,o.w,o.h);for(int y=0;y<o.h;y++){printf(" [");for(int x=0;x<o.w;x++)printf("%u",o.px[y*o.w+x]);printf("]");}printf("\n");};
 show("orig",0,0,0);show("rot90",1,0,0);show("rot180",2,0,0);show("rot270",3,0,0);show("flipH",0,1,0);show("flipV",0,0,1);show("transpose(r1+H)",1,1,0);
 int sets[][12]={{1600,1000,600,900,500,500,800,400,300,200,0,0}};
 for(int N: {1,2,5,12}){
  std::vector<Item*> items; int dims[][2]={{1600,1000},{600,900},{500,500},{400,800},{300,200},{4000,3000},{1080,1920},{1920,1080},{800,800},{2000,500},{640,480},{1200,1600}};
  for(int i=0;i<N;i++){auto*it=new Item(); it->bw=dims[i][0]; it->bh=dims[i][1]; items.push_back(it);}
  ArrangeItems(items, POINT{100,100});
  char fn[64]; snprintf(fn,64,"layout%d.txt",N); FILE*f=fopen(fn,"w");
  for(auto*it:items) fprintf(f,"%d %d %d %d %.3f\n",it->x,it->y,it->w,it->h,it->scale);
  fclose(f);
 }
}
