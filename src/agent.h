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
    if(any({L"stop playback",L"stop reading",L"stop replay",L"stop playing"})) return L"stopAudio";
    if(any({L"never",L"not",L"don t",L"dont",L"stop"}) && any({L"read",L"play",L"replay"})) return {};
    if(any({L"why is replay louder",L"why is playback louder",L"boost",L"amplified"})) return L"boost";
    if(any({L"retake",L"redo",L"record again",L"re record",L"rerecord",L"start over",L"do it again",L"record it again",L"another take",L"repeat",L"take it again",L"do it over",L"record it over"})) return L"retake";
    if(any({L"read",L"readback",L"say it back"})) return L"read";
    if(any({L"replay",L"play",L"listen back",L"hear it again"})) {
        if(any({L"flag",L"flagged",L"issue",L"problem",L"problematic",L"bad part",L"mistake",L"warning"}))
            return any({L"first",L"earliest"}) ? L"firstClip":L"replay";
        if(any({L"five",L"5"})) return L"play5";
        if(any({L"ten",L"10"})) return L"play10";
        if(any({L"fifteen",L"15"})) return L"play15";
        if(any({L"twenty",L"20"})) return L"play20";
        return L"listen";
    }
    if(any({L"transcription confidence",L"transcript confidence",L"word confidence",L"how accurate"})) return L"wordConfidence";
    if(any({L"confidence",L"how sure",L"how confident",L"certain"})) return L"confidence";
    if(any({L"rate",L"grade",L"score",L"rating",L"out of ten",L"out of 10",L"how good"})) return L"rating";
    if(any({L"am i recording",L"are you recording",L"still recording",L"is it recording",L"are you listening",L"is it running",L"am i live"})) return L"status";
    if(any({L"saved",L"file",L"where is it",L"storage"})) return L"storage";
    if(any({L"how much can",L"buffer",L"how far back"})) return L"buffer";
    if(any({L"privacy",L"private",L"offline",L"cloud",L"internet"})) return L"privacy";
    if(any({L"help",L"what can i ask",L"what can you do"})) return L"help";
    if(any({L"longest pause",L"longest break"})) return L"pause";
    if(any({L"how many pauses",L"pause count"})) return L"pauses";
    if(any({L"first word",L"first words",L"beginning",L"how did i start"})) return L"opening";
    if(any({L"when did i start speaking",L"first spoke",L"start talking"})) return L"firstSpeech";
    if(any({L"when did i stop",L"last spoke",L"stop talking"})) return L"lastSpeech";
    if(any({L"how many unclear",L"how many uncertain"})) return L"uncertainCount";
    if(any({L"unclear words",L"which words",L"misheard",L"uncertain words"})) return L"uncertain";
    if(any({L"what line",L"which line",L"what part",L"which part",L"where should i",L"worst part",L"go over"})) return L"review";
    if(any({L"first issue",L"first problem",L"first flag"})) return L"firstIssue";
    if(any({L"latest issue",L"last issue",L"last problem",L"last flag",L"what happened"})) return L"lastIssue";
    if(any({L"loudest",L"biggest peak"})) return L"loudest";
    if(any({L"how long did i speak",L"speaking time"})) return L"span";
    if(any({L"how many clips",L"clips available"})) return L"clips";
    if(any({L"mic volume",L"microphone volume",L"volume of my mic",L"volume of the microphone",L"volume percentage"})) return L"volume";
    int issue=-1;
    if(any({L"clipping",L"clip",L"clipped",L"distortion",L"distorted",L"too loud",L"shouted"})) issue=Clip;
    else if(any({L"hum",L"humming",L"buzz",L"buzzing"})) issue=Hum;
    else if(any({L"noise",L"noisy",L"interference",L"background"})) issue=Noise;
    else if(any({L"dropouts",L"gaps",L"gap",L"cut out",L"cutting out"})) issue=Gap;
    else if(any({L"silence",L"silent",L"went silent",L"lost signal"})) issue=Lost;
    else if(any({L"quiet",L"faint",L"low volume",L"too soft"})) issue=Quiet;
    else if(any({L"spikes",L"spike",L"jump",L"jumps",L"volume change",L"volume changes"})) issue=Jump;
    else if(any({L"uneven",L"imbalance",L"unbalanced",L"one sided"})) issue=Balance;
    if(issue>=0) {
        std::wstring action;
        if(any({L"how many",L"how often",L"count"})) action=L"count";
        else if(any({L"first",L"earliest"})) action=L"first";
        else if(any({L"when",L"where",L"last",L"latest"})) action=L"last";
        else if(any({L"fix",L"reduce",L"avoid",L"prevent",L"improve",L"get rid"})) action=L"fix";
        else if(issue==Clip) return L"clipping";
        else if(issue==Noise) return L"noise";
        else action=L"last";
        return action+std::to_wstring(issue);
    }
    if(any({L"good or bad",L"bad or good",L"not bad",L"wasn t",L"isn t"} )
       && any({L"bad",L"good",L"poor"})) return L"verdict";
    if(any({L"bad",L"poor",L"terrible",L"awful",L"unusable",L"not good",L"no good",L"not usable",L"not okay",L"not ok",L"rough",L"messed up"})) return L"negativeQuality";
    if(any({L"review",L"evaluate",L"assess",L"usable",L"keep it",L"ready to send",L"ready to post",L"publish"})) return L"quality";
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
    if(any({L"recording",L"record",L"setup",L"set up",L"session",L"voice note",L"podcast",L"audio",L"sound",L"footage",L"conversation",L"take",L"interview",L"usable",L"good",L"okay",L"ok",L"quality",L"how did i sound",L"how do i sound",L"how was it",L"how is it",L"how did it go"})) return L"quality";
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
        if(audio.empty()) {
            auto direct=validateTool(text,L"",0);
            if(!direct.empty()) return {text,direct,L"",true};
        }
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
        first=mic.diagnostics.first;
        counts=mic.diagnostics.counts;
        peakAt=mic.diagnostics.peakAt;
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

    std::array<size_t,IssueCount> first{},counts{};
    size_t peakAt=0, pauses=0;
    double firstWord=0, lastWord=0, longest=0, pauseAt=0, probability=0;
    std::wstring opening, uncertain, fullText, nearby;
    bool live=false, finishing=false;
    int priority() const {
        for(int i:{Clip,Gap,Lost,Noise,Hum,Quiet,Jump,Balance})
            if(last[i]) return i;
        return -1;
    }
    std::wstring assessment(const std::wstring& tool) const {
        auto context=live?std::wstring(L"So far: "):std::wstring();
        if(total<2*rate) return L"Too early to judge. Speak a full sentence first.";
        if(sessionPeak<8) return L"I got silence. Check mute and try another take.";
        if(finishing) return L"I'm finishing the transcript. Ask again in a moment.";
        if(words<4) return context+L"I need more than a few words to judge clarity. Try a full sentence.";
        int confidence=int(std::round(100*probability/words));
        if(tool==L"wordConfidence") return L"Average word confidence: "+std::to_wstring(confidence)+L"%. Check names and numbers by ear.";
        bool weak=unclear*4>words || confidence<60;
        std::wstring trust=words<10 || weak ? L"Low" : words>=25 && confidence>=85 ? L"High" : L"Moderate";
        if(tool==L"confidence") return trust+L" confidence in this review. I checked "+std::to_wstring(words)+L" words. "+std::to_wstring(unclear)+L" were uncertain.";
        int issue=priority();
        int points=10;
        if(last[Clip]) points-=2;
        if(last[Gap]) points-=2;
        if(last[Lost]) --points;
        if(last[Noise] || last[Hum]) --points;
        if(last[Quiet] || last[Jump] || last[Balance]) --points;
        if(weak) points-=2;
        points=std::max(1,points);
        std::wstring rating=std::to_wstring(points)+L"/10 estimated. "+trust+L" confidence. ";
        std::wstring tip=issue<0 ? L"No major sound issues detected." :
            L"At "+clockText(last[issue])+L": "+advice[issue];
        if(tool==L"rating") return context+rating+(weak?L"Check unclear words in the transcript. ":L"")+tip;
        if(tool==L"review") {
            if(issue<0) return weak?L"Check the words marked [?] before deciding.":L"No problem spot stood out.";
            return tip+(nearby.empty()?L"":L" Near: "+nearby);
        }
        if(tool==L"advice") return issue>=0?tip:weak?L"Try a slower sentence and check the words marked [?].":L"Keep the mic steady and check the names once before wrapping up.";
        if(tool==L"clarity") return weak?L"I struggled with some words. Listen to the parts marked [?] before deciding.":
            context+L"I could follow most of the speech. "+tip;
        bool serious=last[Clip] || last[Gap] || last[Lost] || last[Noise] || last[Hum];
        if(tool==L"retake") {
            if(serious) return context+L"Check "+clockText(last[issue])+L" first. Repeat just that line if you lost words."+(nearby.empty()?L"":L" Near: "+nearby);
            if(weak) return L"Listen to the uncertain words first. Repeat any line you can't follow.";
            return context+L"I'd keep this take. No need to start over. "+tip;
        }
        if(tool==L"negativeQuality") {
            if(serious) return context+L"There was a problem, but the whole take may still be usable. "+tip;
            if(weak) return context+L"I can't tell if it was bad. Replay the words marked [?] to check.";
            return context+L"No, it sounds usable. "+tip;
        }
        if(tool==L"verdict" && !serious && !weak) return context+L"I'd keep this take. "+tip;
        if(serious) return context+L"Review this spot before using it. "+tip;
        if(weak) return context+L"I'm unsure. Some words were hard to follow. Check the transcript against the audio.";
        return context+L"Yes, I'd keep it. "+tip;
    }
    static std::wstring clockText(size_t frame) {
        size_t seconds=frame/rate;
        return std::to_wstring(seconds/60)+L":"+(seconds%60<10?L"0":L"")+std::to_wstring(seconds%60);
    }
    void transcript(Transcriber& speech) {
        std::lock_guard guard(speech.lock);
        words=unclear=pauses=0;
        probability=longest=pauseAt=0;
        opening.clear();
        uncertain.clear();
        fullText.clear();
        nearby.clear();
        int issue=priority();
        double focus=issue<0?-10:double(last[issue])/rate;
        recap.clear();
        double first=-1, end=0;
        for(auto& w:speech.words) {
            if(w.begin>=double(total)/rate) break;
            if(first<0) first=w.begin;
            if(words && w.begin-end>=1) {
                ++pauses;
                if(w.begin-end>longest) {longest=w.begin-end; pauseAt=end;}
            }
            if(w.probability<0.55 && uncertain.size()<95) uncertain+=w.text+L" ";
            if(words<10) opening+=w.text+L" ";
            if(w.begin<=focus+1 && w.end>=focus-1 && nearby.size()<55) nearby+=w.text+L" ";
            fullText+=w.text+L" ";
            probability+=w.probability;
            end=w.end;
            ++words;
            if(w.probability<0.55) ++unclear;
            if(recap.size()>115) recap.erase(0,recap.find(L' ')+1);
            recap+=w.text+L" ";
        }
        firstWord=first; lastWord=end;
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
        if(tool==L"help") return L"Try: Rate my interview. Which words were unclear? Should I redo it? Read it back. Play the last 10 seconds.";
        if(tool==L"privacy") return L"I check sound and words on this computer. You can use me offline.";
        if(tool==L"storage") return L"I keep the transcript, recent audio and up to five clips in memory. Starting again clears them. Use a recorder to save the full interview.";
        if(tool==L"boost") return L"Boost replay makes quiet clips louder when you listen. Turn it off to hear the original level.";
        if(tool==L"status") return live?L"Yes, I'm monitoring now. Use a recorder if you need the full file.":L"Monitoring is off. Click Start monitoring to listen.";
        if(!frames) return L"Start monitoring and speak for a few seconds so I can check your recording.";
        if(tool==L"negativeQuality" || tool==L"verdict" || tool==L"quality" || tool==L"rating" || tool==L"confidence" || tool==L"wordConfidence" ||
           tool==L"review" || tool==L"advice" || tool==L"retake" || tool==L"clarity") return assessment(tool);
        if(!tool.empty() && tool.back()>=L'0' && tool.back()<L'0'+IssueCount) {
            int i=tool.back()-L'0';
            auto action=tool.substr(0,tool.size()-1);
            static constexpr const wchar_t* names[]={L"Silent stretches",L"Sound breaks",L"Distorted peaks",L"Hums",L"Noisy stretches",L"Quiet stretches",L"Volume jumps",L"Uneven sides"};
            if(action==L"fix") return advice[i];
            if(action==L"count") return std::wstring(names[i])+L" flagged: "+std::to_wstring(counts[i])+L".";
            if(!last[i]) return std::wstring(names[i])+L": none detected.";
            return std::wstring(action==L"first"?L"First at ":L"Latest at ")+clockText(action==L"first"?first[i]:last[i])+L". "+advice[i];
        }
        if(tool==L"buffer") return L"You can replay the last "+std::to_wstring(frames/rate)+L" seconds. The limit is 30 seconds.";
        if(tool==L"clips") return std::to_wstring(flags.size())+L" clips are ready for review after you stop.";
        if(tool==L"loudest") return peakAt?L"The loudest moment was near "+clockText(peakAt)+L".":L"I didn't find a peak.";
        if(tool==L"firstIssue" || tool==L"lastIssue") {
            if(!warnings) return L"No issues flagged yet.";
            int best=-1;
            const auto& at=tool==L"firstIssue"?first:last;
            for(int i=0;i<IssueCount;++i)
                if(at[i] && (best<0 || (tool==L"firstIssue"?at[i]<at[best]:at[i]>at[best]))) best=i;
            if(best>=0) return clockText(at[best])+L"  "+advice[best];
        }
        if(tool==L"opening" || tool==L"firstSpeech" || tool==L"lastSpeech" || tool==L"span" ||
           tool==L"pause" || tool==L"pauses" || tool==L"uncertain" || tool==L"uncertainCount") {
            if(!words) return L"I don't have confirmed words yet.";
            if(tool==L"opening") return L"You began with: "+opening;
            if(tool==L"firstSpeech") return L"The first words came through at "+clockText(size_t(firstWord*rate))+L".";
            if(tool==L"lastSpeech") return L"The latest words ended at "+clockText(size_t(lastWord*rate))+L".";
            if(tool==L"span") return L"From the first word to the last: "+std::to_wstring(int(speakingSpan))+L" seconds, including pauses.";
            if(tool==L"pause") return longest<1?L"No gap of a second or more between recognized words.":L"Longest gap between words: "+std::to_wstring(int(longest))+L" seconds near "+clockText(size_t(pauseAt*rate))+L".";
            if(tool==L"pauses") return std::to_wstring(pauses)+L" gaps of at least one second between recognized words.";
            if(tool==L"uncertain") return uncertain.empty()?L"No words were marked uncertain.":L"Double-check these words: "+uncertain;
            return std::to_wstring(unclear)+L" of "+std::to_wstring(words)+L" words were marked uncertain.";
        }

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
        return L"Try asking me to rate the take or check the microphone.";
    }
};
