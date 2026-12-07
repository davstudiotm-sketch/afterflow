#include "../src/spam.hpp"
#include <cassert>
#include <cstdio>
int main(){
  dvspam::Meter m; for(int i=0;i<4;i++) m.press(i*0.05); // 20cps
  assert(m.spamming(8,3)); assert(!m.spamming(30,3));
  assert(m.alive(0.15+0.02,8)); assert(!m.alive(1.0,8));
  dvspam::Meter s; s.press(0);s.press(.5);s.press(.55);s.press(.6); assert(s.rate(4)>15); // outlier robust
  dvspam::Pulse p; p.start(0); int presses=0; unsigned tick=0;
  for(;tick<2400;tick++){int a=p.step(tick,13,0.5); if(a>0)presses++;}
  printf("13cps over 10s -> %d presses\n",presses); assert(presses>=129&&presses<=131);
  presses=0; p.start(0); for(tick=0;tick<2400;tick++){int a=p.step(tick,60,0.5); if(a>0)presses++;} assert(presses>=598&&presses<=601);
  dvspam::Hover h; h.start(100); int ch=0; double y=90; for(int i=0;i<50;i++){ch+=h.hold(y,1,10,2)!=0; y+=h.held?0.8:-0.8;} printf("hover switches %d y=%.1f\n",ch,y);
  puts("spam_test: ok");
}
