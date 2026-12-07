#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <wolfssl/options.h>
#include <wolfssl/ssl.h>
#include <wolfssl/error-ssl.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "http.hpp"
static const char host[]="discord.com";
struct Net {SOCKET s; DWORD start;};
static bool ready(Net& n,bool write){DWORD elapsed=GetTickCount()-n.start;if(elapsed>=30000)return false;DWORD left=30000-elapsed;timeval t={(long)(left/1000),(long)((left%1000)*1000)};fd_set f;FD_ZERO(&f);FD_SET(n.s,&f);return select(0,write?0:&f,write?&f:0,0,&t)==1;}
static int recv_cb(WOLFSSL*,char* b,int len,void* arg){Net& n=*(Net*)arg;if(!ready(n,false))return WOLFSSL_CBIO_ERR_TIMEOUT;int k=recv(n.s,b,len,0);if(k>0)return k;if(!k)return WOLFSSL_CBIO_ERR_CONN_CLOSE;return WSAGetLastError()==WSAEWOULDBLOCK?WOLFSSL_CBIO_ERR_WANT_READ:WOLFSSL_CBIO_ERR_GENERAL;}
static int send_cb(WOLFSSL*,char* b,int len,void* arg){Net& n=*(Net*)arg;if(!ready(n,true))return WOLFSSL_CBIO_ERR_TIMEOUT;int k=send(n.s,b,len,0);if(k>0)return k;return WSAGetLastError()==WSAEWOULDBLOCK?WOLFSSL_CBIO_ERR_WANT_WRITE:WOLFSSL_CBIO_ERR_GENERAL;}
static int fail(char* d,int cap,const char* stage,int code=0){if(code)snprintf(d,cap,"%s failed (code %d).",stage,code);else snprintf(d,cap,"%s failed.",stage);return -1;}
struct Session {Net net;WOLFSSL_CTX* ctx;WOLFSSL* ssl;bool initialized;Session():ctx(0),ssl(0),initialized(false){net.s=INVALID_SOCKET;net.start=GetTickCount();}~Session(){if(ssl)wolfSSL_free(ssl);if(ctx)wolfSSL_CTX_free(ctx);if(net.s!=INVALID_SOCKET)closesocket(net.s);if(initialized)wolfSSL_Cleanup();}};
static bool open_tcp(Session& t){hostent* h=gethostbyname(host);if(!h||h->h_addrtype!=AF_INET||h->h_length!=4)return false;t.net.start=GetTickCount();for(int i=0;h->h_addr_list[i]&&i<8;i++){if(t.net.s!=INVALID_SOCKET)closesocket(t.net.s);t.net.s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(t.net.s==INVALID_SOCKET)continue;u_long m=1;if(ioctlsocket(t.net.s,FIONBIO,&m))continue;sockaddr_in a={};a.sin_family=AF_INET;a.sin_port=htons(443);memcpy(&a.sin_addr,h->h_addr_list[i],4);if(connect(t.net.s,(sockaddr*)&a,sizeof a)==0)return true;if(WSAGetLastError()!=WSAEWOULDBLOCK||!ready(t.net,true))continue;int err=0,len=sizeof err;if(!getsockopt(t.net.s,SOL_SOCKET,SO_ERROR,(char*)&err,&len)&&!err)return true;}return false;}
static bool trust_path(char* path,DWORD cap){DWORD n=GetModuleFileNameA(0,path,cap);if(!n||n>=cap)return false;char* p=strrchr(path,'\\');if(!p||size_t(p-path)+sizeof("\\trust.pem")>cap)return false;strcpy(p+1,"trust.pem");return true;}
static bool retry(WOLFSSL* s,int k){int e=wolfSSL_get_error(s,k);return e==WOLFSSL_ERROR_WANT_READ||e==WOLFSSL_ERROR_WANT_WRITE;}
extern "C" int rc_https(const char* path,const char* token,const char* post,char* out,int cap,char* diagnostic,int dc){
 Session t;out[0]=0;if(!open_tcp(t))return fail(diagnostic,dc,"DNS / TCP");t.net.start=GetTickCount();
 if(wolfSSL_Init()!=WOLFSSL_SUCCESS)return fail(diagnostic,dc,"wolfSSL initialization");t.initialized=true;
 t.ctx=wolfSSL_CTX_new(wolfTLSv1_2_client_method());if(!t.ctx)return fail(diagnostic,dc,"TLS context");
 char ca[MAX_PATH];if(!trust_path(ca,sizeof ca)||wolfSSL_CTX_load_verify_locations(t.ctx,ca,0)!=WOLFSSL_SUCCESS)return fail(diagnostic,dc,"Trust bundle (trust.pem)");
 wolfSSL_CTX_set_verify(t.ctx,WOLFSSL_VERIFY_PEER,0);wolfSSL_CTX_SetIORecv(t.ctx,recv_cb);wolfSSL_CTX_SetIOSend(t.ctx,send_cb);
 t.ssl=wolfSSL_new(t.ctx);if(!t.ssl)return fail(diagnostic,dc,"TLS session");wolfSSL_SetIOReadCtx(t.ssl,&t.net);wolfSSL_SetIOWriteCtx(t.ssl,&t.net);
 if(wolfSSL_UseSNI(t.ssl,WOLFSSL_SNI_HOST_NAME,host,(unsigned short)strlen(host))!=WOLFSSL_SUCCESS||wolfSSL_check_domain_name(t.ssl,host)!=WOLFSSL_SUCCESS)return fail(diagnostic,dc,"SNI / hostname setup");
 int k;do{k=wolfSSL_connect(t.ssl);}while(k!=WOLFSSL_SUCCESS&&retry(t.ssl,k)&&GetTickCount()-t.net.start<30000);if(k!=WOLFSSL_SUCCESS)return fail(diagnostic,dc,"TLS / certificate / hostname",wolfSSL_get_error(t.ssl,k));
 t.net.start=GetTickCount();std::string req=post?"POST ":"GET ";req+=path;req+=" HTTP/1.1\r\nHost: discord.com\r\nUser-Agent: DiscordBot (https://discord.com, RetroCordTLS/0.1)\r\nAccept: application/json\r\nAccept-Encoding: identity\r\nConnection: close\r\n";if(*token){req+="Authorization: Bot ";req+=token;req+="\r\n";}if(post){char len[40];snprintf(len,sizeof len,"%u",(unsigned)strlen(post));req+="Content-Type: application/json\r\nContent-Length: ";req+=len;req+="\r\n";}req+="\r\n";if(post)req+=post;
 size_t pos=0;while(pos<req.size()){k=wolfSSL_write(t.ssl,req.data()+pos,(int)(req.size()-pos));if(k>0)pos+=k;else if(!retry(t.ssl,k)||GetTickCount()-t.net.start>=30000)break;}if(!req.empty())SecureZeroMemory(&req[0],req.size());if(pos!=req.size())return fail(diagnostic,dc,"HTTPS write");
 std::string wire;char buf[8192];t.net.start=GetTickCount();while(GetTickCount()-t.net.start<30000){k=wolfSSL_read(t.ssl,buf,sizeof buf);if(k<=0){if(retry(t.ssl,k))continue;return fail(diagnostic,dc,"HTTPS incomplete response",wolfSSL_get_error(t.ssl,k));}wire.append(buf,k);if(wire.size()>524288)return fail(diagnostic,dc,"HTTPS response limit");int r=rc_http(wire,out,cap);if(r>0)return r;if(r<0)return fail(diagnostic,dc,"HTTP framing / encoding");}return fail(diagnostic,dc,"HTTPS timeout");}
