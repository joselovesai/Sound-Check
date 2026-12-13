#include "agent.h"
#include <cstdio>
int main(int argc,char** argv) try {
    winrt::init_apartment();
    Snapshot take;
    take.frames=take.total=rate*15;
    take.sessionPeak=take.peak=4500;
    take.words=35;
    take.speakingSpan=15;
    if (!take.report(L"quality").starts_with(L"Yes")) return 6;
    take.last[Clip]=rate*7;
    if (take.report(L"quality").find(L"0:07")==std::wstring::npos) return 7;
    take.last={};
    take.words=0;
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
