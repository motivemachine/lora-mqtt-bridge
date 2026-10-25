#include "../src/radio_hal.h"
#include <assert.h>
int fake_pins[49]={};
int64_t fake_time=0;
int main() {
 RadioHal hal;
 RadioLibHal* interface=&hal;
 // Reproduce Module::init's virtual call, then the first radio SPI transfer.
 interface->init();
 uint8_t command[2]={0,0},reply[2]={};
 interface->spiTransfer(command,sizeof(command),reply);
 // Repeated initialization must not register another bus/device.
 interface->init();
 interface->spiTransfer(command,sizeof(command),reply);
 interface->term();
 interface->term();
 interface->init();
 interface->spiTransfer(command,sizeof(command),reply);
 interface->term();
}
