#include <cmath>
#include <cstdio>
#include <algorithm>
#include "imgui.h"
#include "editor/theme.h"
static double lum(const double* c){double r=0;const double w[]={.2126,.7152,.0722};for(int i=0;i<3;++i){double v=c[i]/255;r+=w[i]*(v<=.03928?v/12.92:std::pow((v+.055)/1.055,2.4));}return r;}
int main(){for(const auto& e:themes){const Theme t=e.make();const ImU32 cs[]={t.portText,t.portNumber,t.valueTrue,t.valueFalse,t.portBool,t.labelText};double worst=99;
for(ImU32 c:cs){double bg[3],fg[3];for(int i=0;i<3;++i){double b=(t.canvasBg>>(8*i))&255,k=(c>>(8*i))&255;bg[i]=b+(k-b)*30/255;fg[i]=(t.titleText>>(8*i))&255;}double a=lum(bg),b=lum(fg);worst=std::min(worst,(std::max(a,b)+.05)/(std::min(a,b)+.05));}
std::printf("%s %.1f\n",e.name,worst);}}
