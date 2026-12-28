#!/usr/bin/env python3
"""Compile the real firmware callback against a host I/O stub; emit no audio."""
from pathlib import Path
import os
import subprocess
import tempfile

STUB = r"""
#include <stdint.h>
#include <cassert>
#include <cstdio>
#include <cmath>
#include <algorithm>
class ComputerCard {
public:
 enum class Knob {Main,X,Y}; enum class Input {Audio2};
 enum Switch {Up,Middle,Down};
 bool gate=false, prev=false, pulse2=false, changed=false;
 int sw=Middle, ampLed=0, y=0; int32_t output=0;
 virtual void ProcessSample() {}
 int KnobVal(Knob k){return k==Knob::Main ? 2048:(k==Knob::Y ? y:0);}
 bool Connected(Input){return false;}
 int AudioIn1(){return 0;} int AudioIn2(){return 0;}
 int CVIn1(){return 0;} int CVIn2(){return 0;}
 int SwitchVal(){return sw;}
 bool PulseIn1(){return gate;}
 bool PulseIn1RisingEdge(){return gate&&!prev;}
 bool PulseIn2RisingEdge(){return pulse2;}
 bool SwitchChanged(){return changed;}
 void AudioOut1(int v){output=v;} void AudioOut2(int){}
 void CVOut1(int){} void CVOut2(int){}
 void PulseOut1(bool){} void PulseOut2(bool){}
 void LedBrightness(int n,int v){if(n==0)ampLed=v;}
 void tick(){ProcessSample();prev=gate;pulse2=false;changed=false;}
};
"""

CHECKS = r"""
double colourGain(double hz){
 DubWarning d;
 double inputEnergy=0,outputEnergy=0;
 for(int n=0;n<48000;n++){
  int x=int(500*std::sin(6.283185307179586*hz*n/48000));
  int v=d.colourEcho(x);
  if(n>=24000){inputEnergy+=double(x)*x;outputEnergy+=double(v)*v;}
 }
 return std::sqrt(outputEnergy/inputEnergy);
}

int main(){
 const double bass=colourGain(40),mid=colourGain(500);
 const double presence=colourGain(3000),treble=colourGain(8000);
 std::printf("Feedback filter gain: 40 Hz %.3f, 500 Hz %.3f, 3 kHz %.3f, 8 kHz %.3f\n",
  bass,mid,presence,treble);
 assert(bass<mid*0.4 && mid>0.8 && presence>0.5 && treble<presence);
 {static DubWarning d;
  d.gate=true;d.tick();assert(d.gateEnv==4095 && d.hitEnv==4087);
  for(int i=0;i<96000;i++){d.tick();assert(d.gateEnv==4095);}
  assert(d.hitEnv==0);
  d.gate=false;for(int i=0;i<6;i++)d.tick();assert(d.gateEnv==4094);
  for(int i=0;i<24564;i++)d.tick();assert(d.gateEnv==0);
  d.gate=true;d.tick();assert(d.gateEnv==4095 && d.hitEnv==4087);
  d.gate=false;for(int i=0;i<24570;i++)d.tick();assert(d.gateEnv==0);
  d.pulse2=true;d.tick();assert(d.hitEnv==4091);
  for(int i=0;i<1200;i++)d.tick();assert(d.ampLed==0);
  d.sw=ComputerCard::Up;d.tick();assert(d.ampLed==4095);
  d.sw=ComputerCard::Down;d.changed=true;d.tick();assert(d.wheelTimer==24575);
 }
 {int prev=0;
  for(int x=0;x<=16384;x++){
   int v=DubWarning::saturateDelay(x);
   assert(v>=prev && v<=2047);
   assert(DubWarning::saturateDelay(-x)==-v);
   if(x<=1024)assert(v==x);
   prev=v;
  }
 }
 for(int polarity:{-1,1}){
  static DubWarning d;d.feedbackDcQ12=0;
  int v=0;for(int n=0;n<48000;n++)v=d.blockFeedbackDc(polarity*1500);
  assert(std::abs(v)<=1);
 }
 {static DubWarning d;
  d.delayTimeQ12=1000*4096+2048;
  d.echo[(d.echoWrite-1000)&16383]=1000;
  d.echo[(d.echoWrite-1001)&16383]=-1000;
  assert(d.readEcho(d.delayTimeQ12)==0);
  // Exercise fractional ring wrap with the newer sample at index zero.
  d.echoWrite=1000;
  d.echo[0]=1000;d.echo[16383]=-1000;
  assert(d.readEcho(d.delayTimeQ12)==0);
  for(int target:{420*4096,16382*4096,760*4096}){
   for(int n=0;n<96000;n++){
    int previous=d.delayTimeQ12;d.readEcho(target);
    assert(std::abs(d.delayTimeQ12-previous)<=1024);
    assert(d.delayTimeQ12>=420*4096 && d.delayTimeQ12<=16382*4096);
   }
   assert(std::abs(d.delayTimeQ12-target)<=4095);
  }
 }
 {static DubWarning d;d.y=4095;
  double energy=0,sum=0;int low=2047,high=-2048;
  for(int n=0;n<12*48000;n++){
   d.gate=n<48000;d.tick();
   assert(d.output>=-2048 && d.output<=2047);
   if(n>=11*48000){energy+=double(d.output)*d.output;sum+=d.output;
    low=std::min(low,int(d.output));high=std::max(high,int(d.output));}
  }
  const double mean=sum/48000;
  const double ac=std::sqrt(energy/48000-mean*mean);
  std::printf("Max-Y feedback after 11 s without gate: AC RMS %.1f, mean %.1f, range %d..%d\n",ac,mean,low,high);
  assert(d.gateEnv==0 && ac>50 && low<0 && high>0 && std::abs(mean)<100);
  // Reduce Y and verify release rather than a latched/frozen buffer.
  d.y=0;energy=0;
  for(int n=0;n<5*48000;n++){
   d.tick();if(n>=4*48000)energy+=double(d.output)*d.output;
  }
  double tail=std::sqrt(energy/48000);
  std::printf("Y=0 after 5 s: RMS %.1f\n",tail);
  assert(tail<10);
 }
 puts("PASS: feedback tone/bass rejection, gate/release, attack/retrigger, Pulse 2, Z Up/Down, saturation symmetry/bounds, DC rejection, interpolation/wrap, slew bounds, sustained AC feedback and decay");
}
"""

source = (Path(__file__).resolve().parents[1] / "main.cpp").read_text()
source = source.replace('#include "ComputerCard.h"', '')
source = source.replace('#include "hardware/clocks.h"', '')
source = source.split('\nDubWarning card;')[0].replace('private:', 'public:')
with tempfile.TemporaryDirectory(prefix="dub-warning-dsp-") as directory:
    path = Path(directory)
    (path / "verify.cpp").write_text(STUB + source + CHECKS)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2",
                    str(path / "verify.cpp"), "-o", str(path / "verify")], check=True)
    subprocess.run([str(path / "verify")], check=True)
