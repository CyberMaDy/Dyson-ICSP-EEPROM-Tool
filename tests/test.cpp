#include <cassert>
#include <iostream>
#include <cstring>
#define HOST_TEST
#include "../DysonICSP/DysonICSP.ino"
SerialStub Serial;
uint8_t device[256];
int reads=0, writes=0, glitchAt=-1, failAt=-1;
bool idOK=true;
void line(uint8_t,bool){}
bool checkID(){return idOK;}
void readEEPROM(uint8_t *out){
  ++reads; memcpy(out, device,256);
  if(reads==glitchAt) memset(out+251,0xFF,5);
}
bool programByte(uint8_t addr,uint8_t oldValue,uint8_t value){
  ++writes;
  assert(addr==PATCH_A || addr==PATCH_B);
  if(writes==failAt || device[addr]!=oldValue) return false;
  device[addr]=value; return true;
}
void reset(){
  // Synthetic EEPROM: no personal/device dump shipped.
  for(int i=0;i<256;i++) device[i]=i ^ 0xA5;
  memcpy(device,PROFILE,16); device[PATCH_A]=0x58;device[PATCH_B]=0x03;
  reads=writes=0;glitchAt=failAt=-1;idOK=true;
  haveBackup=staged=writeAttempted=false;
  Serial.log.str(""); Serial.log.clear();
}
bool logged(const char *s){return Serial.log.str().find(s)!=std::string::npos;}
int main(){
  reset(); writeCommand(); assert(!writes);
  readCommand(); assert(haveBackup && reads==2);
  prepareCommand(); assert(staged && !writes);
  uint8_t before[256];memcpy(before,device,256);
  executeCommand('P'); assert(!writes && !memcmp(before,device,256));
  glitchAt=5; // transient first verify read, then two good reads
  writeCommand();assert(writes==2 && logged("VERIFIED TWICE"));
  for(int i=0;i<256;i++) assert(device[i]==(i==PATCH_A?0:i==PATCH_B?0x7F:before[i]));
  readCommand();assert(!memcmp(original,before,256));writeCommand();assert(writes==2);
  reset(); device[0]='X';readCommand();prepareCommand();writeCommand();assert(!writes);
  reset(); device[PATCH_A]=0x59;readCommand();prepareCommand();writeCommand();assert(!writes);
  reset(); glitchAt=2;readCommand();assert(!haveBackup);prepareCommand();writeCommand();assert(!writes);
  reset(); readCommand();prepareCommand();device[200]^=1;writeCommand();assert(!writes);
  reset(); readCommand();prepareCommand();executeCommand('C');writeCommand();assert(!writes);
  reset(); readCommand();prepareCommand();failAt=1;writeCommand();assert(writes==1 && logged("WRITE/VERIFY FAILED"));
  reset(); idOK=false;readCommand();assert(!haveBackup);prepareCommand();writeCommand();assert(!writes);
  reset(); memset(device,0xFF,256);readCommand();assert(!haveBackup);
  reset();device[PATCH_A]=0;device[PATCH_B]=0x7F;readCommand();prepareCommand();writeCommand();assert(!writes);
  std::cout << "12 host scenarios passed\n";
}
