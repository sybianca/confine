// SPDX-License-Identifier: AGPL-3.0-only
// Offline prototype used to check the rules in docs/SPEC.md. Not production code: no modulation,
// no crossfades, 48 kHz only.  c++ -std=c++17 -O3 fdn.cpp -o fdn && ./fdn > traces.json
#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <string>
#include <algorithm>
using namespace std; const int N=16; const float FS=48000;
struct P{float pre=40,size=320,spread=.62,dens=.8,decay=8,shape=0,hi=.5,lo=.8;bool inf=false;};
struct DL{vector<float>b;int w=0;DL(int n=1):b(n,0.f){}void push(float x){b[w]=x;w=(w+1)%b.size();}float at(int d){int i=w-d;while(i<0)i+=b.size();return b[i];}};
struct Eng{P p;int D[N];float g[N],gh[N],gl[N],s1[N]={},s2[N]={};vector<DL>l;DL pre[2],fir[2];vector<int>tp[2];vector<float>tg[2];
 struct AP{DL d;int n;float c;};vector<AP>ap[2];float a1,a2,th;bool freeze=false;float dry2fdn=1,firAmt=0,fdnAmt=1;
 Eng(P q):p(q){mt19937 r(7);uniform_real_distribution<float>u(0,1);
  for(int i=0;i<N;i++){float v=i?min(1.f,(i+.6f*(u(r)-.5f))/(N-1)):0;float ms=p.size*exp(-p.spread*log(12.f)*v);D[i]=max(8,(int)lround(ms*FS/1000));l.emplace_back(D[i]+2);set(i);}
  a1=1-exp(-2*M_PI*4000/FS);a2=1-exp(-2*M_PI*250/FS);th=p.dens*M_PI/4;
  for(int c=0;c<2;c++){int n=max(1,(int)(p.pre*FS/1000));pre[c]=DL(n+2);float L=min(p.decay,4.f)*FS;fir[c]=DL((int)L+2);int K=128;float e=0;
   for(int k=0;k<K;k++){float t=(k+u(r))/K;tp[c].push_back(1+(int)(t*(L-2)));float a=pow(10.f,-60*(1-t)/20*.75f)*(u(r)<.5?-1:1);tg[c].push_back(a);e+=a*a;}for(auto&x:tg[c])x/=sqrt(e);
   int ds[4]={c?149:142,c?391:379,c?797:773,c?1559:1531};for(int d:ds)ap[c].push_back({DL(d+2),d,.7f*p.dens});}
  float s=p.shape;firAmt=min(1.f,fabs(s)*2);dry2fdn=1-firAmt;fdnAmt=s<0?1-fabs(s):1;}
 void set(int i){float t=D[i]/FS;auto G=[&](float T){return p.inf?1.f:pow(10.f,-3*t/T);};g[i]=G(p.decay);gh[i]=G(p.decay*p.hi);gl[i]=G(p.decay*p.lo);if(p.inf)g[i]=gh[i]=gl[i]=1;}
 void frz(){freeze=true;for(int i=0;i<N;i++)g[i]=gh[i]=gl[i]=1;}
 static float sat(float x){const float T=.7f,M=2.f;float a=fabs(x);if(a<=T)return x;float y=T+(M-T)*tanh((a-T)/(M-T));return copysign(y,x);}
 void run(float L,float R,float&oL,float&oR){float in[2]={freeze?0:L,freeze?0:R},fo[2];
  for(int c=0;c<2;c++){pre[c].push(in[c]);float x=pre[c].at(max(1,(int)(p.pre*FS/1000)));fir[c].push(x);float f=0;if(firAmt>0)for(size_t k=0;k<tp[c].size();k++)f+=tg[c][k]*fir[c].at(tp[c][k]);
   x=dry2fdn*x+firAmt*f;for(auto&a:ap[c]){float d=a.d.at(a.n);float v=x-a.c*d;a.d.push(v);x=d+a.c*v;}in[c]=x;fo[c]=x;}
  float v[N];oL=oR=0;for(int i=0;i<N;i++){float x=l[i].at(D[i]);s1[i]+=a1*(x-s1[i]);float y=g[i]*s1[i]+gh[i]*(x-s1[i]);s2[i]+=a2*(y-s2[i]);y+=(gl[i]/g[i]-1)*s2[i];v[i]=sat(y);(i&1?oR:oL)+=x*((i>>1)&1?-1:1);}
  float c=cos(th),s=sin(th);for(int h=1;h<N;h<<=1)for(int i=0;i<N;i+=2*h)for(int j=i;j<i+h;j++){float a=v[j],b=v[j+h];v[j]=c*a-s*b;v[j+h]=s*a+c*b;}
  for(int i=0;i<N;i++)l[i].push(v[i]+in[i&1]*.35355f);
  oL=.35355f*oL*fdnAmt+(p.shape<0?fabs(p.shape)*fo[0]:0);oR=.35355f*oR*fdnAmt+(p.shape<0?fabs(p.shape)*fo[1]:0);}};
vector<float> ir(P p,float sec){Eng e(p);vector<float>o;for(int n=0;n<sec*FS;n++){float a,b;e.run(n==0,n==0,a,b);o.push_back(a*a+b*b);}return o;}
void trace(const char*nm,P p,float sec,int B){auto o=ir(p,sec);vector<double>e(B);for(size_t i=0;i<o.size();i++)e[min<size_t>(B-1,i*B/o.size())]+=o[i];double m=*max_element(e.begin(),e.end());printf("\"%s\":[",nm);for(int i=0;i<B;i++)printf("%s%.1f",i?",":"",max(-60.,10*log10(e[i]/m+1e-12)));printf("],\n");}
int main(){printf("{\n");P d;trace("default",d,10,250);{P p=d;p.spread=0;p.dens=0;trace("echo",p,10,250);}{P p=d;p.spread=.3;p.dens=.3;trace("cluster",p,10,250);}{P p=d;p.spread=1;p.dens=1;trace("wash",p,10,250);}{P p=d;p.shape=-1;trace("reverse",p,10,250);}{P p=d;p.shape=.6;trace("bloom",p,10,250);}printf("\"z\":0}\n");
 // T60 by Schroeder -5..-35
 for(float T:{.5f,2.f,8.f,30.f})for(float sp:{0.f,.62f,1.f})for(float sz:{60.f,320.f,1500.f}){if(sz/1000*8>T)continue;P p=d;p.decay=T;p.spread=sp;p.size=sz;p.hi=p.lo=1;p.pre=0;auto o=ir(p,T*1.6);double E=0;vector<double>c(o.size());for(int i=o.size()-1;i>=0;i--){E+=o[i];c[i]=E;}int a=-1,b=-1;for(size_t i=0;i<c.size();i++){double x=10*log10(c[i]/c[0]);if(a<0&&x<-5)a=i;if(b<0&&x<-35){b=i;break;}}fprintf(stderr,"T60 cible %.1f spread %.2f size %.0f -> %.2f (%+.1f%%)\n",T,sp,sz,(b-a)/FS*2,((b-a)/FS*2/T-1)*100);}
 mt19937 r(3);uniform_real_distribution<float>u(-1,1);
 {Eng e(d);double E0=0,E1=0;float a,b;for(int n=0;n<3*FS;n++){float x=.25f*u(r);e.run(x,.25f*u(r),a,b);}e.frz();int T=60*FS;for(int n=0;n<T;n++){e.run(u(r),u(r),a,b);if(n<FS*2)E0+=a*a+b*b;if(n>=T-FS*2)E1+=a*a+b*b;}fprintf(stderr,"freeze 60s derive %.3f dB\n",10*log10(E1/E0));}
 for(float sz:{60.f,320.f,2000.f}){P p=d;p.inf=true;p.size=sz;Eng e(p);float m=0,a,b;bool ok=true;for(int n=0;n<600*FS;n++){e.run(u(r),u(r),a,b);m=max(m,max(fabs(a),fabs(b)));ok&=isfinite(a);}fprintf(stderr,"inf 600s size %.0f pic %.1f dBFS fini %d\n",sz,20*log10(m),ok);}
}
