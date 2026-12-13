#include "speech.h"
#include <cstdio>
int main(int argc,char** argv) {
    if (argc!=2) return 1;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<short> input(10*rate);
    file.read(reinterpret_cast<char*>(input.data()),input.size()*2);
    input.resize(file.gcount()/2);
    if(input.empty()) return 2;
    Monitor monitor;
    Transcriber speech;
    speech.engine.prepare();
    for(int pass=0;pass<2;++pass) {
        monitor.history={};
        monitor.history.append(nullptr,pass*rate,1);
        monitor.history.append(input.data(),UINT(input.size()),1);
        speech.start(monitor);
        speech.closing=true;
        speech.thread.join();
        std::wprintf(L"%ls: ",speech.status.c_str());
        for(auto& w:speech.words) std::wprintf(L"%ls %.2f ",w.text.c_str(),w.begin);
        std::wprintf(L"\n");
        if(speech.words.size()!=4 || speech.words[2].text!=L"microphone" ||
           speech.words.front().begin<pass || speech.words.back().end<=pass+1) return 3;
    }
}
