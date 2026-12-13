#include "agent.h"
#include <cstdio>
int main(int argc,char** argv) try {
    winrt::init_apartment();
    Agent agent;
    const wchar_t* expected[]={L"diagnose",L"noise",L"replay",L"stereo",L"clipping"};
    int index=0;
    for(auto text:{L"Is my microphone working properly?",L"Was there any background noise?",L"Replay the problematic section",L"Which side is louder?",L"Did my audio clip?"}) {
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
