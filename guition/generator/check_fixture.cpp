#include "I2CFixture/fixture.h"
extern "C" {
#include "i2c_decode.h"
}
#include <cassert>
#include <cstdio>
#include <vector>

constexpr Fixture fixture=makeFixture();
static void receive(void *arg, i2c_event e){
    static_cast<std::vector<i2c_event> *>(arg)->push_back(e);
}
int main(){
    std::vector<uint8_t> microseconds(19,3);
    for(unsigned packet=0;packet<3;packet++){
        for(size_t i=0;i<fixture.n;i++){
            const Slice item=fixture.slices[i];
            microseconds.insert(microseconds.end(),item.us,item.level);
        }
        microseconds.insert(microseconds.end(),3000,3);
    }
    unsigned runs=0;
    for(unsigned t:{990,1000,1010}){
        for(unsigned phase=0;phase<t;phase+=25){
            std::vector<uint8_t> packed;
            size_t n=0;
            for(unsigned ns=phase;ns/1000<microseconds.size();ns+=t,n++){
                if(n%4==0) packed.push_back(0);
                packed.back()|=microseconds[ns/1000]<<(2*(n%4));
            }
            std::vector<i2c_event> events;
            assert(i2c_decode(packed.data(),n,0,1,receive,&events));
            assert(events.size()==21);
            for(unsigned i=0;i<events.size();i+=7){
                auto *e=&events[i];
                assert(e[0].kind==I2C_START && e[3].kind==I2C_RESTART && e[6].kind==I2C_STOP);
                assert(e[1].kind==I2C_ADDRESS && e[1].value==0x68 && e[1].ack && !e[1].read);
                assert(e[2].kind==I2C_DATA && e[2].value==0x00 && e[2].ack);
                assert(e[4].kind==I2C_ADDRESS && e[4].value==0x68 && e[4].ack && e[4].read);
                assert(e[5].kind==I2C_DATA && e[5].value==0x37 && !e[5].ack);
            }
            runs++;
        }
    }
    std::printf("PASS: %u sampling offsets/rates, packet %u us; 0x68 W ACK 00 ACK / 0x68 R ACK 37 NACK.\n",
                runs,fixture.span);
}
