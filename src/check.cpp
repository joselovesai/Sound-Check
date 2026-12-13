#include "activity.h"
#include <cstdio>

int main(int argc, char**) try {
    if(!activeTimes(123,0) || activeTimes(0,0) || activeTimes(123,456)) return 8;
    History buffer;
    short stereo[] = {1, 3, -100, 50};
    buffer.append(nullptr, 30*rate-1, 1);
    buffer.append(stereo, 2, 2);
    auto mono = buffer.mono();
    if (mono.size()!=30*rate || mono[mono.size()-2]!=2 || mono.back()!=-25 ||
        buffer.back(0).right!=50) return 1;
    buffer.append(stereo,1,1);
    if (buffer.back(0).right!=1) return 2;
    History opposite, uneven;
    short reversed[] = {2000,-2000};
    short weak[] = {5,2000};
    opposite.append(reversed,1,2);
    uneven.append(weak,1,2);
    if (opposite.mono().back()!=2000 || uneven.mono().back()!=2000) return 6;
    if (argc == 1) return 0;
    Apartment apartment;
    auto list = inputs();
    if (list.empty()) return 3;
    Monitor first, second;
    first.start(list.front().id);
    second.start(list.front().id);
    std::this_thread::sleep_for(34s);
    first.stop();
    second.stop();
    for (Monitor* m : {&first, &second}) {
        printf("status %08lx channels %u frames %zu retained %zu gaps %u\n",
               m->status,m->channels,m->history.total,m->history.mono().size(),m->gaps);
        printf("score %d, retained flags %zu, processed frames %zu\n",
               m->diagnostics.score,m->diagnostics.moments.size(),m->diagnostics.processed);
        if (m->history.total-m->diagnostics.processed>=Diagnostics::block) return 7;
        if (m->status!=S_OK || m->history.total<=30*rate) return 4;
    }
    return 0;
} catch (HRESULT hr) { printf("Error %08lx\n",hr); return 5; }
