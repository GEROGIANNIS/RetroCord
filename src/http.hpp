#pragma once
#include <string>
#include <cstring>
#include <cctype>
#include <cstdlib>
// Returns -1 malformed/unsupported, 0 incomplete, or HTTP status on complete body.
inline int rc_http(const std::string& wire, char* out, size_t cap) {
 const size_t h=wire.find("\r\n\r\n"); if(h==std::string::npos)return wire.size()>16384?-1:0;
 if(h>16384||wire.compare(0,9,"HTTP/1.1 ")!=0||h<12)return -1;
 if(!isdigit((unsigned char)wire[9])||!isdigit((unsigned char)wire[10])||!isdigit((unsigned char)wire[11]))return -1;
 int status=(wire[9]-'0')*100+(wire[10]-'0')*10+wire[11]-'0'; if(status<200||status>599)return -1;
 bool chunk=false, haslen=false, enc=false;size_t length=0,p=wire.find("\r\n")+2;
 while(p<h){size_t e=wire.find("\r\n",p),c=wire.find(':',p);if(e==std::string::npos||c>=e)return -1;
 std::string key=wire.substr(p,c-p),v=wire.substr(c+1,e-c-1);for(size_t i=0;i<key.size();++i)key[i]=(char)tolower((unsigned char)key[i]);while(!v.empty()&&(v[0]==' '||v[0]=='\t'))v.erase(0,1);while(!v.empty()&&(v.back()==' '||v.back()=='\t'))v.pop_back();for(size_t i=0;i<v.size();++i)v[i]=(char)tolower((unsigned char)v[i]);
 if(key=="content-length"){if(haslen||v.empty())return -1;haslen=true;for(size_t i=0;i<v.size();++i){if(!isdigit((unsigned char)v[i])||length>cap/10)return -1;length=length*10+v[i]-'0';}if(length>=cap)return -1;}
 if(key=="transfer-encoding"){if(chunk||v!="chunked")return -1;chunk=true;}
 if(key=="content-encoding"){if(enc||v!="identity")return -1;enc=true;}p=e+2;}
 p=h+4; if(chunk&&haslen)return -1; if(status==204||status==304){if(chunk|| (haslen&&length))return -1;out[0]=0;return status;}
 if(haslen){if(wire.size()-p<length)return 0;if(wire.size()-p!=length||memchr(wire.data()+p,0,length))return -1;memcpy(out,wire.data()+p,length);out[length]=0;return status;}
 if(!chunk)return -1;size_t n=0;
 for(;;){size_t e=wire.find("\r\n",p);if(e==std::string::npos)return wire.size()-p>128?-1:0;if(e==p||e-p>128)return -1;size_t count=0;for(size_t i=p;i<e;++i){char c=wire[i];if(c==';') {if(i==p)return -1;break;}int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;if(d<0||count>cap/16)return -1;count=count*16+d;}p=e+2;
 if(!count){if(wire.size()-p<2)return 0;if(wire.compare(p,2,"\r\n")==0){if(wire.size()!=p+2)return -1;out[n]=0;return status;}size_t t=wire.find("\r\n\r\n",p);if(t==std::string::npos)return wire.size()-p>16384?-1:0;if(wire.size()!=t+4)return -1;out[n]=0;return status;}
 if(count>=cap-n)return -1;if(wire.size()-p<count+2)return 0;if(wire.compare(p+count,2,"\r\n")||memchr(wire.data()+p,0,count))return -1;memcpy(out+n,wire.data()+p,count);n+=count;p+=count+2;}
}
