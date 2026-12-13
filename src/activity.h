#pragma once
#include "audio.h"
#include <audiopolicy.h>
#include <tlhelp32.h>
#pragma comment(lib,"advapi32.lib")

// Inspect session metadata only. This does not open the microphone.
inline bool sessionCapture(const std::wstring& endpoint) {
    auto devices=enumerator();
    ComPtr<IMMDevice> device;
    check(devices->GetDevice(endpoint.c_str(),&device));
    ComPtr<IAudioSessionManager2> manager;
    check(device->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,&manager));
    ComPtr<IAudioSessionEnumerator> sessions;
    check(manager->GetSessionEnumerator(&sessions));
    int count=0;
    check(sessions->GetCount(&count));
    for(int i=0;i<count;++i) {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> detail;
        AudioSessionState state;
        DWORD pid=0;
        if(SUCCEEDED(sessions->GetSession(i,&session)) &&
           SUCCEEDED(session->GetState(&state)) && state==AudioSessionStateActive &&
           SUCCEEDED(session.As(&detail)) && detail->GetProcessId(&pid)==S_OK &&
           pid && pid!=GetCurrentProcessId() && detail->IsSystemSoundsSession()!=S_OK) return true;
    }
    return false;
}

// Best-effort fallback for Windows versions that restrict capture session enumeration.
// The activity store is device-independent and may not exist on all versions.
inline bool activeTimes(ULONGLONG start,ULONGLONG stop) {return start!=0 && stop==0;}
inline bool runningDesktopApp(std::wstring key) {
    auto name=key.substr(key.find_last_of(L"#\\")+1);
    if(_wcsicmp(name.c_str(),L"SoundCheck.exe")==0) return false;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W process{sizeof(process)};
    bool found=false;
    if(Process32FirstW(snapshot,&process)) do {
        if(process.th32ProcessID!=GetCurrentProcessId() && _wcsicmp(name.c_str(),process.szExeFile)==0) {found=true;break;}
    } while(Process32NextW(snapshot,&process));
    CloseHandle(snapshot);
    return found;
}
inline bool activityStore() {
    constexpr auto root=L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone";
    HKEY h;
    LONG result=RegOpenKeyExW(HKEY_CURRENT_USER,root,0,KEY_READ,&h);
    if(result!=ERROR_SUCCESS) throw HRESULT_FROM_WIN32(result);
    struct Key {HKEY h; ~Key(){RegCloseKey(h);}} guard{h};
    // Only consider live desktop apps. Packaged app identifiers cannot be mapped
    // reliably to a live process using this fallback.
    HKEY desktop;
    result=RegOpenKeyExW(h,L"NonPackaged",0,KEY_READ,&desktop);
    if(result==ERROR_FILE_NOT_FOUND) return false;
    if(result!=ERROR_SUCCESS) throw HRESULT_FROM_WIN32(result);
    Key desktopGuard{desktop};
    for(DWORD i=0;;++i) {
        wchar_t name[32768]; DWORD len=32768;
        result=RegEnumKeyExW(desktop,i,name,&len,nullptr,nullptr,nullptr,nullptr);
        if(result==ERROR_NO_MORE_ITEMS) break;
        if(result!=ERROR_SUCCESS) throw HRESULT_FROM_WIN32(result);
        ULONGLONG start=0,stop=0; DWORD size=sizeof(start);
        if(RegGetValueW(desktop,name,L"LastUsedTimeStart",RRF_RT_REG_QWORD,nullptr,&start,&size)!=ERROR_SUCCESS) continue;
        size=sizeof(stop);
        if(RegGetValueW(desktop,name,L"LastUsedTimeStop",RRF_RT_REG_QWORD,nullptr,&stop,&size)==ERROR_SUCCESS &&
           activeTimes(start,stop) && runningDesktopApp(name)) return true;
    }
    return false;
}
inline bool externalCapture(const std::wstring& endpoint) {
    try { if(sessionCapture(endpoint)) return true; }
    catch(HRESULT) { return activityStore(); }
    // A successful session query can still omit individually inaccessible sessions.
    try {return activityStore();} catch(HRESULT) {return false;}
}
