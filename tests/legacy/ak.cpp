
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <climits>
struct POINT{long x,y;}; struct RECT{long left,top,right,bottom;};
static int MulDiv(int a,int b,int c){return (int)std::lround((double)a*b/c);}
struct Item{int x,y,w,h,ix,iy,zw,zh;double scale;bool full=false;int id;};
static std::vector<Item*> g_items;
static RECT WorkAreaAt(POINT){return RECT{0,0,1920,1040};}
static int MonitorDpi(POINT){return 96;}
static void SetGeometry(Item*it,int x,int y,double s,bool){it->ix=it->x=x;it->iy=it->y=y;}
static std::vector<Item*> ItemsInReadingOrder() {
    std::vector<Item*> v = g_items;
    std::sort(v.begin(), v.end(), [](Item* a, Item* b) { return a->y != b->y ? a->y < b->y : a->x < b->x; });
    std::vector<Item*> out;
    size_t i = 0;
    while (i < v.size()) {
        int rowBottom = v[i]->y + v[i]->h;
        size_t j = i + 1;
        while (j < v.size() && v[j]->y + v[j]->h / 2 < rowBottom) { rowBottom = std::max(rowBottom, v[j]->y + v[j]->h); ++j; }
        std::sort(v.begin() + i, v.begin() + j, [](Item* a, Item* b) { return a->x < b->x; });
        out.insert(out.end(), v.begin() + i, v.begin() + j);
        i = j;
    }
    return out;
}
enum { AR_VERT = 0, AR_HORZ = 1, AR_GRID = 2 };
static void ArrangeKeepSize(int kind) {
    std::vector<Item*> items;
    for (auto* it : ItemsInReadingOrder()) if (!it->full) items.push_back(it);
    if (items.empty()) return;
    long l = LONG_MAX, t = LONG_MAX, r = LONG_MIN, b = LONG_MIN;
    for (auto* it : items) {
        l = std::min(l, (long)it->ix); t = std::min(t, (long)it->iy);
        r = std::max(r, (long)it->ix + it->zw); b = std::max(b, (long)it->iy + it->zh);
    }
    POINT center = {(l + r) / 2, (t + b) / 2};
    RECT wa = WorkAreaAt(center);
    const long waW = wa.right - wa.left, waH = wa.bottom - wa.top;
    const long gap = MulDiv(10, MonitorDpi(center), 96);
    const size_t n = items.size();
    std::vector<long> rx(n), ry(n);
    long W = 0, H = 0;
    auto layoutRows = [&](size_t cols, bool apply) {
        long y = 0, maxW = 0;
        std::vector<std::pair<size_t, size_t>> rows;
        for (size_t s0 = 0; s0 < n; s0 += cols) rows.push_back({s0, std::min(n, s0 + cols)});
        std::vector<long> rowW, rowH;
        for (auto& rw : rows) {
            long w = 0, h = 0;
            for (size_t k = rw.first; k < rw.second; ++k) { w += items[k]->zw; h = std::max(h, (long)items[k]->zh); }
            w += gap * (long)(rw.second - rw.first - 1);
            rowW.push_back(w); rowH.push_back(h);
            maxW = std::max(maxW, w);
        }
        long totalH = 0;
        for (long h : rowH) totalH += h;
        totalH += gap * (long)(rows.size() - 1);
        if (apply) {
            for (size_t q = 0; q < rows.size(); ++q) {
                long x = (maxW - rowW[q]) / 2;
                for (size_t k = rows[q].first; k < rows[q].second; ++k) {
                    rx[k] = x;
                    ry[k] = y + (rowH[q] - items[k]->zh) / 2;
                    x += items[k]->zw + gap;
                }
                y += rowH[q] + gap;
            }
        }
        W = maxW;
        H = totalH;
    };
    if (kind == AR_VERT) {
        long maxW = 0, y = 0;
        for (auto* it : items) maxW = std::max(maxW, (long)it->zw);
        for (size_t k = 0; k < n; ++k) { rx[k] = (maxW - items[k]->zw) / 2; ry[k] = y; y += items[k]->zh + gap; }
        W = maxW; H = y - gap;
    } else if (kind == AR_HORZ) {
        layoutRows(n, true);
    } else {
        // pick the column count whose overall shape best matches the screen, preferring layouts that fit
        size_t best = 1;
        double bestScore = 1e300;
        const double screenAspect = (double)waW / std::max(1L, waH);
        for (size_t c = 1; c <= n; ++c) {
            layoutRows(c, false);
            double aspect = (double)W / std::max(1L, H);
            double score = std::fabs(std::log(aspect / screenAspect));
            if (W > waW) score += 10.0 + (double)(W - waW) / waW;
            if (H > waH) score += 10.0 + (double)(H - waH) / waH;
            if (score < bestScore - 1e-9) { bestScore = score; best = c; }
        }
        layoutRows(best, true);
    }
    long ox = center.x - W / 2, oy = center.y - H / 2;
    // keep it on the screen when it fits
    ox = (W <= waW) ? std::max((long)wa.left, std::min(ox, (long)wa.right - W)) : (long)wa.left;
    oy = (H <= waH) ? std::max((long)wa.top, std::min(oy, (long)wa.bottom - H)) : (long)wa.top;
    for (size_t k = 0; k < n; ++k) SetGeometry(items[k], (int)(ox + rx[k]), (int)(oy + ry[k]), items[k]->scale, true);
}

int main(){
  int dims[][2]={{420,280},{200,300},{300,300},{260,160},{180,240},{400,220},{240,240}};
  for(int kind=0;kind<3;kind++){
    for(auto*p:g_items) delete p; g_items.clear();
    int x=60;
    for(int i=0;i<7;i++){ auto*it=new Item(); it->zw=it->w=dims[i][0]; it->zh=it->h=dims[i][1]; it->ix=it->x=x; it->iy=it->y=100+(i%2)*400; it->scale=0.5; it->id=i; x+=120; g_items.push_back(it);}
    auto before=ItemsInReadingOrder();
    ArrangeKeepSize(kind);
    int ov=0; for(size_t a=0;a<g_items.size();a++)for(size_t b=a+1;b<g_items.size();b++){auto*A=g_items[a];auto*B=g_items[b];
      if(A->x<B->x+B->w && B->x<A->x+A->w && A->y<B->y+B->h && B->y<A->y+A->h) ov++;}
    char fn[32]; snprintf(fn,32,"ak%d.txt",kind); FILE*f=fopen(fn,"w");
    for(auto*it:before) fprintf(f,"%d %d %d %d %d\n",it->id,it->x,it->y,it->w,it->h); fclose(f);
    printf("kind %d overlaps %d\n",kind,ov);
  }
}
