// host test: g++ -std=gnu++20 -I../src test_names.cpp -o t && ./t names.txt <BaristaIconDataBase.dat from a dumped or emulated menu save>
#include "names.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
typedef std::vector<uint8_t> V;
static V rd(const char*p){FILE*f=fopen(p,"rb");assert(f);V v;int c;while((c=fgetc(f))!=EOF)v.push_back(c);fclose(f);return v;}
static std::string u16(const uint8_t*p,int n){std::string s;for(int i=0;i<n;i++){unsigned c=p[2*i]<<8|p[2*i+1];if(!c)break;if(c<128)s+=c;else if(c<0x800){s+=0xC0|c>>6;s+=0x80|(c&63);}else{s+=0xE0|c>>12;s+=0x80|(c>>6&63);s+=0x80|(c&63);}}return s;}
static void id(uint8_t*p,uint64_t v){for(int i=7;i>=0;i--){p[i]=v;v>>=8;}}
int main(int,char**a){
  static AppNames t; V n=rd(a[1]); assert(names_parse(t,(char*)n.data(),n.size())==22);
  for(int i=0;i<t.n;i++)printf("%016llx [%s] [%s]\n",(unsigned long long)t.e[i].id,t.e[i].longname,t.e[i].shortname);
  // real cache file: three built-in records, none listed except the menu's own -> all others unchanged
  V db=rd(a[2]); assert(db.size()==0x1c24+3*ICON_REC_SIZE);
  for(int r=0;r<3;r++){V x(db.begin()+0x1c24+r*ICON_REC_SIZE,db.begin()+0x1c24+(r+1)*ICON_REC_SIZE),y=x;assert(!names_icon_record(t,y.data())&&x==y);
    // same record as the Daily Log with an old name
    id(y.data(),0x000500101004C000ull); V z=y; bool had=y[0x30]|y[0x31]; assert(names_icon_record(t,y.data())==had);
    if(had){assert(u16(&y[0x30],64)=="일일 기록"&&u16(&y[0xB0],128)=="일일 기록");
      for(size_t i=0;i<y.size();i++)if(i<0x30||i>=0x1B0)assert(y[i]==z[i]);} else assert(y==z);}
  // meta
  V m(META_SIZE,0xAA),o=m; id(&m[0],0x000500101004A000ull); assert(names_meta(t,m.data()));
  assert(!strcmp((char*)&m[0x38C],"Mii 스튜디오")&&!strcmp((char*)&m[0x1B8C],"Mii 스튜디오"));
  for(size_t i=8;i<m.size();i++)if(!(i>=0x38C&&i<0x58C)&&!(i>=0x1B8C&&i<0x1C8C))assert(m[i]==0xAA);
  id(&o[0],0x0005000010101234ull);V o2=o;assert(!names_meta(t,o.data())&&o==o2); id(&o[0],0);assert(!names_meta(t,o.data()));
  // HOME Menu applications as the Daily Log numbers them (no region digit), and other regions' numbers
  auto L=[&](uint64_t v){const AppName*n=names_find(t,v);return std::string(n?n->longname:"-");};
  assert(L(0x0005003010012000ull)=="인터넷 브라우저"&&L(0x0005003010014000ull)=="닌텐도 e숍"&&L(0x000500301001210Aull)=="인터넷 브라우저"&&L(0x0005001010047200ull)=="본체 설정");
  assert(L(0x000500301001000Aull)=="HOME 버튼 메뉴"&&L(0x0005000010012000ull)=="-"&&L(0x000500301001B000ull)=="-"&&L(0x0005001B10047000ull)=="-"&&L(0)=="-");
  // bad input
  static AppNames b; auto P=[&](std::string s){return names_parse(b,s.data(),s.size());};
  assert(P("")==0&&P("\n\n")==0&&P("# comment\n")==0&&P("000500101004C00 = x")==0&&P("000500101004C000 x")==0&&P("000500101004C000 = ")==0);
  assert(P("000500101004C000 = a |")==0&&P("000500101004C000 = \xff\xfe")==0&&P("000500101004C000 = \xea\xb0")==0);
  assert(P("000500101004C000 = "+std::string(200,'a'))==0&&P("000500101004c000=a | b")==1&&!strcmp(b.e[0].shortname,"b"));
  std::string s;for(int i=0;i<300;i++)s+="000500101004C000 = a\n";assert(P(s)==256);
  srand(1);for(int k=0;k<200000;k++){std::string q="000500101004C000 = ";int l=rand()%90;for(int i=0;i<l;i++)q+=(char)(rand()%6?rand():"|\\n\n=0"[rand()%6]);
    q.shrink_to_fit();P(q);V r(0x1c0);if(b.n){id(&r[0],b.e[0].id);r[0x31]=1;nm_put16(&r[0x30],64,b.e[0].shortname);nm_put16(&r[0xB0],128,b.e[0].longname);}}
  // names that are not in the list
  static FoundNames f; V r(db.begin()+0x1c24+2*ICON_REC_SIZE,db.begin()+0x1c24+3*ICON_REC_SIZE);
  nm_put16(&r[0xB0],128,"ゼルダ\nA é"); id(&r[0],0x0005000010101234ull);
  assert(names_found(f,t,r.data())&&!names_found(f,t,r.data())&&f.n==1&&!strcmp(f.e[0].name,"ゼルダ\\nA é"));
  id(&r[0],0x000500101004C000ull);assert(!names_found(f,t,r.data()));id(&r[0],0x1234);assert(!names_found(f,t,r.data()));
  for(int i=0;i<400;i++){id(&r[0],0x0005000020000000ull+i);for(int k=0xB0;k<0x1B0;k++)r[k]=rand();names_found(f,t,r.data());}
  assert(f.n==256);for(int i=0;i<f.n;i++)assert(memchr(f.e[i].name,0,128));
  puts("all ok");}
