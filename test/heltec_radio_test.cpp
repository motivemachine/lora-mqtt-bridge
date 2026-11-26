#include "../src/radio.cpp"
int64_t fake_time=0;
int fake_pins[49]={};
bool frozen=false;
int library_result=0,read_result=0,rx_starts=0,tx_starts=0;
std::vector<uint8_t> rx_bytes;
int main() {
 Radio r; assert(r.begin() && r.healthy());
 assert(fake_pins[35]==0); // OLED/Vext now belong to Display
 uint8_t bytes[12]={}; bytes[5]=protocol::Open;
 uint8_t sent_op=0; bool sent_ok=false;
 assert(!r.takeTxResult(sent_op,sent_ok));
 assert(!r.send(bytes,0) && !r.send(bytes,13));
 assert(r.send(bytes,7)); assert(r.busy()); assert(!r.send(bytes,7));
 int rssi=0; float snr=0;
 assert(r.receive(bytes,12,rssi,snr)==0);
 fake_pins[14]=1;
 assert(r.receive(bytes,12,rssi,snr)==0 && rx_starts==2);
 assert(r.takeTxResult(sent_op,sent_ok) && sent_ok && sent_op==protocol::Open);
 assert(!r.busy());
 assert(!r.takeTxResult(sent_op,sent_ok));
 rx_bytes={1,2,3,4,5,6,7}; fake_pins[14]=1;
 assert(r.receive(bytes,12,rssi,snr)==7 && bytes[6]==7 && rssi==-80 && snr==7.5);
 rx_bytes.resize(13); fake_pins[14]=1;
 assert(r.receive(bytes,12,rssi,snr)==0 && r.healthy());
 rx_bytes.resize(7); fake_pins[14]=1; read_result=RADIOLIB_ERR_CRC_MISMATCH;
 assert(r.receive(bytes,12,rssi,snr)==0 && r.healthy()); read_result=0;
 assert(r.send(bytes,7)); fake_time=2000001;
 const int transmissions=tx_starts;
 assert(r.receive(bytes,12,rssi,snr)==0 && !r.healthy());
 assert(!r.send(bytes,7) && tx_starts==transmissions);
 assert(!r.busy()); // failed transport must reject new work, not park it forever
 assert(r.takeTxResult(sent_op,sent_ok) && !sent_ok); // no timeout retry
 library_result=-2;
 Radio failed; assert(!failed.begin() && !failed.healthy());
}
