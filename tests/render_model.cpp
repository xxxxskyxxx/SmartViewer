#include "../src/model3d.h"
#include <cstdio>
#include <chrono>
#include <png.h>
#include <cstring>
using namespace m3d;
static bool rd(const std::string& p, std::vector<uint8_t>& o){ FILE*f=fopen(p.c_str(),"rb"); if(!f) return false; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); o.resize(n); bool ok=fread(o.data(),1,n,f)==(size_t)n; fclose(f); return ok; }
int main(int argc,char**argv){
  Model M; std::string err;
  ImageDecoder dec=[](const void*d,size_t n,const std::string& p,Tex&t){ fprintf(stderr,"tex request %s %zu\n",p.c_str(),n);
    png_image im; memset(&im,0,sizeof im); im.version=PNG_IMAGE_VERSION;
    bool ok = d ? png_image_begin_read_from_memory(&im,d,n) : png_image_begin_read_from_file(&im,p.c_str());
    if(!ok) return false; im.format=PNG_FORMAT_BGRA; t.w=im.width; t.h=im.height; t.px.resize((size_t)t.w*t.h);
    if(!png_image_finish_read(&im,nullptr,t.px.data(),0,nullptr)) return false; return true; };
  bool ok=Load(argv[1],M,err,rd,dec);
  printf("ok=%d err=%s tris=%zu mats=%zu texs=%zu fmt=%s bbox %.2f %.2f %.2f / %.2f %.2f %.2f\n",ok,err.c_str(),M.tris(),M.mats.size(),M.texs.size(),M.format.c_str(),M.lo[0],M.lo[1],M.lo[2],M.hi[0],M.hi[1],M.hi[2]);
  if(!ok) return 1;
  View v; if(argc>3) v.wire=true;
  std::vector<uint32_t> px; int W=640,H=480;
  auto t0=std::chrono::steady_clock::now();
  Render(M,v,1280,960,0,0,1,1,W,H,false,false,px);
  auto t1=std::chrono::steady_clock::now();
  printf("render %.1f ms\n",std::chrono::duration<double,std::milli>(t1-t0).count());
  FILE*o=fopen(argv[2],"wb"); fprintf(o,"P6\n%d %d\n255\n",W,H);
  for(auto c:px){unsigned char b[3]={(unsigned char)(c>>16),(unsigned char)(c>>8),(unsigned char)c}; fwrite(b,1,3,o);} fclose(o);
}
