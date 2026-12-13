#pragma once
#include "speech.h"
#include <cwctype>

struct Decision {
    std::wstring request, tool, error;
    bool fallback=false;
};

inline std::wstring validateTool(std::wstring text, std::wstring proposed, double confidence) {
    for(auto& c:text) c=iswalnum(c)?towlower(c):L' ';
    text=L" "+text+L" ";
    auto has=[&](std::wstring phrase){return text.find(L" "+phrase+L" ")!=std::wstring::npos;};
    if(has(L"never") || has(L"not") || has(L"don t") || has(L"dont") || has(L"stop")) return {};
    if(has(L"replay") || has(L"play back") || has(L"play the flag") || has(L"play the last flag"))
        return L"replay";
    if(has(L"clipping") || has(L"distortion") || has(L"distorted") || has(L"audio clip")) return L"clipping";
    if(has(L"noise") || has(L"buzzing") || has(L"hum")) return L"noise";
    if(has(L"stereo") || has(L"left") || has(L"right channel") || has(L"balance")) return L"stereo";
    if(has(L"volume") || has(L"quiet") || has(L"loud")) return L"volume";
    if(has(L"mic") || has(L"microphone") || has(L"sound check") || has(L"soundcheck")) return L"diagnose";
    if(confidence>=0.4 && !text.empty())
        for(auto name:{L"noise",L"stereo",L"volume",L"clipping",L"diagnose"})
            if(proposed==name) return proposed;
    return {};
}

struct Agent {
    using Init=int(*)(const char*,const char*,const char*);
    using Complete=int(*)(const char*,const float*,int,int,char*,int);
    HMODULE library=nullptr;
    Init init=nullptr;
    Complete complete=nullptr;
    std::string schema;
    void load() {
        if (complete) return;
        wchar_t path[32768];
        GetModuleFileNameW(nullptr,path,32768);
        auto dir=std::filesystem::path(path).parent_path();
        // Separate runtime state keeps commands independent of live Whistle streams.
        if (!library) library=LoadLibraryExW((dir/L"command.dll").c_str(),nullptr,
                         LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) throw L"Missing command.dll";
        auto loadModel=reinterpret_cast<Whistle::Load>(GetProcAddress(library,"cactus_load"));
        init=reinterpret_cast<Init>(GetProcAddress(library,"cactus_init"));
        auto run=reinterpret_cast<Complete>(GetProcAddress(library,"cactus_complete"));
        if(!init || !run || !loadModel) throw L"Incompatible command runtime";
        for(auto name:{L"needle3.cact",L"whistle.cact"}) {
            std::ifstream file(dir/name,std::ios::binary|std::ios::ate);
            auto length=file.tellg();
            if(length<=0 || length>50000000) throw L"Check model files.";
            std::vector<unsigned char> bytes(static_cast<size_t>(length));
            file.seekg(0);
            if(!file.read(reinterpret_cast<char*>(bytes.data()),length) ||
                loadModel(bytes.data(),bytes.size())<0) throw L"Could not load command model.";
        }
        std::ifstream file(dir/L"tools.json");
        schema.assign(std::istreambuf_iterator<char>(file),{});
        if(schema.empty()) throw L"Missing tools.json";
        complete=run;
    }
    Decision ask(std::wstring text,const std::vector<short>& audio={}) {
        load();
        if(init("",schema.c_str(),nullptr)<0) throw L"Could not initialize tools.";
        std::vector<float> pcm;
        for(short x:audio) pcm.push_back(x/32768.f);
        auto input=winrt::to_string(text);
        std::vector<char> buffer(65536);
        if(complete(audio.empty()?input.c_str():nullptr,pcm.empty()?nullptr:pcm.data(),
                    int(pcm.size()),160,buffer.data(),int(buffer.size()))<0)
            throw L"Try a shorter question.";
        using namespace winrt::Windows::Data::Json;
        auto response=JsonObject::Parse(winrt::to_hstring(buffer.data()));
        if(!audio.empty()) text=response.GetNamedString(L"audio_text",L"").c_str();
        if(text.empty()) return {L"",L"",L"No speech detected. Try again or type your question."};
        std::wstring proposed;
        auto calls=response.GetNamedArray(L"function_calls",nullptr);
        if(calls && calls.Size()==1) {
            auto call=calls.GetAt(0).GetObject();
            if(call.GetNamedObject(L"arguments").Size()==0)
                proposed=call.GetNamedString(L"name").c_str();
        }
        auto tool=validateTool(text,proposed,response.GetNamedNumber(L"confidence",0));
        return {text,tool,L"",tool!=proposed};
    }
};

struct Snapshot {
    int peak=0;
    double left=0,right=0;
    size_t frames=0;
    unsigned channels=0,gaps=0;
    std::deque<Moment> flags;
    void read(Monitor& mic) {
        std::lock_guard guard(mic.lock);
        channels=mic.channels;
        gaps=mic.gaps;
        flags=mic.diagnostics.moments;
        frames=std::min(mic.history.total,mic.history.data.size());
        peak=0;
        left=right=0;
        for(size_t i=0;i<frames;++i) {
            auto f=mic.history.back(i);
            left+=double(f.left)*f.left;
            right+=double(f.right)*f.right;
            peak=std::max({peak,std::abs(int(f.left)),std::abs(int(f.right))});
        }
    }
    std::wstring report(const std::wstring& tool) const {
        if(!frames) return L"Start monitoring and speak for a few seconds first.";
        if(tool==L"noise" || tool==L"clipping") {
            for(auto i=flags.rbegin();i!=flags.rend();++i) {
                if(tool==L"noise" ? (i->issue==Noise || i->issue==Hum) : i->issue==Clip)
                    return L"At "+std::to_wstring(i->at/rate)+L"s: "+advice[i->issue];
            }
            return L"No "+tool+L" warning among the last "+std::to_wstring(flags.size())+L" saved flags.";
        }
        if(peak<8) return L"No usable signal. Check mute or switch microphone.";
        if(tool==L"stereo") {
            if(channels<2) return L"Mono input. Channel comparison unavailable.";
            int diff=int(std::round(10*std::log10((left+1)/(right+1))));
            if(!diff) return L"Left and right levels are within 0.5 dB.";
            return std::wstring(diff>0?L"Left":L"Right")+L" channel stronger by "+std::to_wstring(abs(diff))+L" dB.";
        }
        int db=int(std::round(20*std::log10(peak/32768.)));
        std::wstring level=L"Input peak "+std::to_wstring(db)+L" dBFS over "+std::to_wstring(frames/rate)+L"s.";
        if(tool==L"volume") return level+(db<-40?L" Try increasing mic gain.":L" Measured before replay boost.");
        return level+L" Session gaps: "+std::to_wstring(gaps)+L". "+
            (flags.empty()?std::wstring(L"No saved warnings."):L"Latest: "+std::wstring(advice[flags.back().issue]));
    }
};
