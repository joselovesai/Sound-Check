#include "agent.h"
#include <cstdio>
int main(int argc,char** argv) try {
    winrt::init_apartment();
    Snapshot take;
    take.frames=take.total=rate*15;
    take.sessionPeak=take.peak=4500;
    take.words=35;
    take.probability=32;
    take.speakingSpan=15;
    if (!take.report(L"quality").starts_with(L"Yes")) return 6;
    auto check=[](std::wstring q,std::wstring expected) {
        auto actual=validateTool(q,L"",0);
        if(actual==expected) return true;
        wprintf(L"%ls expected %ls got %ls\n",q.c_str(),expected.c_str(),actual.c_str());
        return false;
    };
    const wchar_t* cases[][2]={
        {L"read the recording over",L"read"},{L"rate my interview",L"rating"},
        {L"play it back",L"listen"},{L"should I redo the interview?",L"retake"},
        {L"how sure are you?",L"confidence"},{L"am I recording?",L"status"},
        {L"how many unclear words?",L"uncertainCount"},{L"which words?",L"uncertain"},
        {L"how was my setup?",L"quality"},{L"was the take good?",L"quality"},
        {L"how was it?",L"quality"},{L"longest pause",L"pause"},
        {L"what part should I check?",L"review"},{L"word confidence",L"wordConfidence"}};
    for(auto& c:cases) if(!check(c[0],c[1])) return 9;
    const std::pair<const wchar_t*,int> problems[]={{L"silence",Lost},{L"gaps",Gap},{L"clipping",Clip},{L"hum",Hum},{L"noise",Noise},{L"quiet",Quiet},{L"spikes",Jump},{L"imbalance",Balance}};
    for(auto [term,kind]:problems) for(std::wstring act:{L"count",L"first",L"last",L"fix"}) {
        auto id=act+std::to_wstring(kind);
        if(!check(act+L" "+term,id) || take.report(id).empty()) return 10;
    }
    take.live=true;
    if(!take.report(L"quality").starts_with(L"So far") || take.report(L"rating").find(L"/10")==std::wstring::npos || take.report(L"quality")==take.report(L"retake")) return 11;
    take.live=false;
    auto answer=[&](const wchar_t* q){return take.report(validateTool(q,L"quality",1));};
    take.last[Jump]=rate*15;
    if(!answer(L"Was my recording good?").starts_with(L"Yes") ||
       !answer(L"Was my recording bad?").starts_with(L"No,") ||
       !answer(L"Was the interview poor?").starts_with(L"No,") ||
       !answer(L"Was it not good?").starts_with(L"No,") ||
       !answer(L"Good or bad?").starts_with(L"I'd keep")) return 12;
    take.last[Clip]=rate*7;
    if(answer(L"Was it bad?").find(L"0:07")==std::wstring::npos) return 13;
    if (take.report(L"quality").find(L"0:07")==std::wstring::npos) return 7;
    take.last={};
    take.words=0;
    if(answer(L"Was it bad?").starts_with(L"No,")) return 14;
    if(take.report(L"quality").starts_with(L"Yes")) return 8;
    Agent agent;
    const wchar_t* expected[]={L"diagnose",L"noise",L"replay",L"stereo",L"clipping",L"quality",L"volume",L"clarity",L"retake"};
    int index=0;
    for(auto text:{L"Is my microphone working properly?",L"Was there any background noise?",L"Replay the problematic section",L"Which side is louder?",L"Did my audio clip?",L"Was the recording okay?",L"Mic volume",L"Was I hearable?",L"Should I record again?"}) {
        auto result=agent.ask(text);
        wprintf(L"%ls -> %ls fallback %d\n",text,result.tool.c_str(),result.fallback);
        if(result.tool!=expected[index++]) return 1;
    }
    if(!validateTool(L"Do not replay",L"replay",1).empty()) return 2;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<short> data(rate*5);
    file.read(reinterpret_cast<char*>(data.data()),data.size()*2);
    data.resize(file.gcount()/2);
    auto voice=agent.ask(L"",data);
    wprintf(L"Voice: %ls -> %ls\n",voice.request.c_str(),voice.tool.c_str());
    return voice.tool==L"volume"?0:3;
} catch(const wchar_t* error) { wprintf(L"%ls",error); return 4; }
