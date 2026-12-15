#pragma once
#include <stdint.h>
#include <cstdio>
#include <cstring>
// IMF-fixdate (RFC 9110), UTC. No local timezone dependence.
inline int64_t ecubeHttpDate(const char* s){
 if(!s || strlen(s)!=29 || s[3]!=',' || s[4]!=' ' || s[7]!=' ' || s[11]!=' ' || s[16]!=' ' || s[19]!=':' || s[22]!=':' || strcmp(s+25," GMT"))return 0;
 const int digits[]={5,6,12,13,14,15,17,18,20,21,23,24};
 for(int i:digits)if(s[i]<'0'||s[i]>'9')return 0;
 const char* months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
 const char* weekdays[]={"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
 int m=0;while(m<12 && strncmp(s+8,months[m],3))++m;
 int d=(s[5]-'0')*10+s[6]-'0', y=(s[12]-'0')*1000+(s[13]-'0')*100+(s[14]-'0')*10+s[15]-'0';
 int h=(s[17]-'0')*10+s[18]-'0', mi=(s[20]-'0')*10+s[21]-'0', sec=(s[23]-'0')*10+s[24]-'0';
 if(y<2024||y>=2100||m==12||d<1||h>23||mi>59||sec>59)return 0;
 auto leap=[](int n){return n%4==0&&(n%100!=0||n%400==0);};
 const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
 if(d>lengths[m]+(m==1&&leap(y)))return 0;
 int64_t days=0;for(int n=1970;n<y;++n)days+=365+leap(n);
 for(int n=0;n<m;++n)days+=lengths[n]+(n==1&&leap(y));days+=d-1;
 if(strncmp(s,weekdays[(days+4)%7],3))return 0;
 return ((days*24+h)*60+mi)*60+sec;
}
