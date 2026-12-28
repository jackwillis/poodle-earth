#include <cstdint>
#include <cstdlib>
#include <vector>
#include "masks.hpp"
static void one(std::uint16_t*p,int stride,int w,int h,int ox,int oy,const R*r,const R*e,std::uint16_t c){for(;r!=e;++r){int y=oy+r->y;if(y<0||y>=h)continue;int a=ox+r->x,b=a+r->n;if(a<0)a=0;if(b>w)b=w;auto*q=p+y*stride;for(;a<b;++a)q[a]=c;}}
int main(int c,char**v){int frames=atoi(v[1]);std::vector<std::uint16_t> f(640*480,0x1234);volatile std::uint16_t sink;
 for(int k=0;k<frames;++k){for(int i=0;i<names;++i){int x=(i*97+k)%560,y=(i*61+k)%450;one(f.data(),640,640,480,x+1,y+1,runs+at[i],runs+at[i+1],0x7fff);one(f.data(),640,640,480,x,y,runs+at[i],runs+at[i+1],0);}sink=f[k%1000];}(void)sink;}
