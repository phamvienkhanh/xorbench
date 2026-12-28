#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <thread>
#include "core/evaluator.h"
#include "core/graph.h"
#include "nodes/nodes.h"
int main(int argc,char**argv){
  for(int f=1;f<argc;++f){ std::ifstream in(argv[f]); std::string t((std::istreambuf_iterator<char>(in)),{}); std::mt19937 r(5);
    std::printf("%s (%zu)\n",argv[f],t.size());
    for(int klen:{1,3,8,16,32}) for(int per:{5,8,12,20,40}){ int ok=0,n=0,bytes=0; double ms=0;
      for(int k=0;k<20;++k){ size_t len=klen*per; if(len>t.size())continue; size_t at=r()%(t.size()-len+1); while(at>0&&(t[at]&0xC0)==0x80)--at; Bytes key(klen); for(auto&b:key)b=r(); Bytes d; for(size_t i=0;i<len;++i)d.push_back(t[at+i]^key[i%klen]);
        Graph g; NodeId id=g.add(std::make_unique<XorCrackNode>()); g.find(id)->setLocal(0,d); auto t0=std::chrono::steady_clock::now(); do{evaluate(g);std::this_thread::sleep_for(std::chrono::microseconds(100));}while(g.find(id)->busy()); evaluate(g); ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count(); ++n; ok+=g.find(id)->outputValue(1)==key; const Bytes&k2=g.find(id)->outputValue(1); if(k2.size()==key.size())for(int i=0;i<klen;++i)bytes+=k2[i]==key[i]; }
      if(n)std::printf("  key %2d x%2d: exact %2d/%2d, key bytes %3d%%, %.0f ms\n",klen,per,ok,n,bytes*100/(n*klen),ms/n);} }
  Bytes big(1<<16); std::mt19937 r(1); for(auto&b:big)b=r(); Graph g; NodeId id=g.add(std::make_unique<XorCrackNode>()); g.find(id)->setLocal(0,big); g.find(id)->setLocal(1,toBytes("256")); auto t0=std::chrono::steady_clock::now(); do{evaluate(g);std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(g.find(id)->busy()); std::printf("worst case 64 KiB, key 256: %.0f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count());
}
