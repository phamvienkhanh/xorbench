#include <algorithm>
#include <cmath>
#include <cstdio>
#include "imgui.h"
#include "editor/theme.h"
static double lum(ImU32 c){double r=0;const double w[]={.2126,.7152,.0722};for(int i=0;i<3;++i){double v=((c>>(8*i))&255)/255.;r+=w[i]*(v<=.03928?v/12.92:std::pow((v+.055)/1.055,2.4));}return r;}
int main(){for(auto&e:themes){Theme t=e.make();std::printf("%s",e.name);for(int i:{27,28,29,30,55,57,58,59,60})for(ImU32 bg:{t.nodeBg,t.previewBg}){double a=lum(t.accent(i)),b=lum(bg);std::printf(" %.1f",(std::max(a,b)+.05)/(std::min(a,b)+.05));}std::puts("");}}
