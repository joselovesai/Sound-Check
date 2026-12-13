#include "audio.h"
#include <cstdio>
#include <random>

int main() {
    History audio;
    Diagnostics stats;
    std::mt19937 random(123);
    auto feed=[&](int blocks,int hz,int amplitude,double right=1.0,bool gap=false) {
        for(int n=0;n<blocks;++n) {
            for(int i=0;i<Diagnostics::block;++i) {
                double wave=hz ? std::sin(6.283185307*hz*i/rate) :
                                 (double(random())/random.max()*2-1);
                short x=short(std::clamp(wave*amplitude,-32768.0,32767.0));
                short pair[]{x,short(x*right)};
                audio.append(pair,1,2);
            }
            stats.analyze(audio,2,gap);
        }
    };
    auto expect=[&](Issue issue) {
        if (stats.until[issue]<=audio.total) {
            printf("Missed issue %d\n",issue);
            std::exit(1);
        }
        if (issue!=Quiet && stats.score>=100) std::exit(2);
    };
    feed(25,220,3400);
    if (stats.score!=100 || !stats.moments.empty()) return 3;
    feed(1,220,39000);
    expect(Clip);
    feed(40,220,3400);
    if (stats.moments.front().audio.total!=4*rate || stats.score!=100) return 4;
    feed(10,50,3000);
    expect(Hum);
    feed(16,0,4000);
    expect(Noise);
    stats={}; audio={};
    feed(30,220,300);
    if (stats.until[Quiet]) return 8;
    feed(3,220,120);
    if (stats.until[Quiet]) return 9;
    feed(1,220,120);
    if (stats.score>=100) return 10;
    expect(Quiet);
    feed(1,220,5000);
    expect(Jump);
    feed(16,220,5000,0.01);
    expect(Balance);
    feed(1,220,5000,1,true);
    expect(Gap);
    feed(21,220,0);
    expect(Lost);
    if (stats.moments.size()!=5 || stats.score!=0) return 5;
    feed(315,220,3000);
    if (stats.moments.size()!=5 || stats.score!=100) return 6;
    for(auto& event:stats.moments)
        if(event.audio.mono().size()!=4*rate) return 7;
    stats={}; audio={};
    feed(12,210,5000);
    feed(4,900,480);
    expect(Quiet);
    if(stats.last[Quiet]!=12*Diagnostics::block+1) return 11;
    feed(30,210,5000);
    if(stats.active()!=-1 || stats.moments.back().audio.total!=rate*32/10+1) return 12;
    feed(2,210,29500);
    expect(Clip);
    return 0;
}
