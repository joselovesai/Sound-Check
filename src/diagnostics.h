#pragma once
#include <deque>

// Analyze unamplified 100 ms windows. All offsets are capture frames.
enum Issue { Lost, Gap, Clip, Hum, Noise, Quiet, Jump, Balance, IssueCount };
constexpr const wchar_t* advice[] = {
    L"The mic went silent. Check mute and the connection.",
    L"Sound may have cut out. Check the mic cable.",
    L"A loud sound may have distorted the audio. Lower mic volume.",
    L"Possible electrical hum. Check cables and power.",
    L"Steady noise. Move away from the noise source.",
    L"Very quiet. Move closer and repeat this line.",
    L"Sudden level change. Keep mic distance steady.",
    L"One side is louder. Check your headphones."
};
struct Moment {
    size_t at;
    Issue issue;
    History audio;
    Moment(size_t frame, Issue kind) : at(frame), issue(kind) {
        audio.data.resize(4*rate);
    }
};

struct Diagnostics {
    static constexpr size_t block = rate/10;
    size_t processed = 0;
    std::array<size_t,IssueCount> until{};
    std::deque<Moment> moments;
    std::array<size_t,IssueCount> last{};
    std::array<size_t,IssueCount> first{},counts{};
    size_t peakAt=0;
    size_t warnings=0;
    int sessionPeak=0;
    int level = -96;
    int score = -1;
    int humCount=0, noiseCount=0, quietCount=0, silence=0, imbalance=0;
    int previous=-96;
    double baseline=-96;
    int samplesSeen=0, loudRun=0;
    size_t referenceAt=0;
    bool hadSignal=false;

    void flag(Issue issue, size_t frame, const History& history, size_t onset=0) {
        bool fresh = !until[issue] || frame >= until[issue];
        until[issue] = frame + 2*rate;
        if (!fresh) return;
        if(onset) frame=onset;
        if(!counts[issue]++) first[issue]=frame;
        ++warnings;
        last[issue]=frame;
        if (moments.size()==5) moments.pop_front();
        auto& event=moments.emplace_back(frame, issue);
        size_t first = frame > 2*rate ? frame-2*rate : 0;
        for (size_t i=first; i<std::max(frame,processed); ++i)
            event.audio.data[event.audio.total++]=history.data[i%history.data.size()];
    }
    int active() const {
        for (int i:{Lost,Gap,Clip,Quiet,Hum,Noise,Jump,Balance})
            if (until[i]>processed) return i;
        return -1;
    }
    void analyze(const History& history, unsigned channels, bool gap) {
        if (gap) flag(Gap,history.total,history);
        while (processed+block <= history.total) {
            double left=0,right=0;
            int clipped=0,peak=0;
            for (size_t i=0;i<block;++i) {
                Frame f=history.data[(processed+i)%history.data.size()];
                left+=double(f.left)*f.left;
                right+=double(f.right)*f.right;
                int amplitude=std::max(std::abs(int(f.left)),std::abs(int(f.right)));
                peak=std::max(peak,amplitude);
                if (amplitude>=32600) ++clipped;
                for (auto& event:moments) {
                    if (processed+i>=event.at && processed+i<event.at+2*rate)
                        event.audio.data[event.audio.total++]=f;
                }
            }
            // Goertzel energy at mains frequencies and their second harmonics.
            constexpr double coeff[]={1.999614481,1.99944486,1.998458073,1.99777975};
            double a[4]{},b[4]{};
            int crossings=0, last=0;
            for (size_t i=0;i<block;++i) {
                auto f=history.data[(processed+i)%history.data.size()];
                int x=left>=right ? f.left:f.right;
                crossings+=(x<0)!=(last<0);
                last=x;
                for(int k=0;k<4;++k) {
                    double next=x+coeff[k]*a[k]-b[k];
                    b[k]=a[k];
                    a[k]=next;
                }
            }
            if(peak>sessionPeak) peakAt=processed+1;
            sessionPeak=std::max(sessionPeak,peak);
            processed+=block;
            double energy=std::max(left,right);
            level=int(std::round(10*std::log10(std::max(1.0,energy/block)/1073741824.0)));
            double tone=0;
            for(int k=0;k<4;++k)
                tone=std::max(tone,2*(a[k]*a[k]+b[k]*b[k]-coeff[k]*a[k]*b[k]));
            bool hum=level>-55 && tone>0.55*block*energy;
            bool voiced=level>-59 && crossings>=14 && crossings<330 && !hum;
            if (clipped>=4) flag(Clip,processed,history);
            if (peak<8) {
                ++silence;
                if (silence==1 && previous>-40) flag(Gap,processed,history);
                if (silence>=20) flag(Lost,processed,history);
            } else silence=0;
            hadSignal |= level>-59;
            humCount=hum ? humCount+1:0;
            noiseCount=level>-43 && crossings>410 ? noiseCount+1:0;
            // Compare speech-like sound with recent normal speech. Freeze the
            // reference during a drop and ignore digital silence and steady hum.
            bool recent=samplesSeen>=6 && processed-referenceAt<12*rate;
            bool soft=!hum && level>=-65 && crossings>=12 && crossings<690 &&
                ((recent && level<=baseline-14 && level<=-36) || (level<=-50 && peak<256));
            quietCount=soft ? std::min(4,quietCount+1):0;
            if(!soft && voiced && level>-48 && level<-12) {
                if(processed-referenceAt>=12*rate) samplesSeen=0;
                baseline=samplesSeen ? baseline*.90+level*.10 : level;
                samplesSeen=std::min(6,samplesSeen+1);
                referenceAt=processed;
            }
            // Two consecutive near-overload blocks, or one clipped block.
            loudRun=level>=-8 && peak>=28500 ? std::min(2,loudRun+1):0;
            if(loudRun==2) flag(Clip,processed,history,processed-2*block+1);
            imbalance=channels==2 && level>-43 && std::min(left,right)*100<energy ? imbalance+1:0;
            if (humCount>=8) flag(Hum,processed,history);
            if (noiseCount>=15) flag(Noise,processed,history);
            if (quietCount>=4) flag(Quiet,processed,history,processed-4*block+1);
            if (imbalance>=15) flag(Balance,processed,history);
            if (previous>-56 && level>-56 && std::abs(level-previous)>=20)
                flag(Jump,processed,history);
            previous=level;
            constexpr int penalty[]={100,45,40,20,25,25,10,10};
            int points=100;
            for(int i=0;i<IssueCount;++i)
                if (until[i]>processed) points-=penalty[i];
            score=hadSignal || active()>=0 ? std::max(0,points):-1;
        }
    }
};
