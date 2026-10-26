#include <assert.h>
#include <string.h>
#include "last_issued_command.h"
int main() {
 LastIssuedCommand last;
 assert(!strcmp(last.value(),"NONE"));
 const uint8_t ops[]={protocol::Open,protocol::Close,protocol::Toggle,protocol::Status};
 const char* names[]={"OPEN","CLOSE","TOGGLE","STATUS"};
 for (unsigned i=0;i<4;++i) { last.accepted(ops[i]); assert(!strcmp(last.value(),names[i])); }
 last.accepted(0xff); assert(!strcmp(last.value(),"STATUS"));
 LastIssuedCommand reboot; assert(!strcmp(reboot.value(),"NONE"));
}
