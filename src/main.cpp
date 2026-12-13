#include "agent.h"
#include "activity.h"
#include <sapi.h>
#pragma comment(lib,"sapi.lib")
#include <mmsystem.h>
#include <shellapi.h>
#pragma comment(lib,"shell32.lib")

namespace {
Monitor monitor;
std::vector<Input> sources;
HWND answer, picker, toggle, replay, flags, playFlag, boost;
std::wstring replayLevel;
HFONT normal, title;
std::wstring message = L"Ready";
std::vector<BYTE> wave;
bool running = false;
bool preparing=false, warmed=false, awaitingAudio=false;
HWND autoBox;
bool autoEnabled=false, autoTake=false, autoBlocked=false, cancelPrepare=false;
bool hotkeyRegistered=false;
int missingPolls=0;
std::wstring autoEndpoint;
constexpr int monitorHotkey=1;
constexpr UINT autoPoll=3;
std::jthread warmup;
std::atomic_int phase=0;
std::wstring prepError;
ULONGLONG prepStart=0;
ULONGLONG replayEnd = 0;
ComPtr<ISpVoice> narrator;
bool reading=false;
void cancelReplay() {
    if(reading && narrator) narrator->Speak(nullptr,SPF_PURGEBEFORESPEAK,nullptr);
    reading=false;
    PlaySound(nullptr,nullptr,0);
    replayEnd = 0;
    EnableWindow(boost,TRUE);
    SetWindowText(replay,L"Replay buffer");
}
constexpr COLORREF mint = RGB(102,241,198);
constexpr COLORREF muted = RGB(166,183,203);

Transcriber speech;
HWND transcript, excerpt, heading, showTimes;
unsigned shownRevision=0;
size_t focusFrame=0;
bool reviewing=false;
std::wstring stamp(double time) {
    int seconds=int(time);
    return std::to_wstring(seconds/60)+L":"+(seconds%60<10?L"0":L"")+
           std::to_wstring(seconds%60)+L"."+std::to_wstring(int(time*10)%10);
}
void updateTranscript(bool force=false) {
    std::lock_guard guard(speech.lock);
    if (!force && shownRevision==speech.revision) return;
    shownRevision=speech.revision;
    std::wstring lines, quote;
    double focus=double(focusFrame)/rate;
    bool detailed=SendMessage(showTimes,BM_GETCHECK,0,0)==BST_CHECKED;
    double previous=-10;
    for (const auto& word:speech.words) {
        bool uncertain=word.probability<0.55;
        if (detailed || word.begin-previous>0.65) {
            if (!lines.empty()) lines+=L"\r\n";
            lines+=stamp(word.begin)+L"   ";
        }
        lines+=word.text+(uncertain?L" [?] ":L" ");
        previous=word.end;
        if (reviewing && word.end>focus-2 && word.begin<focus+2)
            quote+=word.text+(uncertain?L" [?] ":L" ");
    }
    if (!speech.draft.empty()) lines+=L"\r\nDraft   "+speech.draft;
    SetWindowText(transcript,lines.c_str());
    SendMessage(transcript,EM_SETSEL,lines.size(),lines.size());
    SendMessage(transcript,EM_SCROLLCARET,0,0);
    SetWindowText(heading,speech.status.c_str());
    if (reviewing && quote.empty()) quote=L"No matching words yet.";
    SetWindowText(excerpt,quote.c_str());
}
void reviewSelection() {
    auto index=SendMessage(flags,CB_GETCURSEL,0,0);
    reviewing=index>=0 && size_t(index)<monitor.diagnostics.moments.size();
    if (reviewing) focusFrame=monitor.diagnostics.moments[index].at;
    updateTranscript(true);
}

HWND alertWindow{};
std::wstring headline, instruction;
bool compact=false, expanded=false;
int bars=0;
std::wstring preview;
NOTIFYICONDATAW tray{};
constexpr UINT trayEvent=WM_APP+1;
UINT taskbarCreated=0;
bool trayAttached=false;

constexpr auto runKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto preferences=L"Software\\SoundCheck";
constexpr auto mainClass=L"SoundCheckBackgroundWindow";
bool launchAtSignIn() {
    return RegGetValueW(HKEY_CURRENT_USER,runKey,L"SoundCheck",RRF_RT_REG_SZ,nullptr,nullptr,nullptr)==ERROR_SUCCESS;
}
bool setLaunchAtSignIn(bool enabled) {
    HKEY key;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_SET_VALUE,&key)!=ERROR_SUCCESS) return false;
    LONG result=ERROR_FILE_NOT_FOUND;
    if(enabled) {
        wchar_t exe[32768];
        DWORD n=GetModuleFileNameW(nullptr,exe,32768);
        if(n && n<32768) {
            auto command=L"\""+std::wstring(exe,n)+L"\" --background";
            result=RegSetValueExW(key,L"SoundCheck",0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),
                                  DWORD((command.size()+1)*sizeof(wchar_t)));
        }
    } else result=RegDeleteValueW(key,L"SoundCheck");
    RegCloseKey(key);
    return result==ERROR_SUCCESS || (!enabled && result==ERROR_FILE_NOT_FOUND);
}
bool savedAutoMode() {
    DWORD enabled=0, bytes=sizeof(enabled);
    return RegGetValueW(HKEY_CURRENT_USER,preferences,L"AutoMonitor",RRF_RT_REG_DWORD,nullptr,&enabled,&bytes)==ERROR_SUCCESS && enabled;
}
bool rememberAutoMode() {
    HKEY key;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,preferences,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS) return false;
    DWORD value=autoEnabled;
    LONG result=RegSetValueExW(key,L"AutoMonitor",0,REG_DWORD,reinterpret_cast<const BYTE*>(&value),sizeof(value));
    RegCloseKey(key);
    return result==ERROR_SUCCESS;
}
bool attachTray(HWND owner) {
    tray.cbSize=sizeof(tray);
    tray.hWnd=owner;
    tray.uID=1;
    tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    tray.uCallbackMessage=trayEvent;
    tray.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101));
    if(!tray.hIcon) tray.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
    wcscpy_s(tray.szTip,L"SoundCheck | Alt+S to start or stop");
    return trayAttached=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
}

void panel(HWND owner) {
    MONITORINFO m{sizeof(m)};
    if(!GetMonitorInfo(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&m)) return;
    int width=expanded?530:380, height=expanded?216:138;
    SetWindowPos(alertWindow,HWND_TOPMOST,m.rcWork.right-width-20,m.rcWork.top+18,
                 width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(alertWindow,nullptr,FALSE);
}

LRESULT CALLBACK alertProc(HWND w,UINT msg,WPARAM a,LPARAM b) {
    if(msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if(msg==WM_LBUTTONUP) {expanded=!expanded; panel(tray.hWnd);return 0;}
    if(msg!=WM_PAINT) return DefWindowProc(w,msg,a,b);
    PAINTSTRUCT ps{};
    auto dc=BeginPaint(w,&ps);
    RECT r{}; GetClientRect(w,&r);
    auto brush=(HBRUSH)GetStockObject(DC_BRUSH);
    SetDCBrushColor(dc,compact?RGB(13,28,40):RGB(32,23,30)); FillRect(dc,&r,brush);
    const auto accent=compact?RGB(82,236,189):RGB(255,173,116);
    RECT stripe{0,0,5,r.bottom};
    SetDCBrushColor(dc,accent); FillRect(dc,&stripe,brush);
    auto old=SelectObject(dc,normal);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,accent);
    TextOut(dc,17,9,headline.c_str(),int(headline.size()));
    RECT action{r.right-104,9,r.right-12,30};
    DrawTextW(dc,expanded?L"Collapse":L"Expand",-1,&action,DT_RIGHT|DT_SINGLELINE|DT_NOPREFIX);
    SetTextColor(dc,RGB(255,250,248));
    RECT guidance{17,34,r.right-12,56};
    DrawTextW(dc,instruction.c_str(),-1,&guidance,DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    for(int i=0;i<24;++i) {
        RECT cell{17+i*9,61,23+i*9,65};
        SetDCBrushColor(dc,i>=bars?RGB(42,62,75):accent);
        FillRect(dc,&cell,brush);
    }
    SetTextColor(dc,RGB(185,205,218));
    RECT excerpt{17,76,r.right-12,r.bottom-8};
    DrawTextW(dc,preview.c_str(),-1,&excerpt,DT_WORDBREAK|DT_END_ELLIPSIS|DT_NOPREFIX);
    SelectObject(dc,old);
    EndPaint(w,&ps);
    return 0;
}
void liveAlert(HWND owner) {
    int issue=-1;
    size_t at=0, elapsed=0;
    int level=-96;
    {
        std::lock_guard guard(monitor.lock);
        auto& d=monitor.diagnostics;
        elapsed=d.processed; level=d.level;
        for(int i:{Lost,Gap,Clip,Quiet,Hum,Noise}) {
            if(d.until[i]>d.processed && (issue<0 || d.last[i]>at)) {
                issue=i; at=d.last[i];
            }
        }
    }
    static const wchar_t* titles[]={L"No sound",L"Sound cut out",L"Too loud",L"Possible hum",L"Background noise",L"Too quiet"};
    static const wchar_t* tips[]={L"Check mute, then repeat that line.",L"Check your mic and repeat that line.",L"Step back a little and repeat that line.",L"Check the cable and try that line again.",L"Find a quieter spot and repeat that line.",L"Move closer and repeat that line."};
    bool healthy=issue<0;
    auto next=healthy ? L"SoundCheck  LIVE  "+Snapshot::clockText(elapsed)
                      : Snapshot::clockText(at)+L"  "+titles[issue];
    std::wstring tip=healthy?L"No audio issues detected right now.":tips[issue];
    int meter=std::clamp((level+68)*24/64,0,24);
    std::wstring words;
    {
        std::lock_guard guard(speech.lock);
        size_t keep=expanded?34:12;
        for(size_t i=speech.words.size()>keep?speech.words.size()-keep:0;i<speech.words.size();++i)
            words+=speech.words[i].text+L" ";
        if(!speech.draft.empty()) words+=speech.draft;
    }
    size_t max=expanded?370:108;
    if(words.size()>max) {
        auto boundary=words.find(L' ',words.size()-max);
        words=L"…"+words.substr(boundary==std::wstring::npos?words.size()-max:boundary+1);
    }
    if(words.empty()) words=L"Waiting for speech…";
    bool visible=IsWindowVisible(alertWindow)!=FALSE;
    if(visible && next==headline && meter==bars && instruction==tip && preview==words) return;
    compact=healthy; bars=meter; headline=next; instruction=tip; preview=std::move(words);
    if(!visible) panel(owner);
    else InvalidateRect(alertWindow,nullptr,FALSE);
}
void stop(const std::wstring& reason) {
    ShowWindow(alertWindow,SW_HIDE);
    monitor.stop();
    speech.closing=true;
    EnableWindow(toggle,speech.done && !sources.empty());
    running = false;
    autoTake=false;
    if(awaitingAudio) {awaitingAudio=false; SetWindowText(answer,reason.c_str());}
    SendMessage(flags,CB_RESETCONTENT,0,0);
    for (auto& event : monitor.diagnostics.moments) {
        auto seconds=event.at/rate;
        std::wstring line=std::to_wstring(seconds/60)+L":"+(seconds%60<10 ? L"0":L"")+
            std::to_wstring(seconds%60)+L"   "+advice[event.issue];
        SendMessage(flags,CB_ADDSTRING,0,LPARAM(line.c_str()));
    }
    bool any=!monitor.diagnostics.moments.empty();
    EnableWindow(flags,any);
    EnableWindow(playFlag,any);
    if (any) SendMessage(flags,CB_SETCURSEL,monitor.diagnostics.moments.size()-1,0);
    reviewSelection();
    message = reason;
    SetWindowText(toggle,L"Start monitoring");
    EnableWindow(picker,TRUE);
    EnableWindow(replay,monitor.history.total > 0);
}

int selected() { return int(SendMessage(picker,CB_GETCURSEL,0,0)); }

void refresh() {
    auto next = inputs();
    if (next == sources) {
        if (sources.empty()) message=L"No microphone connected";
        return;
    }
    int old = selected();
    auto id = old >= 0 ? sources[old].id : L"";
    SendMessage(picker,CB_RESETCONTENT,0,0);
    int match = -1;
    for (int i=0; i<int(next.size()); ++i) {
        SendMessage(picker,CB_ADDSTRING,0,LPARAM(next[i].name.c_str()));
        if (next[i].id == id) match=i;
    }
    if (running && match<0) {
        monitor.stop();
        if (monitor.history.total) monitor.diagnostics.flag(Lost,monitor.history.total,monitor.history);
        stop(L"Input disconnected. Select a microphone.");
    }
    sources = std::move(next);
    SendMessage(picker,CB_SETCURSEL,match<0 ? 0 : match,0);
    EnableWindow(toggle,!preparing && !sources.empty() && (running || speech.done));
    if (sources.empty()) message=L"No microphone connected";
    else if (id.empty()) message=L"Ready";
}

void play(const History& audio) {
    if (replayEnd || reading) {
        cancelReplay();
        message=L"Replay stopped";
        return;
    }
    auto samples = audio.mono();
    int peak = 0;
    for (int sample : samples) peak = std::max(peak, std::abs(sample));
    if (peak < 8) {
        message=L"Silent input. Check mic mute or choose another mic.";
        return;
    }
    // Gain applies only to playback. Preserve levels for diagnostics.
    bool amplify=SendMessage(boost,BM_GETCHECK,0,0)==BST_CHECKED;
    double gain = amplify ? std::clamp(12000.0/peak, 1.0, 8.0) : 1.0;
    wchar_t gainText[48];
    swprintf_s(gainText,L"%.1fx louder on replay",gain);
    replayLevel=gain==1.0 ? L"Original level" : gainText;
    for (short& sample : samples) sample = short(sample*gain);
    DWORD length = DWORD(samples.size()*2);
    wave.resize(44 + length);
    auto put = [](int index, DWORD value, int count=4) {
        memcpy(wave.data()+index,&value,count);
    };
    memcpy(wave.data(),"RIFF",4);
    put(4,36+length);
    memcpy(wave.data()+8,"WAVEfmt ",8);
    put(16,16);
    put(20,1,2);
    put(22,1,2);
    put(24,rate);
    put(28,rate*2);
    put(32,2,2);
    put(34,16,2);
    memcpy(wave.data()+36,"data",4);
    put(40,length);
    memcpy(wave.data()+44,samples.data(),length);
    if (!PlaySound(reinterpret_cast<LPCWSTR>(wave.data()),nullptr,
                   SND_MEMORY|SND_ASYNC|SND_NODEFAULT)) message=L"Playback unavailable";
    else {
        replayEnd=GetTickCount64()+samples.size()*1000/rate;
        SetWindowText(replay,L"Stop replay");
        EnableWindow(boost,FALSE);
        message=L"Playing   /   "+replayLevel;
    }
}

HWND askButton, voiceButton, question;
Monitor commandMic;
Agent agent;
Snapshot snapshot;
Decision decision;
std::jthread reasoning;
std::atomic_bool ready=false;
bool busy=false;
ULONGLONG listenUntil=0;

void showAnswer(const std::wstring& reply) {
    SetWindowText(answer,reply.c_str());
}

void collectEvidence() {
    snapshot.live=running;
    snapshot.finishing=!running && !speech.done;
    snapshot.read(monitor);
    snapshot.transcript(speech);
    snapshot.deviceId.clear();
    snapshot.deviceName.clear();
    if (selected()>=0) {
        snapshot.deviceId=sources[selected()].id;
        snapshot.deviceName=sources[selected()].name;
    }
}

void ask(std::wstring prompt,std::vector<short> audio={}) {
    busy=true;
    EnableWindow(askButton,FALSE);
    EnableWindow(voiceButton,FALSE);
    showAnswer(L"Checking your audio...");
    reasoning=std::jthread([prompt=std::move(prompt),audio=std::move(audio)] {
        try {
            winrt::init_apartment();
            struct Cleanup {
                ~Cleanup() {
                    winrt::clear_factory_cache();
                    winrt::uninit_apartment();
                }
            } cleanup;
            decision=agent.ask(prompt,audio);
        } catch(const wchar_t* error) {
            decision={L"",L"",error};
        } catch(...) {
            decision={L"",L"",L"Command unavailable. Try a short typed request."};
        }
        ready=true;
    });
}

void voice() {
    if (busy) return;
    if (!listenUntil) {
        if (selected()<0) {showAnswer(L"Select a microphone first."); return;}
        cancelReplay();
        collectEvidence();
        commandMic.start(sources[selected()].id);
        listenUntil=GetTickCount64()+7000;
        SetWindowText(voiceButton,L"Finish question");
        EnableWindow(askButton,FALSE);
        showAnswer(L"Listening for up to 7 seconds. Speak now, then click Finish question.");
        return;
    }
    commandMic.stop();
    listenUntil=0;
    SetWindowText(voiceButton,L"Ask by voice");
    auto audio=commandMic.history.mono();
    commandMic.history={};
    if (FAILED(commandMic.status) || audio.size()<rate/3) {
        EnableWindow(askButton,TRUE);
        showAnswer(L"Could not hear a question. Try again or type it.");
        return;
    }
    ask(L"",std::move(audio));
}

void agentTick() {
    if (listenUntil && GetTickCount64()>=listenUntil) voice();
    if (!busy || !ready.exchange(false)) return;
    reasoning.join();
    busy=false;
    EnableWindow(askButton,TRUE);
    EnableWindow(voiceButton,TRUE);
    if (!decision.error.empty()) {showAnswer(decision.error);return;}
    auto tool=decision.tool;
    SetWindowText(question,decision.request.c_str());
    if (tool.empty()) {
        showAnswer(L"Could you rephrase that? Try: Was the recording clear?");
        return;
    }
    if(tool==L"stopAudio") {
        cancelReplay();
        showAnswer(L"Playback stopped.");
        return;
    }
    if(tool!=L"replay" && tool!=L"firstClip" && tool!=L"read" && tool!=L"listen" && !tool.starts_with(L"play")) {
        showAnswer(snapshot.report(tool));
        return;
    }
    if(running) {showAnswer(L"Stop monitoring, then click Ask again so the mic won't pick up playback.");return;}
    cancelReplay();
    if(tool==L"read") {
        if(snapshot.finishing) {showAnswer(L"Wait for the final words, then click Ask again.");return;}
        if(snapshot.fullText.empty()) {showAnswer(L"I don't have words to read yet.");return;}
        if(!narrator && SUCCEEDED(CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&narrator)))) {
            // Use the default Windows playback device even if SAPI has no output token.
            ComPtr<ISpMMSysAudio> output;
            if(SUCCEEDED(CoCreateInstance(CLSID_SpMMAudioOut,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&output))) &&
               SUCCEEDED(output->SetDeviceId(WAVE_MAPPER))) narrator->SetOutput(output.Get(),TRUE);
        }
        if(!narrator || FAILED(narrator->Speak(snapshot.fullText.c_str(),SPF_ASYNC|SPF_IS_NOT_XML,nullptr))) {
            showAnswer(L"Windows couldn't read aloud. The transcript is on the right.");
            return;
        }
        reading=true;
        SetWindowText(replay,L"Stop reading");
        showAnswer(L"Reading the transcript aloud. To hear the original voice, ask me to play the recording.");
        return;
    }
    if(tool==L"listen" || tool.starts_with(L"play")) {
        if(!snapshot.frames) {showAnswer(L"No audio yet. Start monitoring first.");return;}
        History tail;
        size_t requested=tool==L"listen"?30:std::stoul(tool.substr(4));
        tail.total=std::min(snapshot.frames,requested*rate);
        for(size_t i=0;i<tail.total;++i) tail.data[i]=monitor.history.back(tail.total-1-i);
        play(tail);
        showAnswer(message+L"   /   Last "+std::to_wstring(tail.total/rate)+L" seconds.");
        return;
    }
    if(snapshot.flags.empty()) {showAnswer(L"No saved warnings. Try saying: Play the recording.");return;}
    auto& flag=tool==L"firstClip"?snapshot.flags.front():snapshot.flags.back();
    play(flag.audio);
    showAnswer(message+L"   /   "+advice[flag.issue]);
}

void paint(HWND window) {
    PAINTSTRUCT ps;
    HDC target=BeginPaint(window,&ps);
    HDC dc=CreateCompatibleDC(target);
    HBITMAP bitmap=CreateCompatibleBitmap(target,1010,636);
    auto oldBitmap=SelectObject(dc,bitmap);
    SetBkMode(dc,TRANSPARENT);
    auto fill=[&](int x,int y,int w,int h,COLORREF color) {
        RECT rect{x,y,x+w,y+h};
        SetDCBrushColor(dc,color);
        FillRect(dc,&rect,(HBRUSH)GetStockObject(DC_BRUSH));
    };
    auto label=[&](int x,int y,std::wstring text,COLORREF color,HFONT font) {
        SelectObject(dc,font);
        SetTextColor(dc,color);
        TextOut(dc,x,y,text.c_str(),int(text.size()));
    };
    fill(0,0,1010,636,RGB(12,18,29));
    label(26,16,L"SoundCheck",mint,title);
    label(298,52,hotkeyRegistered?L"Alt+S   Start / stop":L"Alt+S unavailable",muted,normal);
    fill(26,119,588,139,RGB(23,34,49));
    std::array<int,144> peaks{};
    size_t frames;
    unsigned channels, gaps;
    int issue, score, level;
    size_t count;
    {
        std::lock_guard guard(monitor.lock);
        frames=monitor.history.total;
        channels=monitor.channels;
        gaps=monitor.gaps;
        const auto& stats=monitor.diagnostics;
        issue=stats.active();
        level=stats.level;
        score=stats.score;
        count=stats.moments.size();
        for(size_t i=0; i<std::min(frames,peaks.size()*320); ++i) {
            auto f=monitor.history.back(i);
            auto& peak=peaks[143-i/320];
            peak=std::max({peak,std::abs(int(f.left)),std::abs(int(f.right))});
        }
    }
    for(int i=0;i<144;++i) {
        int height=int(61*std::sqrt(peaks[i]/32768.0));
        fill(33+i*4,188-height,2,1+2*height,peaks[i]?mint:muted);
    }
    auto statusText = message;
    if (running && frames >= 2*rate && *std::max_element(peaks.begin(),peaks.end()) < 8)
        statusText=L"No signal. Check mic mute or select another input.";
    else if (running && gaps) statusText += L"   /   Gaps: " + std::to_wstring(gaps);
    label(26,271,statusText,running?mint:RGB(241,244,249),normal);
    label(478,271,std::to_wstring(std::min<size_t>(30,frames/rate))+L" / 30 s saved",muted,normal);
    label(26,365,L"Boost makes playback louder",muted,normal);
    label(480,365,L"Replay only",muted,normal);
    auto points=score<0 ? std::wstring(L"--") : std::to_wstring(score);
    label(26,399,L"Signal score   "+points+L" / 100",mint,normal);
    label(250,399,frames<rate/10 ? L"Waiting" : level<-60 ? L"Very quiet" : level<-40 ? L"Quiet" : level<-10 ? L"Normal level" : L"Loud",muted,normal);
    label(424,399,L"Saved flags   "+std::to_wstring(count)+L" / 5",muted,normal);
    if (issue>=0) label(26,431,advice[issue],RGB(255,191,105),normal);
    else label(26,431,running ? L"Stop to replay flagged moments." :
               (count ? L"Select a flagged moment to replay it." : L"No flagged moments."),muted,normal);
    label(640,25,L"English transcript   /   Offline",mint,normal);
    label(640,385,L"[?]   Low confidence",muted,normal);
    label(640,420,L"Words around selected flag",mint,normal);
    BitBlt(target,0,0,1010,636,dc,0,0,SRCCOPY);
    SelectObject(dc,oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
    EndPaint(window,&ps);
}

LRESULT CALLBACK handler(HWND w,UINT event,WPARAM key,LPARAM info) {
    if(taskbarCreated && event==taskbarCreated) {attachTray(w);return 0;}
    switch(event) {
    case WM_CLOSE:
        if(trayAttached || attachTray(w)) ShowWindow(w,SW_HIDE);
        else ShowWindow(w,SW_MINIMIZE);
        return 0;
    case trayEvent:
        if(info==WM_LBUTTONUP || info==WM_LBUTTONDBLCLK) {
            ShowWindow(w,SW_RESTORE);
            SetForegroundWindow(w);
        } else if(info==WM_RBUTTONUP) {
            POINT pt{}; GetCursorPos(&pt);
            HMENU menu=CreatePopupMenu();
            AppendMenuW(menu,MF_STRING,1,L"Open SoundCheck");
            AppendMenuW(menu,MF_STRING|(launchAtSignIn()?MF_CHECKED:MF_UNCHECKED),3,L"Start at Windows sign-in");
            AppendMenuW(menu,MF_STRING,2,L"Quit SoundCheck");
            SetForegroundWindow(w);
            UINT command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,w,nullptr);
            DestroyMenu(menu);
            if(command==1) {ShowWindow(w,SW_RESTORE);SetForegroundWindow(w);}
            if(command==3 && !setLaunchAtSignIn(!launchAtSignIn()))
                MessageBoxW(w,L"Windows did not let SoundCheck change its startup setting.",L"SoundCheck",MB_OK|MB_ICONWARNING);
            if(command==2) DestroyWindow(w);
            else PostMessage(w,WM_NULL,0,0);
        }
        return 0;
    case WM_CREATE: {
        taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
        attachTray(w);
        auto control=[&](LPCWSTR type,LPCWSTR text,int x,int y,int width,int height,DWORD style) {
            HWND child=CreateWindow(type,text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
                                    x,y,width,height,w,nullptr,nullptr,nullptr);
            SendMessage(child,WM_SETFONT,WPARAM(normal),TRUE);
            return child;
        };
        autoBox=control(L"BUTTON",L"Auto monitor other apps",298,20,316,28,BS_AUTOCHECKBOX);
        autoEnabled=savedAutoMode();
        SendMessage(autoBox,BM_SETCHECK,autoEnabled?BST_CHECKED:BST_UNCHECKED,0);
        hotkeyRegistered=RegisterHotKey(w,monitorHotkey,MOD_ALT|MOD_NOREPEAT,'S')!=FALSE;
        picker=control(L"COMBOBOX",L"",26,74,588,300,CBS_DROPDOWNLIST|WS_VSCROLL);
        toggle=control(L"BUTTON",L"Start preparing",26,310,286,40,WS_DISABLED);
        replay=control(L"BUTTON",L"Replay buffer",326,310,288,40,WS_DISABLED);
        boost=control(L"BUTTON",L"Boost replay",327,358,145,29,BS_AUTOCHECKBOX);
        SendMessage(boost,BM_SETCHECK,BST_CHECKED,0);
        flags=control(L"COMBOBOX",L"",26,467,446,220,CBS_DROPDOWNLIST|WS_DISABLED|WS_VSCROLL);
        SendMessage(flags,CB_SETDROPPEDWIDTH,580,0);
        playFlag=control(L"BUTTON",L"Play flag",482,463,132,34,WS_DISABLED);
        heading=control(L"STATIC",L"Ready",640,60,350,42,SS_LEFT);
        transcript=control(L"EDIT",L"",640,105,350,266,ES_READONLY|ES_MULTILINE|WS_VSCROLL);
        SendMessage(transcript,EM_SETLIMITTEXT,0,0);
        showTimes=control(L"BUTTON",L"Word times",838,380,152,28,BS_AUTOCHECKBOX);
        excerpt=control(L"EDIT",L"",640,448,350,66,ES_READONLY|ES_MULTILINE|WS_VSCROLL);
        question=control(L"EDIT",L"",26,531,635,32,WS_BORDER|ES_AUTOHSCROLL);
        SendMessage(question,EM_SETLIMITTEXT,200,0);
        askButton=control(L"BUTTON",L"Ask",671,529,100,36,0);
        voiceButton=control(L"BUTTON",L"Ask by voice",781,529,209,36,0);
        answer=control(L"STATIC",L"Ask me: Was the recording good?   |   What is my mic volume?   |   Should I repeat anything?",
                       26,574,964,50,SS_LEFT|SS_NOPREFIX);
        SetTimer(w,1,40,nullptr);
        SetTimer(w,2,1500,nullptr);
        SetTimer(w,autoPoll,750,nullptr);
        PostMessage(w,WM_TIMER,2,0);
        return 0;
    }
    case WM_HOTKEY:
        if(key==monitorHotkey) {
            if(preparing) {
                cancelPrepare=true; autoBlocked=autoEnabled;
                ShowWindow(alertWindow,SW_HIDE);
                showAnswer(L"Start cancelled. Your microphone is off.");
            } else if(IsWindowEnabled(toggle)) SendMessage(toggle,BM_CLICK,0,0);
        }
        return 0;
    case WM_COMMAND:
        if((HWND)info==autoBox && HIWORD(key)==BN_CLICKED) {
            autoEnabled=SendMessage(autoBox,BM_GETCHECK,0,0)==BST_CHECKED;
            missingPolls=0;
            autoBlocked=false;
            if(!autoEnabled && autoTake) {
                if(preparing) cancelPrepare=true;
                else if(running) stop(L"Auto monitoring off");
            }
            if(autoEnabled) showAnswer(L"Auto mode on. SoundCheck monitors audio when another app uses the mic. Alt+S stops.");
            else showAnswer(L"Auto mode off. Use Alt+S or Start monitoring.");
            if(!rememberAutoMode()) showAnswer(L"Auto mode changed for this session. Windows could not save the setting.");
            return 0;
        }
        if(preparing) return 0;
        if ((HWND)info==voiceButton && HIWORD(key)==BN_CLICKED) {voice(); return 0;}
        if ((HWND)info==askButton && HIWORD(key)==BN_CLICKED && !busy && !listenUntil) {
            wchar_t prompt[201]{};
            GetWindowText(question,prompt,201);
            if (!*prompt) {showAnswer(L"Type a question or click Ask by voice.");return 0;}
            collectEvidence();
            ask(prompt);
            return 0;
        }
        if ((HWND)info==toggle && HIWORD(key)==BN_CLICKED) {
            if (running) {
                autoBlocked=autoEnabled;
                stop(L"Stopped");
            }
            else if (speech.done && selected()>=0) {
                if (busy || listenUntil) {showAnswer(L"Finish the current question first.");return 0;}
                if(!warmed) {
                    cancelReplay();
                    preparing=true;
                    cancelPrepare=false;
                    prepStart=GetTickCount64();
                    phase=1;
                    prepError.clear();
                    for(auto button:{toggle,picker,askButton,voiceButton}) EnableWindow(button,FALSE);
                    SetWindowText(toggle,L"Preparing...");
                    showAnswer(L"Wait for Start speaking now. Your microphone is off while I prepare.");
                    warmup=std::jthread([]{
                        try {
                            speech.engine.prepare();
                            phase=2;
                            agent.load();
                            if(agent.init("",agent.schema.c_str(),nullptr)<0) throw L"Could not prepare commands.";
                        } catch(const wchar_t* error) {prepError=error;}
                        catch(...) {prepError=L"Preparation failed. Try again.";}
                        phase=3;
                    });
                    return 0;
                }
                snapshot={};
                awaitingAudio=true;
                showAnswer(L"Opening microphone. Please wait...");
                SetWindowText(question,L"");
                cancelReplay();
                wave.clear();
                SendMessage(flags,CB_RESETCONTENT,0,0);
                EnableWindow(flags,FALSE);
                EnableWindow(playFlag,FALSE);
                EnableWindow(replay,FALSE);
                EnableWindow(picker,FALSE);
                SetWindowText(toggle,L"Stop monitoring");
                message=L"Opening microphone...";
                running=true;
                reviewing=false;
                monitor.start(sources[selected()].id);
                speech.start(monitor);
                updateTranscript(true);
            }
        } else if ((HWND)info==replay && !running) play(monitor.history);
        else if ((HWND)info==flags && !running && HIWORD(key)==CBN_SELCHANGE) reviewSelection();
        else if ((HWND)info==showTimes && HIWORD(key)==BN_CLICKED) updateTranscript(true);
        else if ((HWND)info==playFlag && !running && HIWORD(key)==BN_CLICKED) {
            auto index=SendMessage(flags,CB_GETCURSEL,0,0);
            if (index>=0 && size_t(index)<monitor.diagnostics.moments.size()) {
                cancelReplay();
                play(monitor.diagnostics.moments[index].audio);
            }
        }
        return 0;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)key,RGB(228,239,245));
        SetBkColor((HDC)key,RGB(23,34,49));
        SetDCBrushColor((HDC)key,RGB(23,34,49));
        return LRESULT(GetStockObject(DC_BRUSH));
    case WM_TIMER:
        if(preparing) {
            int step=phase.load();
            message=std::wstring(step==1?L"Preparing transcription":L"Preparing commands")+L"   /   "+std::to_wstring((GetTickCount64()-prepStart)/1000)+L" s";
            if(step!=3 && (!IsWindowVisible(w) || IsIconic(w) || autoTake) && !cancelPrepare) {
                compact=true; bars=0;
                headline=L"SoundCheck  /  Preparing";
                instruction=step==1?L"Getting transcription ready.":L"Getting voice commands ready.";
                preview=L"Microphone monitoring will start when ready.";
                if(!IsWindowVisible(alertWindow)) panel(w);
                else InvalidateRect(alertWindow,nullptr,FALSE);
            }
            if(step==3) {
                ShowWindow(alertWindow,SW_HIDE);
                warmup.join();
                preparing=false;
                for(auto button:{toggle,picker,askButton,voiceButton}) EnableWindow(button,TRUE);
                warmed=prepError.empty();
                SetWindowText(toggle,warmed?L"Start monitoring":L"Start preparing");
                bool start=warmed && !cancelPrepare && selected()>=0;
                if(start && autoTake) {
                    try {start=autoEnabled && externalCapture(autoEndpoint);}
                    catch(HRESULT) {start=false;}
                }
                if(start) SendMessage(toggle,BM_CLICK,0,0);
                else {
                    autoTake=false;
                    message=L"Not started";
                    showAnswer(!warmed?prepError:cancelPrepare?L"Start cancelled.":autoEnabled?L"Waiting for another app to use your microphone.":L"Ready. Click Start monitoring.");
                    EnableWindow(toggle,!sources.empty());
                }
            }
        }
        agentTick();
        if(reading && narrator->WaitUntilDone(0)==S_OK) {
            cancelReplay();
            showAnswer(L"Finished reading the transcript.");
        }
        updateTranscript();
        if (!preparing && !running && speech.done && !sources.empty() && !IsWindowEnabled(toggle))
            EnableWindow(toggle,TRUE);
        if (replayEnd && GetTickCount64() >= replayEnd) {
            replayEnd=0;
            SetWindowText(replay,L"Replay buffer");
            EnableWindow(boost,TRUE);
            message=L"Replay finished   /   "+replayLevel;
        }
        if(key==autoPoll && autoEnabled && !preparing) {
            try {
                int active=-1;
                // Prefer the endpoint already used by the current automatic session.
                if(autoTake && running) {
                    if(externalCapture(autoEndpoint)) {missingPolls=0;}
                    else if(++missingPolls>=3) {
                        stop(L"Other app stopped using mic");
                        missingPolls=0;
                        message=L"Auto mode waiting";
                    }
                } else if(!running && !busy && !listenUntil && speech.done && !reading && !replayEnd) {
                    int preferred=selected();
                    if(preferred>=0 && externalCapture(sources[preferred].id)) active=preferred;
                    if(active<0) for(int i=0;i<int(sources.size());++i)
                        if(i!=preferred && externalCapture(sources[i].id)) {active=i;break;}
                    if(active<0) {autoBlocked=false;message=L"Auto mode waiting for microphone";}
                    else if(!autoBlocked && IsWindowEnabled(toggle)) {
                        autoEndpoint=sources[active].id;
                        SendMessage(picker,CB_SETCURSEL,active,0);
                        autoTake=true;
                        missingPolls=0;
                        SendMessage(toggle,BM_CLICK,0,0);
                    }
                }
            } catch(HRESULT) {
                if(!running) message=L"Auto detection unavailable. Use Alt+S.";
                // On an unknown state, never start a new capture.
                else if(autoTake && ++missingPolls>=3) {autoBlocked=true; stop(L"Auto detection lost");}
            }
        }
        if (key==2) {
            try { refresh(); }
            catch(HRESULT) { stop(L"Audio service unavailable. Retrying..."); }
        }
        if (running) {
            HRESULT status;
            {
                std::lock_guard guard(monitor.lock);
                status=monitor.status;
            }
            if (status==S_OK && awaitingAudio) {
                awaitingAudio=false;
                showAnswer(L"Start speaking now. I'm listening for changes in your voice.");
                SetWindowText(heading,L"Ready to listen");
            }
            if (status==S_OK) liveAlert(w);
            if (status==S_OK) message=autoTake?L"Live   /   Other app using microphone":L"Live   /   Floating monitor active";
            if (FAILED(status)) {
                autoBlocked=autoEnabled;
                if (status==E_ACCESSDENIED) stop(L"Allow microphone access in Windows Settings.");
                else if (status==AUDCLNT_E_DEVICE_IN_USE) stop(L"Microphone busy. Close exclusive audio apps.");
                else if (status==AUDCLNT_E_DEVICE_INVALIDATED) stop(L"Microphone disconnected.");
                else stop(L"Input unavailable. Check device and retry.");
            }
        }
        if(!IsIconic(w)) InvalidateRect(w,nullptr,FALSE);
        return 0;
    case WM_PAINT: paint(w); return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE,&tray);
        if(hotkeyRegistered) UnregisterHotKey(w,monitorHotkey);
        if(warmup.joinable()) warmup.join();
        DestroyWindow(alertWindow);
        cancelReplay();
        narrator.Reset();
        commandMic.stop();
        if (reasoning.joinable()) reasoning.join();
        monitor.stop();
        speech.thread.request_stop();
        if (speech.thread.joinable()) speech.thread.join();
        PlaySound(nullptr,nullptr,0);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(w,event,key,info);
}
}

int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR args,int show) try {
    Apartment apartment;
    if (std::wstring_view(args)==L"--self-test") {
        inputs();
        return 0;
    }
    bool background=std::wstring_view(args)==L"--background";
    HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\SoundCheckBackground");
    DWORD instanceError=GetLastError();
    struct Instance {HANDLE h; ~Instance(){if(h) CloseHandle(h);}} instance{lock};
    if(lock && instanceError==ERROR_ALREADY_EXISTS) {
        if(!background) if(HWND window=FindWindowW(mainClass,nullptr)) {
            ShowWindow(window,SW_RESTORE);
            SetForegroundWindow(window);
        }
        return 0;
    }
    normal=CreateFontW(-17,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,5,0,L"Segoe UI");
    title=CreateFontW(-34,0,0,0,700,0,0,0,DEFAULT_CHARSET,0,0,5,0,L"Segoe UI");
    WNDCLASS wc{};
    wc.hInstance=app;
    wc.lpfnWndProc=handler;
    wc.lpszClassName=mainClass;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(app,MAKEINTRESOURCEW(101));
    if (!RegisterClass(&wc)) return 1;
    wc.lpfnWndProc=alertProc;
    wc.lpszClassName=L"SoundCheckWarning";
    if(!RegisterClass(&wc)) return 1;
    alertWindow=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST,wc.lpszClassName,L"SoundCheck warning",
        WS_POPUP,0,0,400,76,nullptr,nullptr,app,nullptr);
    wc.lpszClassName=mainClass;
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT size{0,0,1010,636};
    AdjustWindowRect(&size,style,FALSE);
    HWND window=CreateWindow(wc.lpszClassName,L"SoundCheck",style,CW_USEDEFAULT,CW_USEDEFAULT,
                             size.right-size.left,size.bottom-size.top,nullptr,nullptr,app,nullptr);
    if (!window) return 1;
    if(!background || !trayAttached) ShowWindow(window,show);
    MSG msg;
    while (GetMessage(&msg,nullptr,0,0)>0) {
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN && GetFocus()==question) {
            SendMessage(askButton,BM_CLICK,0,0);
            continue;
        }
        if (!IsDialogMessage(window,&msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    DeleteObject(normal);
    DeleteObject(title);
    return 0;
} catch (HRESULT) { return 1; }
