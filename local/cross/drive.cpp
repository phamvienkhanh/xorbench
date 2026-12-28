// drive "Node" "Label=Option"... -- file... : mỗi file là một input ("-" = để trống); in hex từng output, hoặc ERR
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <thread>
#include "core/evaluator.h"
#include "nodes/nodes.h"
int main(int c, char** v) {
  Graph g; NodeId id = 0;
  for (auto& t : builtinNodes()) if (t.name == v[1]) id = g.add(t.make());
  if (!id) { puts("ERR no node"); return 2; }
  Node& n = *g.find(id); int i = 2;
  for (; i < c && strcmp(v[i], "--"); ++i) {
    std::string a = v[i]; auto e = a.find('='); bool ok = false;
    for (size_t k = 0; k < n.choices().size(); ++k) if (n.choices()[k].label == a.substr(0, e))
      for (size_t o = 0; o < n.choices()[k].options.size(); ++o) if (n.choices()[k].options[o] == a.substr(e + 1)) { n.setChoice(k, o); ok = true; }
    if (!ok) { printf("ERR bad choice %s\n", v[i]); return 2; } }
  for (int p = 0; ++i < c; ++p) { if (!strcmp(v[i], "-")) continue; std::ifstream f(v[i], std::ios::binary); n.setLocal(p, Bytes(std::istreambuf_iterator<char>(f), {})); }
  evaluate(g);
  if (n.actionLabel()) n.runAction();
  { while (n.busy()) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); evaluate(g); } evaluate(g); }
  if (!n.error().empty()) { printf("ERR %s\n", n.error().c_str()); return 1; }
  for (size_t o = 0; o < n.outputs().size(); ++o) { for (auto b : n.outputValue(o)) printf("%02x", b); puts(""); }
}
