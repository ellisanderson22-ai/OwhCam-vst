#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// OWH CAM DSP core. ZERO-LATENCY design:
//  - minimum-phase biquads / state-variable filters only (no linear phase)
//  - no lookahead anywhere; limiter is feedforward fast-attack, 0 samples delay
//  - no oversampling (Horns tanh is voiced to stay clean at 1x; optional OS is v2)
//  - all gesture ramps are gain/filter smoothing, never delay lines in the dry path
// Time-based sections (tape/stutter/freeze/bloom) read a capture ring buffer;
// the dry signal is never delayed, so reported host latency = 0 samples.

namespace owh {

struct Biquad { // RBJ, direct form I, double state for low cutoffs
    double b0=1,b1=0,b2=0,a1=0,a2=0, x1=0,x2=0,y1=0,y2=0;
    void set (double B0,double B1,double B2,double A0,double A1,double A2) {
        b0=B0/A0; b1=B1/A0; b2=B2/A0; a1=A1/A0; a2=A2/A0; }
    void lowpass (double sr,double f,double q){ f=std::clamp(f,20.0,sr*0.45);
        double w=2*M_PI*f/sr, al=std::sin(w)/(2*q), c=std::cos(w);
        set((1-c)/2,1-c,(1-c)/2,1+al,-2*c,1-al); }
    void highpass(double sr,double f,double q){ f=std::clamp(f,20.0,sr*0.45);
        double w=2*M_PI*f/sr, al=std::sin(w)/(2*q), c=std::cos(w);
        set((1+c)/2,-(1+c),(1+c)/2,1+al,-2*c,1-al); }
    float process (float in){ double y=b0*in+b1*x1+b2*x2-a1*y1-a2*y2;
        x2=x1;x1=in;y2=y1;y1=y; return (float)y; }
    void reset(){ x1=x2=y1=y2=0; }
};

struct Smoother { // one-pole, time-constant in ms; click-free without delay
    float v=0, coeff=0;
    void prepare (double sr,double ms){ coeff=(float)std::exp(-1.0/(sr*ms*0.001)); }
    float next (float target){ v=target+(v-target)*coeff; return v; }
};

struct RingBuffer { // stereo capture, always writing (cheap), read by time sections
    std::vector<float> buf; int size=0, write=0;
    void prepare (double sr,double seconds){ size=(int)(sr*seconds); buf.assign((size_t)size*2,0.0f); write=0; }
    void push (float l,float r){ buf[(size_t)write*2]=l; buf[(size_t)write*2+1]=r; write=(write+1)%size; }
    float read (int ch,double samplesAgo) const { // linear interp
        double pos=(double)write-samplesAgo; while(pos<0)pos+=size;
        int i=(int)pos; float frac=(float)(pos-i); int j=(i+1)%size;
        return buf[(size_t)i*2+ch]*(1-frac)+buf[(size_t)j*2+ch]*frac; }
};

struct FastLimiter { // zero-lookahead, ceiling -0.3 dB, fast attack / program release
    float gain=1.0f; double sr=48000;
    void prepare(double s){ sr=s; gain=1.0f; }
    void process (float& l,float& r){
        float peak=std::max(std::fabs(l),std::fabs(r));
        float target = peak>0.966f ? 0.966f/peak : 1.0f;
        float coeff = target<gain ? 0.35f : (float)std::exp(-1.0/(sr*0.060));
        gain = target+(gain-target)*coeff;
        // hard safety clamp (true-peak-ish; inter-sample peaks can exceed by <1dB)
        l=std::clamp(l*gain,-0.98f,0.98f); r=std::clamp(r*gain,-0.98f,0.98f);
    }
};

struct SectionState {
    float amount=0.0f;        // smoothed 0..1
    bool  target=false;
    double oneshotUntil=0;    // sample counter
    Smoother sm;
};

} // namespace owh
