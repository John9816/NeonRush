#include "../app/src/main/cpp/renderquality.h"
#include <cassert>
#include <cstdio>
int main() {
    RenderQuality q;
    for (int i=0; i<600; ++i) assert(q.update(2,true,1.f/60)==2);
    for (int i=0; i<100; ++i) assert(q.update(2,true,1.f)==2);
    q.reset(2);
    for (int i=0; i<90; ++i) q.update(2,true,0.05f);
    assert(q.active==1 && q.requested==2);
    for (int i=0; i<90; ++i) q.update(2,true,0.05f);
    assert(q.active==0 && q.requested==2);
    assert(q.update(2,false,0)==2);
    assert(q.update(1,true,0)==1);
    assert(q.update(0,true,0)==0);
    puts("RenderQuality passed");
}
