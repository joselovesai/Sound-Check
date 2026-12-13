#include "audio.h"
#include <mmsystem.h>

namespace {
Monitor monitor;
std::vector<Input> sources;
HWND picker, toggle, replay;
HFONT normal, title;
std::wstring message = L"Ready";
std::vector<BYTE> wave;
bool running = false;
ULONGLONG replayEnd = 0;
void cancelReplay() {
    PlaySound(nullptr,nullptr,0);
    replayEnd = 0;
    SetWindowText(replay,L"Replay buffer");
}
constexpr COLORREF mint = RGB(102,241,198);
constexpr COLORREF muted = RGB(166,183,203);

void stop(const std::wstring& reason) {
    monitor.stop();
    running = false;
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
    if (running && match<0) stop(L"Input disconnected. Select a microphone.");
    sources = std::move(next);
    SendMessage(picker,CB_SETCURSEL,match<0 ? 0 : match,0);
    EnableWindow(toggle,!sources.empty());
    if (sources.empty()) message=L"No microphone connected";
    else if (id.empty()) message=L"Ready";
}

void play() {
    if (replayEnd) {
        cancelReplay();
        message=L"Replay stopped";
        return;
    }
    auto samples = monitor.history.mono();
    int peak = 0;
    for (int sample : samples) peak = std::max(peak, std::abs(sample));
    if (peak < 8) {
        message=L"Silent input. Check mic mute or choose another mic.";
        return;
    }
    // Gain applies only to playback. Preserve levels for diagnostics.
    double gain = std::clamp(12000.0/peak, 1.0, 8.0);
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
        message=L"Playing on Windows default output";
    }
}

void paint(HWND window) {
    PAINTSTRUCT ps;
    HDC target=BeginPaint(window,&ps);
    HDC dc=CreateCompatibleDC(target);
    HBITMAP bitmap=CreateCompatibleBitmap(target,640,410);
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
    fill(0,0,640,410,RGB(12,18,29));
    label(26,16,L"SoundCheck",mint,title);
    label(410,29,L"MICROPHONE MONITOR",muted,normal);
    fill(26,119,588,139,RGB(23,34,49));
    std::array<int,144> peaks{};
    size_t frames;
    unsigned channels, gaps;
    {
        std::lock_guard guard(monitor.lock);
        frames=monitor.history.total;
        channels=monitor.channels;
        gaps=monitor.gaps;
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
    label(478,271,std::to_wstring(std::min<size_t>(30,frames/rate))+L" / 30 s in RAM",muted,normal);
    label(26,365,channels==2 ? L"Stereo input   /   16 kHz mono replay" :
          L"16 kHz mono replay",muted,normal);
    label(426,365,L"Restart clears audio",muted,normal);
    BitBlt(target,0,0,640,410,dc,0,0,SRCCOPY);
    SelectObject(dc,oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
    EndPaint(window,&ps);
}

LRESULT CALLBACK handler(HWND w,UINT event,WPARAM key,LPARAM info) {
    switch(event) {
    case WM_CREATE: {
        auto control=[&](LPCWSTR type,LPCWSTR text,int x,int y,int width,int height,DWORD style) {
            HWND child=CreateWindow(type,text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
                                    x,y,width,height,w,nullptr,nullptr,nullptr);
            SendMessage(child,WM_SETFONT,WPARAM(normal),TRUE);
            return child;
        };
        picker=control(L"COMBOBOX",L"",26,74,588,300,CBS_DROPDOWNLIST|WS_VSCROLL);
        toggle=control(L"BUTTON",L"Start monitoring",26,310,286,40,WS_DISABLED);
        replay=control(L"BUTTON",L"Replay buffer",326,310,288,40,WS_DISABLED);
        SetTimer(w,1,40,nullptr);
        SetTimer(w,2,1500,nullptr);
        PostMessage(w,WM_TIMER,2,0);
        return 0;
    }
    case WM_COMMAND:
        if ((HWND)info==toggle && HIWORD(key)==BN_CLICKED) {
            if (running) stop(L"Stopped");
            else if (selected()>=0) {
                cancelReplay();
                wave.clear();
                EnableWindow(replay,FALSE);
                EnableWindow(picker,FALSE);
                SetWindowText(toggle,L"Stop monitoring");
                message=L"Opening microphone...";
                running=true;
                monitor.start(sources[selected()].id);
            }
        } else if ((HWND)info==replay && !running) play();
        return 0;
    case WM_TIMER:
        if (replayEnd && GetTickCount64() >= replayEnd) {
            replayEnd=0;
            SetWindowText(replay,L"Replay buffer");
            message=L"Replay finished";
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
            if (status==S_OK) message=L"Live   /   Monitoring microphone";
            if (FAILED(status)) {
                if (status==E_ACCESSDENIED) stop(L"Allow microphone access in Windows Settings.");
                else if (status==AUDCLNT_E_DEVICE_IN_USE) stop(L"Microphone busy. Close exclusive audio apps.");
                else if (status==AUDCLNT_E_DEVICE_INVALIDATED) stop(L"Microphone disconnected.");
                else stop(L"Input unavailable. Check device and retry.");
            }
        }
        InvalidateRect(w,nullptr,FALSE);
        return 0;
    case WM_PAINT: paint(w); return 0;
    case WM_DESTROY:
        monitor.stop();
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
    normal=CreateFontW(-17,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,5,0,L"Segoe UI");
    title=CreateFontW(-34,0,0,0,700,0,0,0,DEFAULT_CHARSET,0,0,5,0,L"Segoe UI");
    WNDCLASS wc{};
    wc.hInstance=app;
    wc.lpfnWndProc=handler;
    wc.lpszClassName=L"SoundCheckMonitor";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    if (!RegisterClass(&wc)) return 1;
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT size{0,0,640,410};
    AdjustWindowRect(&size,style,FALSE);
    HWND window=CreateWindow(wc.lpszClassName,L"SoundCheck",style,CW_USEDEFAULT,CW_USEDEFAULT,
                             size.right-size.left,size.bottom-size.top,nullptr,nullptr,app,nullptr);
    if (!window) return 1;
    ShowWindow(window,show);
    MSG msg;
    while (GetMessage(&msg,nullptr,0,0)>0) {
        if (!IsDialogMessage(window,&msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    DeleteObject(normal);
    DeleteObject(title);
    return 0;
} catch (HRESULT) { return 1; }
