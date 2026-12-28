// Names and city names in a held drag: how calm is each way of keeping them? Scratch experiment.
#include "globe/countries.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_places.hpp"
#include "globe/map_names.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <vector>
using namespace globe;
struct Faces{int width[3]={6,6,5};int current=0;};
void* use(void*f,NameFace x){static_cast<Faces*>(f)->current=(int)x;return f;}
std::optional<LabelMetrics> measure(void*p,std::string_view t,LabelRole){auto&f=*static_cast<const Faces*>(p);return LabelMetrics{0,(int)t.size()*f.width[f.current],9,3};}
using Shown=std::map<int,LabelBox>; // id: country index, or 1000+city
double now(){return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 auto c=Countries::parse(kEmbeddedCountriesData,kEmbeddedCountriesSize);auto p=Places::parse(kEmbeddedPlacesData,kEmbeddedPlacesSize);auto s=PlaceScene::create(*p);
 auto cn=c->label_candidates(),pn=p->label_candidates();NameSources src{cn,&*p,pn,&*s};Faces fc;NameMeasure m{use,&fc,measure};NameBuffers b(p->count());
 const auto NS=NameSets{.countries=true,.cities=true,.leading_country_ranks=3};
 std::vector<PlacedLabel> out(kMaxMapNames),tmp(kMaxMapNames);
 auto canon=[&](const Camera&cam,std::span<const std::size_t>kept,std::vector<PlacedLabel>&o){return place_map_names(cam,src,{},NS,m,kept,b,o);};
 auto toShown=[&](const std::vector<PlacedLabel>&o,const LabelPlacement&k){Shown r;std::size_t n=k.countries+k.large_cities+k.small_cities;for(std::size_t i=0;i<n;++i)r[(int)o[i].candidate+(i<k.countries?0:1000)]=o[i].box;return r;};
 struct Pol{const char*n;int cad;bool retain;};
 const Pol pols[]={{"choose, every frame",1,false},{"choose, every 4th",4,false},{"choose, every 8th",8,false},{"choose, every 15th",15,false},{"keep then admit, every 4th",4,true},{"keep then admit, every 8th",8,true}};
 for(double radius:{202.,408.}){
  std::printf("\nradius %.0f, 640x480\n%-28s %9s %7s %7s %7s %7s %7s %7s %7s %8s\n",radius,"policy","countries","cities","cblink","tblink","cgone","tgone","rel -","rel +","lead miss");
  for(auto&pol:pols){long frames=0,nc=0,nt=0,blinkc=0,blinkt=0,gonec=0,gonet=0,relm=0,relp=0,miss=0,turns=0;double tp=0,tr=0;long np=0,nr=0;
   for(int path=0;path<36;++path){
    const bool wig=path%3==2;const double lat0=-30+15*(path%5),lon0=path*47%360-180,dir=path%2?1:-1;
    std::vector<PlacedLabel> held(kMaxMapNames);LabelPlacement hk;Camera last{};std::map<int,int> goneAt;Shown prev;int since=0;
    auto camAt=[&](int f){double lon=wig?lon0+7*std::sin(f*.12):lon0+dir*f*1.0;double la=wig?lat0+3*std::sin(f*.09):lat0+(path%3==1?.35*f*dir:0);la=std::max(-75.,std::min(75.,la));lon=std::fmod(lon+540,360)-180;return *make_camera({{la,lon},0,radius,640,480});};
    // The drag starts from a settled view with its names.
    last=camAt(0);hk=canon(last,{},held);prev=toShown(held,hk);
    for(int f=1;f<=90;++f){auto cam=camAt(f);
     // every frame: move what is up
     double t0=now();
     auto a=reattach_labels(last,cam,cn,std::span(held).first(hk.countries));
     std::vector<PlacedLabel> cit(held.begin()+hk.countries,held.begin()+hk.countries+hk.large_cities+hk.small_cities);
     const std::size_t lg=hk.large_cities;std::size_t L=0;std::vector<PlacedLabel> keptc;
     auto r1=reattach_labels(last,cam,pn,std::span(cit));cit.resize(r1);
     tr+=now()-t0;++nr;
     (void)lg;(void)L;
     // drop a city that a country's name now covers
     auto hit=[](const LabelBox&x,const LabelBox&y){return x.left<y.right&&y.left<x.right&&x.top<y.bottom&&y.top<x.bottom;};
     for(auto&q:cit){bool h=false;for(std::size_t i=0;i<a;++i)h|=hit(q.box,held[i].box);if(!h)keptc.push_back(q);}
     if(++since>=pol.cad){since=0;double t1=now();
      if(!pol.retain){std::vector<std::size_t> k;for(std::size_t i=0;i<a;++i)k.push_back(held[i].candidate);hk=canon(cam,k,tmp);held=tmp;}
      else{ // keep every name that still fits, then admit canonical names that overlap none of them
       std::vector<PlacedLabel> C(held.begin(),held.begin()+a);auto k=canon(cam,{},tmp);std::set<std::size_t> hc,ht;for(auto&q:C)hc.insert(q.candidate);for(auto&q:keptc)ht.insert(q.candidate);
       auto clear=[&](const LabelBox&x){for(auto&q:C)if(hit(x,q.box))return false;for(auto&q:keptc)if(hit(x,q.box))return false;return true;};
       std::size_t n=k.countries+k.large_cities+k.small_cities;for(std::size_t i=0;i<n;++i){bool co=i<k.countries;if((co?hc:ht).count(tmp[i].candidate)||!clear(tmp[i].box))continue;(co?C:keptc).push_back(tmp[i]);}
       hk.countries=C.size();hk.large_cities=keptc.size();hk.small_cities=0;std::copy(C.begin(),C.end(),held.begin());std::copy(keptc.begin(),keptc.end(),held.begin()+C.size());}
      tp+=now()-t1;++np;}
     else{hk.countries=a;hk.large_cities=keptc.size();hk.small_cities=0;std::copy(keptc.begin(),keptc.end(),held.begin()+a);}
     last=cam;auto cur=toShown(held,hk);++frames;nc+=hk.countries;nt+=hk.large_cities+hk.small_cities;
     for(auto&[id,box]:prev)if(!cur.count(id)){auto at=label_point(cam,id<1000?cn[id].anchor:pn[id-1000].anchor);if(!at)continue;
       // left at the limb or window edge: a fresh placement alone would not show it either
       double z=to_camera_space(cam,id<1000?cn[id].anchor:pn[id-1000].anchor).z;if(z<.35||at->x<45||at->x>595||at->y<12||at->y>468)continue;
       (id<1000?gonec:gonet)++;goneAt[id]=f;}
     for(auto&[id,box]:cur)if(!prev.count(id)&&goneAt.count(id)){if(f-goneAt[id]<=15)(id<1000?blinkc:blinkt)++;goneAt.erase(id);}
     auto k=canon(cam,{},tmp);for(std::size_t i=0;i<k.countries;++i)if(cn[tmp[i].candidate].priority>-3&&!cur.count((int)tmp[i].candidate))++miss;
     prev=cur;}
    auto k=canon(last,{},tmp);auto fin=toShown(tmp,k);++turns;for(auto&[id,x]:prev)relm+=!fin.count(id);for(auto&[id,x]:fin)relp+=!prev.count(id);
   }
   std::printf("%-28s %9.1f %7.1f %7.1f %7.1f %7.1f %7.1f %7.1f %7.1f %8.2f   place %.1f us, move %.2f us\n",pol.n,(double)nc/frames,(double)nt/frames,100.*blinkc/frames,100.*blinkt/frames,100.*gonec/frames,100.*gonet/frames,(double)relm/turns,(double)relp/turns,(double)miss/frames,tp/np,tr/nr);
  }}
}
