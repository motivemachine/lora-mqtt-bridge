#include <assert.h>
#include <math.h>
#include "../gate/src/main.cpp"
void receive(uint8_t op,uint8_t seq,bool corrupt=false) {
 uint8_t data[12]; size_t n=protocol::encode(data,protocol::gate,protocol::bridge,seq,op);
 if(corrupt) data[n-1]^=1;
 LoRa.incoming.assign(data,data+n); LoRa.cursor=0;
 pollRadio(clock_ms); LoRa.incoming.clear();
}
int main() {
 setup();
 assert(position==GatePosition::UNKNOWN && motion==Motion::IDLE);
 for(int pin=4;pin<=7;++pin) assert(pins[pin]==LOW);
 updateBatteryTelemetry(); assert(batteryValid && batteryMillivolts==13000 && !batteryLow);
 sensorOne.voltage=sensorTwo.voltage=11.8f;
 updateBatteryTelemetry(); assert(batteryLow);
 sensorOne.voltage=sensorTwo.voltage=12.2f;
 updateBatteryTelemetry(); assert(batteryLow); // hysteresis
 sensorOne.voltage=sensorTwo.voltage=12.5f;
 updateBatteryTelemetry(); assert(!batteryLow);
 sensorOne.voltage=NAN; updateBatteryTelemetry(); assert(!batteryValid && batteryMillivolts==0);
 sensorOne.voltage=13; sensorTwo.voltage=15;
 updateBatteryTelemetry(); assert(!batteryValid); // reject disagreeing sensors
 sensorTwo.voltage=13;
 receive(protocol::Toggle,1,true); assert(motion==Motion::IDLE);
 receive(protocol::Status,2); assert(motion==Motion::IDLE);
 serviceRadioTelemetry(); assert(LoRa.outgoing[5]==protocol::State);
 periodicTasks(clock_ms); serviceRadioTelemetry();
 protocol::Telemetry telemetry;
 assert(protocol::decode(LoRa.outgoing.data(),LoRa.outgoing.size(),telemetry));
 assert(telemetry.opcode==protocol::Health && telemetry.battery_valid && telemetry.battery_mv==13000);
 receive(protocol::Toggle,3); assert(motion==Motion::OPENING && pins[4]==HIGH && pins[5]==LOW);
 finishMotion(); assert(position==GatePosition::OPEN);
 receive(protocol::Toggle,3); assert(motion==Motion::IDLE); // duplicate must not close
 fault=Fault::OVERCURRENT; receive(protocol::Toggle,4); assert(motion==Motion::IDLE);
 receive(protocol::Close,5); assert(motion==Motion::CLOSING); // explicit recovery matches reference
 reportFault(Fault::OVERCURRENT);
 for(int pin=4;pin<=7;++pin) assert(pins[pin]==LOW);
 clock_ms=3600000; periodicTasks(clock_ms);
 assert(statusPending && healthPending && uptimeHours==1);
}
