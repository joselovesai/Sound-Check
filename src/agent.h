#pragma once
#include "speech.h"
#include <cwctype>
#include <endpointvolume.h>

struct Decision {
    std::wstring request, tool, error;
    bool fallback=false;
};

inline std::wstring validateTool(std::wstring text, std::wstring proposed, double confidence) {
    std::wstring query=L" ";
    for(auto c:text) {
        if(iswalnum(c)) query+=towlower(c);
        else if(query.back()!=L' ') query+=L' ';
    }
    query+=L' ';
    auto any=[&](std::initializer_list<const wchar_t*> phrases) {
        for(auto phrase:phrases)
            if(query.find(std::wstring(L" ")+phrase+L" ")!=std::wstring::npos) return true;
        return false;
    };
    if(any({L"replay",L"play back",L"play the",L"play my"})) {
        if(any({L"never",L"not",L"don t",L"dont",L"stop",L"why",L"louder",L"boost"})) return {};
        return L"replay";
    }
    if(any({L"muted",L"mute",L"unmuted"})) return L"mute";
    if(any({L"which mic",L"what mic",L"which microphone",L"what microphone",L"input device"})) return L"device";
    if(any({L"how long",L"duration",L"recording length"})) return L"duration";
    if(any({L"word count",L"how many words"})) return L"words";
    if(any({L"how fast",L"too fast",L"too slow",L"pace",L"speed"})) return L"pace";
    if(any({L"what did i say",L"last sentence",L"last words",L"last thing i said"})) return L"recap";
    if(any({L"how many flags",L"how many issues",L"how many problems",L"how many warnings"})) return L"flags";
    if(any({L"retake",L"redo",L"repeat",L"record again",L"re record",L"rerecord",L"start over"})) return L"retake";
    if(any({L"what should i do",L"improve",L"fix",L"advice",L"suggestions",L"tips"})) return L"advice";
    if(any({L"cut out",L"cuts",L"cutting",L"gaps",L"dropouts",L"disconnect",L"cut off"})) return L"gaps";
    if(any({L"clipping",L"clipped",L"distortion",L"distorted",L"audio clip",L"too loud",L"shouting"})) return L"clipping";
    if(any({L"noise",L"noisy",L"buzzing",L"hum",L"humming",L"background"})) return L"noise";
    if(any({L"stereo",L"left",L"right channel",L"balance",L"which side",L"one side"})) return L"stereo";
    if(any({L"mic volume",L"microphone volume",L"input volume",L"volume setting",L"mic set",L"microphone set",L"turned up"})) return L"volume";
    if(any({L"hear",L"heard",L"hearable",L"audible",L"understand",L"understandable",L"clear",L"clarity",L"quiet",L"soft",L"loud enough",L"how loud"})) return L"clarity";
    if(any({L"recording",L"record",L"take",L"interview",L"usable",L"good",L"okay",L"ok",L"quality",L"how did i sound",L"how do i sound"})) return L"quality";
    if(any({L"volume"})) return L"volume";
    if(any({L"mic",L"microphone",L"sound check",L"soundcheck"})) return L"diagnose";
    if(confidence>=0.45)
        for(auto name:{L"noise",L"stereo",L"volume",L"clipping",L"diagnose",L"quality",L"clarity",L"retake",L"gaps",L"advice",L"duration",L"pace",L"words",L"flags",L"recap",L"device",L"mute"})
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
        total=mic.history.total;
        last=mic.diagnostics.last;
        warnings=mic.diagnostics.warnings;
        sessionPeak=mic.diagnostics.sessionPeak;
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
    std::array<size_t,IssueCount> last{};
    size_t total=0, warnings=0, words=0, unclear=0;
    double speakingSpan=0;
    std::wstring recap, deviceId, deviceName;
    int sessionPeak=0;

    void transcript(Transcriber& speech) {
        std::lock_guard guard(speech.lock);
        words=unclear=0;
        recap.clear();
        double first=-1, end=0;
        for(auto& w:speech.words) {
            if(w.begin>=double(total)/rate) break;
            if(first<0) first=w.begin;
            end=w.end;
            ++words;
            if(w.probability<0.55) ++unclear;
            if(recap.size()>115) recap.erase(0,recap.find(L' ')+1);
            recap+=w.text+L" ";
        }
        speakingSpan=end-first;
    }
    std::wstring setting(bool muteOnly) const {
        try {
            ComPtr<IMMDevice> device;
            check(enumerator()->GetDevice(deviceId.c_str(),&device));
            ComPtr<IAudioEndpointVolume> volume;
            check(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,&volume));
            BOOL muted;
            float value;
            check(volume->GetMute(&muted));
            check(volume->GetMasterVolumeLevelScalar(&value));
            auto percent=std::to_wstring(int(std::round(value*100)))+L"%";
            if(muted) return L"Your mic is muted in Windows. Unmute it before recording. Volume is set to "+percent+L".";
            if(muteOnly) return L"No, your mic is on in Windows. Check the mute button in your recording app too.";
            return L"Your mic volume is set to "+percent+L" in Windows."+
                (value==0?L" Turn it up before recording.":L"");
        } catch(HRESULT) { return L"I couldn't read that mic's volume. Check Windows Sound settings."; }
    }
    std::wstring report(const std::wstring& tool) const {
        if(tool==L"device") return deviceName.empty()?L"Select a microphone first.":L"You selected "+deviceName+L".";
        if(tool==L"mute" || tool==L"volume") return setting(tool==L"mute");
        if(!frames) return L"Start monitoring and speak for a few seconds so I can check your recording.";
        auto time=[](size_t frame) {
            size_t seconds=frame/rate;
            return std::to_wstring(seconds/60)+L":"+(seconds%60<10?L"0":L"")+std::to_wstring(seconds%60);
        };
        if(tool==L"duration") return L"I monitored "+time(total)+L" (minutes:seconds). Replay covers up to the last 30 seconds.";
        if(tool==L"flags") return L"I flagged "+std::to_wstring(warnings)+L" possible issues. Clips available for review: "+std::to_wstring(flags.size())+L".";
        if(tool==L"words") return L"I picked up "+std::to_wstring(words)+L" words in the confirmed transcript.";
        if(tool==L"recap") return recap.empty()?L"I don't have a confirmed transcript yet.":L"Last words I picked up: "+recap;
        if(tool==L"pace") {
            if(words<12 || speakingSpan<5) return L"Speak for a little longer. I need at least 12 words over five seconds to estimate your pace.";
            int speed=int(std::round(60*words/speakingSpan));
            return L"About "+std::to_wstring(speed)+L" words a minute, including pauses."+
              (speed>175?L" Try pausing between key points.":L"");
        }
        if(tool==L"gaps") {
            if(last[Gap]) return L"Possible interruption at "+time(last[Gap])+L". Listen there for missing words.";
            if(last[Lost]) return L"The mic went silent near "+time(last[Lost])+L". Check whether that was an intentional pause.";
            return L"I didn't detect any breaks in the audio.";
        }
        if(tool==L"noise") {
            if(last[Hum]) return L"I picked up a possible hum at "+time(last[Hum])+L". Check nearby fans and power cables.";
            if(last[Noise]) return L"Yes, possible steady background noise at "+time(last[Noise])+L". Move away from it and try another sentence.";
            return L"I didn't detect steady noise or humming. Listen back for other voices or music.";
        }
        if(tool==L"clipping") return last[Clip] ?
            L"Yes, a loud sound may have distorted the recording near "+time(last[Clip])+L". Listen there and lower mic volume if it sounds harsh." :
            L"I didn't detect any overloaded peaks. Even loud speech can be clear.";
        if(tool==L"stereo") {
            if(channels<2) return L"This mic sends one combined signal, so I can't compare left and right.";
            int diff=int(std::round(10*std::log10((left+1)/(right+1))));
            if(peak<8) return L"There's too little sound to compare sides.";
            if(abs(diff)<3) return L"Both sides are picking up about the same volume.";
            return std::wstring(diff>0?L"The left":L"The right")+L" side is louder. If the voice sounds centered on replay, you can keep the take.";
        }
        if(tool==L"diagnose") return peak<8 ? L"I'm getting silence. Check the mute button and mic connection." :
            L"Yes, the mic picked up sound recently. "+(words?std::to_wstring(words)+L" words came through in the transcript.":std::wstring(L"I haven't confirmed speech yet."));
        if(sessionPeak<8) return L"No usable sound came through. Check mute and record a short test first.";
        if(total<rate*2) return L"Too early to tell. Speak for a few more seconds.";
        bool clear=words>=4 && unclear*4<=words;
        if(tool==L"clarity") {
            if(clear) return L"Yes, I could follow most of the speech. Listen once with Boost replay off to check the original volume.";
            if(last[Quiet]) return L"The original sound was faint near "+time(last[Quiet])+L". Try replaying without the boost before moving closer.";
            return L"I can't confirm the words were clear yet. Listen back for names and key details.";
        }
        for(auto issue:{Clip,Gap,Lost,Noise,Hum}) {
            if(!last[issue]) continue;
            std::wstring lead=tool==L"retake"?L"Check this part before deciding: ":L"I'd review one spot: ";
            return lead+time(last[issue])+L". "+advice[issue]+L" Repeat only if words are hard to hear.";
        }
        if(!clear) {
            if(last[Quiet]) return L"The recording was quiet. Listen with Boost replay off. If words are hard to hear, move closer and repeat that line.";
            return L"I heard sound, but couldn't confirm enough clear words. Replay a sentence before deciding.";
        }
        if(tool==L"retake") return L"I'd keep this take. I could follow the speech and found no major audio problems.";
        if(tool==L"advice") return L"Keep your mic at this distance. Check names and important quotes once before you wrap up.";
        if(last[Quiet]) return L"Yes, the speech came through clearly, though some parts were quiet. Check them with Boost replay off.";
        if(last[Balance]) return L"Yes, it sounds usable. One side was louder, but I could follow the speech. Check both headphones once.";
        return L"Yes, I'd keep this take. I could follow the speech and didn't detect any major audio problems.";
    }
};
