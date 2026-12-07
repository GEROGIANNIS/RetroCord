#pragma once
#include "win.hpp"
#ifndef RC_WOLFSSL
extern "C" void* __cdecl memset(void* p,int c,unsigned n){volatile unsigned char* q=(volatile unsigned char*)p;while(n--)*q++=(unsigned char)c;return p;}
extern "C" void* __cdecl memcpy(void* p,const void* s,unsigned n){unsigned char* q=(unsigned char*)p;const unsigned char* r=(const unsigned char*)s;while(n--)*q++=*r++;return p;}
#else
#include <string.h>
#endif
static int len(PC s){int n=0;while(s[n])n++;return n;} static int wl(PCW s){int n=0;while(s[n])n++;return n;}
static bool eq(PC a,PC b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static void cp(char* d,PC s,int cap){int i=0;while(i+1<cap&&s[i]){d[i]=s[i];i++;}d[i]=0;}
static void cat(char* d,PC s,int cap){int n=len(d);if(n<cap)cp(d+n,s,cap-n);}
static void wc(W* d,PCW s,int cap){int i=0;while(i+1<cap&&s[i]){d[i]=s[i];i++;}d[i]=0;}
static void wa(W* d,PCW s,int cap){int n=wl(d);if(n<cap)wc(d+n,s,cap-n);}
static void toW(PC s,W* d,int cap){if(!MultiByteToWideChar(65001,0,s,-1,d,cap))d[0]=0;}
static void to8(PCW s,char* d,int cap){if(!WideCharToMultiByte(65001,0,s,-1,d,cap,0,0))d[0]=0;}
static bool idok(PC p){int n=len(p);if(n<15||n>22)return false;while(*p){if(*p<'0'||*p>'9')return false;p++;}return true;}
static bool secretok(PC p){int n=len(p);if(n<20||n>200)return false;while(*p){char c=*p++;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;}return true;}
static void number(char* out,unsigned n){char t[16];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);int j=0;while(i)out[j++]=t[--i];out[j]=0;}
static void jsonquote(char* out,PC in,int cap){out[0]=0;cat(out,"{\"content\":\"",cap);int n=len(out);for(int i=0;in[i]&&n+8<cap;i++){unsigned char c=in[i];if(c=='"'||c=='\\'){out[n++]='\\';out[n++]=c;}else if(c=='\n'||c=='\r'||c=='\t'){out[n++]='\\';out[n++]=c=='\n'?'n':c=='\r'?'r':'t';}else if(c>=32)out[n++]=c;}out[n]=0;cat(out,"\",\"allowed_mentions\":{\"parse\":[]}}",cap);}
// Small bounded JSON tokenizer. Token ranges contain nested descendants.
struct JTok {int a,b,end; char type;}; static JTok jt[16000]; static int jn,jp; static PC js;
static void ws(){while(js[jp]==' '||js[jp]=='\n'||js[jp]=='\r'||js[jp]=='\t')jp++;}
static int parse(int depth){ws();if(depth>40||jn>=16000||!js[jp])return -1;int t=jn++;jt[t].a=jp;char c=js[jp++];jt[t].type=c;if(c=='{'||c=='['){ws();char close=c=='{'?'}':']';if(js[jp]!=close){for(;;){if(c=='{'){if(js[jp]!='"'||parse(depth+1)<0)return -1;ws();if(js[jp++]!=':')return -1;}if(parse(depth+1)<0)return -1;ws();if(js[jp]!=',')break;jp++;ws();}}if(js[jp++]!=close)return -1;}else if(c=='"'){while(js[jp]&&js[jp]!='"'){if(js[jp]=='\\'){jp++;if(!js[jp])return -1;}jp++;}if(js[jp++]!='"')return -1;}else{while(js[jp]&&js[jp]!=','&&js[jp]!=']'&&js[jp]!='}'&&js[jp]!=' '&&js[jp]!='\r'&&js[jp]!='\n'&&js[jp]!='\t')jp++;}jt[t].b=jp;jt[t].end=jn;return t;}
static bool jinit(PC s){js=s;jn=jp=0;if(parse(0)<0)return false;ws();return !js[jp];}
static bool match(int t,PC s){if(t<0||t>=jn||jt[t].type!='"')return false;int n=len(s);if(jt[t].b-jt[t].a!=n+2)return false;for(int i=0;i<n;i++)if(js[jt[t].a+1+i]!=s[i])return false;return true;}
static int field(int t,PC key){if(t<0||jt[t].type!='{')return -1;for(int i=t+1;i<jt[t].end;){int v=i+1;if(v>=jt[t].end)return -1;if(match(i,key))return v;i=jt[v].end;}return -1;}
static int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static void jstr(int t,W* out,int cap){out[0]=0;if(t<0||jt[t].type!='"')return;int n=0,i=jt[t].a+1,end=jt[t].b-1;while(i<end&&n+2<cap){unsigned char c=js[i++];if(c=='\\'&&i<end){c=js[i++];if(c=='u'&&i+4<=end){int v=0;bool ok=true;for(int k=0;k<4;k++){int h=hex(js[i++]);if(h<0)ok=false;v=v*16+(h<0?0:h);}out[n++]=ok&&v?(W)v:L'?';continue;}if(c=='n'){out[n++]=L'\r';out[n++]=L'\n';continue;}if(c=='r')continue;if(c=='t')c=' ';}if(c<128)out[n++]=c?c:L'?';else{int m=(c&0xe0)==0xc0?2:(c&0xf0)==0xe0?3:(c&0xf8)==0xf0?4:1;int avail=end-(i-1);if(m>avail)m=1;int k=MultiByteToWideChar(65001,0,js+i-1,m,out+n,cap-n-1);if(k)n+=k;else out[n++]=L'?';i+=m-1;}}out[n]=0;}
static bool jtrue(int t){return t>=0&&jt[t].b-jt[t].a==4&&js[jt[t].a]=='t';}
static bool jnum(int t,int v){if(t<0)return false;int n=0;for(int i=jt[t].a;i<jt[t].b;i++){if(js[i]<'0'||js[i]>'9'||n>1000)return false;n=n*10+js[i]-'0';}return n==v;}
static const int RAW=262144; static char raw[RAW]; static char payload[50000]; static W result[65536];
static void err(PCW s){wc(result,s,65536);}
#ifdef RC_WOLFSSL
extern "C" int rc_https(const char*, const char*, const char*, char*, int, char*, int);
#endif
static bool discord(PC path,PC token,PC post){
#ifdef RC_WOLFSSL
 char diagnostic[256]={}; raw[0]=0;
 int status=rc_https(path,token,post,raw,RAW,diagnostic,sizeof diagnostic);
 if(status<0){toW(diagnostic,result,65536);return false;}
 if(status<200||status>=300){if(status==429)err(L"Discord rate limit. Wait before retrying.");else{W w[32];char num[16];number(num,status);toW(num,w,32);err(L"Discord HTTP ");wa(result,w,65536);wa(result,L". Check bot permissions and configuration.",65536);}return false;}return true;
#else
 (void)path;(void)token;(void)post;err(L"Offline preview only. Build the wolfSSL version for direct HTTPS.");return false;
#endif
}
static void channelpath(char* path,PC id,PC suffix){cp(path,"/api/v10/channels/",256);cat(path,id,256);cat(path,suffix,256);}
static bool verify(PC token,PC id){if(!secretok(token)||!idok(id)){err(L"Enter a bot token and numeric server channel ID.");return false;}if(!discord("/api/v10/users/@me",token,0))return false;if(!jinit(raw)||!jtrue(field(0,"bot"))){err(L"Only official Discord bot accounts are supported.");return false;}char path[256];channelpath(path,id,"");if(!discord(path,token,0))return false;if(!jinit(raw)||field(0,"guild_id")<0||!(jnum(field(0,"type"),0)||jnum(field(0,"type"),5)||jnum(field(0,"type"),10)||jnum(field(0,"type"),11)||jnum(field(0,"type"),12))){err(L"Only server text channels or threads are supported.");return false;}return true;}
static bool history(PC token,PC id){char path[256];channelpath(path,id,"/messages?limit=20");if(!discord(path,token,0))return false;if(!jinit(raw)||jt[0].type!='['){err(L"Invalid Discord response.");return false;}int list[32],n=0;for(int i=1;i<jt[0].end&&n<32;i=jt[i].end)list[n++]=i;result[0]=0;while(n){int t=list[--n],a=field(t,"author");W name[256],msg[8192],date[64];jstr(field(a,"global_name"),name,256);if(!name[0])jstr(field(a,"username"),name,256);if(!name[0])wc(name,L"Unknown",256);jstr(field(t,"timestamp"),date,64);if(wl(date)>19)date[19]=0;if(wl(date)>10)date[10]=' ';jstr(field(t,"content"),msg,8192);wa(result,name,65536);wa(result,L"  ",65536);wa(result,date,65536);wa(result,L" UTC\r\n",65536);wa(result,msg[0]?msg:L"[No visible text / attachment]",65536);wa(result,L"\r\n\r\n",65536);}if(!result[0])err(L"No recent messages.");return true;}
static DWORD lastsend=0;static bool sendmsg(PC token,PC id,PC msg){if(!msg[0]||len(msg)>8000){err(L"Message empty or too long.");return false;}DWORD now=GetTickCount();if(lastsend&&now-lastsend<2000){err(L"Wait two seconds between messages.");return false;}lastsend=now;char path[256];channelpath(path,id,"/messages");jsonquote(payload,msg,sizeof payload);bool sent=discord(path,token,payload);memset(payload,0,sizeof payload);if(!sent)return false;err(L"Message sent as bot. Refresh to see it.");return true;}
static bool sockinit(){static union { unsigned long align; char buf[512]; } data;return WSAStartup(0x0202,data.buf)==0;}
