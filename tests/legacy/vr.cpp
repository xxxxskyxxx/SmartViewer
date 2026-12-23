
#include <vector>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <utility>
struct Pixels{int w=0,h=0;std::vector<uint32_t> px;};
struct Video{Pixels f;};
struct Item{Video* video;int rot=0;bool fh=false,fv=false;int zw,zh;};
// simulate MF TransferVideoFrame at 1:1 (nearest sample of normalized rect)
static bool VideoGrab(Video* v,double u0,double v0,double u1,double v1,int dw,int dh,Pixels&out){
  out.w=dw;out.h=dh;out.px.resize(dw*dh);
  for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
    double u=u0+(x+0.5)/dw*(u1-u0), vv=v0+(y+0.5)/dh*(v1-v0);
    int sx=(int)(u*v->f.w), sy=(int)(vv*v->f.h); out.px[y*dw+x]=v->f.px[sy*v->f.w+sx];}
  return true;}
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
static bool GrabVideoRegion(Item* it, int zx, int zy, int vw, int vh, Pixels& out) {
    if (vw <= 0 || vh <= 0) return false;
    double u0 = (double)zx / it->zw, u1 = (double)(zx + vw) / it->zw;
    double v0 = (double)zy / it->zh, v1 = (double)(zy + vh) / it->zh;
    if (it->fh) { double a = 1 - u1, b = 1 - u0; u0 = a; u1 = b; }
    if (it->fv) { double a = 1 - v1, b = 1 - v0; v0 = a; v1 = b; }
    auto inv = [&](double u, double v, double& x, double& y) {
        switch (it->rot) {
            case 0: x = u; y = v; break;
            case 1: x = v; y = 1 - u; break;
            case 2: x = 1 - u; y = 1 - v; break;
            default: x = 1 - v; y = u; break;
        }
    };
    double ax, ay, bx, by;
    inv(u0, v0, ax, ay);
    inv(u1, v1, bx, by);
    int dw = (it->rot & 1) ? vh : vw, dh = (it->rot & 1) ? vw : vh;
    Pixels p;
    if (!VideoGrab(it->video, std::min(ax, bx), std::min(ay, by), std::max(ax, bx), std::max(ay, by), dw, dh, p)) {
        if (out.w == vw && out.h == vh) return true;  // keep the last frame
        out.w = vw; out.h = vh;
        out.px.assign((size_t)vw * vh, 0xFF16161Cu);  // placeholder until the first frame
        return true;
    }
    if (it->rot || it->fh || it->fv) TransformPixels(p, out, it->rot, it->fh, it->fv);
    else out = std::move(p);
    return true;
}

int main(){
  Video v; v.f.w=7; v.f.h=5; for(int i=0;i<35;i++) v.f.px.push_back(i);
  int bad=0,tests=0;
  for(int rot=0;rot<4;rot++) for(int fh=0;fh<2;fh++) for(int fv=0;fv<2;fv++){
    Pixels full; TransformPixels(v.f,full,rot,fh,fv);
    Item it{&v,rot,(bool)fh,(bool)fv,full.w,full.h};
    for(int zx=0;zx<full.w;zx++)for(int zy=0;zy<full.h;zy++)for(int w=1;zx+w<=full.w;w++)for(int h=1;zy+h<=full.h;h++){
      Pixels out; GrabVideoRegion(&it,zx,zy,w,h,out); tests++;
      for(int y=0;y<h;y++)for(int x=0;x<w;x++) if(out.px[y*w+x]!=full.px[(zy+y)*full.w+zx+x]){bad++; goto next;}
      next:;
    }
  }
  printf("region tests %d, mismatches %d\n",tests,bad);
}
