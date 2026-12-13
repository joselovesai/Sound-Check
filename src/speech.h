#pragma once
#include "audio.h"
#include <filesystem>
#include <fstream>
#include <atomic>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

struct Word {
    std::wstring text;
    double begin, end, probability;
};

struct Whistle {
    using Load = int (*)(const unsigned char*,unsigned long long);
    using Feed = int (*)(const float*,int,const char*,const char*,char*,int);
    using Finish = int (*)(char*,int);
    HMODULE library=nullptr;
    Feed feed=nullptr;
    Finish finish=nullptr;
    std::vector<char> output = std::vector<char>(262144);
    bool streaming=false;
    // The runtime owns worker threads and stays loaded for the process lifetime.
    void load() {
        if (feed && finish) return;
        wchar_t path[32768];
        GetModuleFileNameW(nullptr,path,32768);
        auto folder=std::filesystem::path(path).parent_path();
        if (!library) library=LoadLibraryExW((folder/L"libcactus.dll").c_str(),nullptr,
                              LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) throw L"Cannot load libcactus.dll. Extract the entire ZIP.";
        auto loadModel=reinterpret_cast<Load>(GetProcAddress(library,"cactus_load"));
        auto process=reinterpret_cast<Feed>(GetProcAddress(library,"cactus_stream_transcribe_process"));
        auto stop=reinterpret_cast<Finish>(GetProcAddress(library,"cactus_stream_transcribe_stop"));
        if (!loadModel || !process || !stop) throw L"Incompatible Cactus runtime.";
        std::ifstream file(folder/L"whistle.cact",std::ios::binary);
        std::vector<unsigned char> bytes(16919407);
        if (!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) ||
            loadModel(bytes.data(),bytes.size())<0) throw L"Cannot load whistle.cact. Extract the entire ZIP.";
        feed=process;
        finish=stop;
    }
    void prepare() {
        load();
        std::vector<float> silence(rate,0.f);
        int result=feed(silence.data(),int(silence.size()),"en",nullptr,output.data(),int(output.size()));
        int ended=finish(output.data(),int(output.size()));
        if(result<0 || ended<0) throw L"Could not prepare speech recognition. Try again.";
    }
    void close() {
        if (streaming) {
            finish(output.data(),int(output.size()));
            streaming=false;
        }
    }
};

struct Transcriber {
    Whistle engine;
    std::mutex lock;
    std::vector<Word> words;
    std::wstring draft, status;
    unsigned revision=0;
    std::atomic_bool closing=false, done=true;
    std::jthread thread;

    void accept(int result) {
        if (result<0) throw L"Speech recognition failed. Restart monitoring.";
        auto json=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(engine.output.data()));
        std::vector<Word> batch;
        for (auto value:json.GetNamedArray(L"words")) {
            auto item=value.GetObject();
            batch.push_back({item.GetNamedString(L"word").c_str(),item.GetNamedNumber(L"start"),
                             item.GetNamedNumber(L"end"),item.GetNamedNumber(L"probability")});
        }
        std::lock_guard guard(lock);
        words.insert(words.end(),batch.begin(),batch.end());
        draft=json.GetNamedString(L"pending",L"").c_str();
        status=L"Listening";
        ++revision;
    }

    void run(Monitor& monitor,std::stop_token cancel) {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct Cleanup {
            ~Cleanup() {
                winrt::clear_factory_cache();
                winrt::uninit_apartment();
            }
        } cleanup;
        engine.load();
        size_t cursor=0;
        History chunk;
        chunk.data.resize(rate);
        std::vector<float> pcm;
        pcm.reserve(rate);
        while (!cancel.stop_requested()) {
            // Copy only the next half second. No inference runs under the capture lock.
            bool last=closing.load();
            {
                std::lock_guard guard(monitor.lock);
                size_t available=monitor.history.total-cursor;
                if (available>monitor.history.data.size())
                    throw L"Transcript stopped because processing fell behind.";
                chunk.total=last ? std::min<size_t>(rate,available) : (available>=rate/2 ? rate/2:0);
                for (size_t i=0;i<chunk.total;++i)
                    chunk.data[i]=monitor.history.data[(cursor+i)%monitor.history.data.size()];
            }
            if (!chunk.total) {
                if (last) break;
                std::this_thread::sleep_for(40ms);
                continue;
            }
            cursor+=chunk.total;
            pcm.clear();
            for (short x:chunk.mono()) pcm.push_back(x/32768.f);
            engine.streaming=true;
            accept(engine.feed(pcm.data(),int(pcm.size()),"en",nullptr,engine.output.data(),int(engine.output.size())));
        }
        if (engine.streaming) {
            engine.streaming=false;
            accept(engine.finish(engine.output.data(),int(engine.output.size())));
        }
    }
    void start(Monitor& monitor) {
        if (thread.joinable()) thread.join();
        closing=false;
        done=false;
        words.clear();
        draft.clear();
        status=engine.feed ? L"Opening microphone..." : L"Preparing...";
        ++revision;
        thread=std::jthread([this,&monitor](std::stop_token cancel) {
            std::wstring error;
            try { run(monitor,cancel); }
            catch (const wchar_t* reason) { error=reason; }
            catch (...) { error=L"Whistle could not finish this transcript."; }
            engine.close();
            std::lock_guard guard(lock);
            draft.clear();
            status=error.empty() ? (words.empty()?L"No speech recognized":L"Complete") : error;
            ++revision;
            done=true;
        });
    }
};
