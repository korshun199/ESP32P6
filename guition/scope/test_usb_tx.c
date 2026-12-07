#include "wide_usb.h"
#include <assert.h>

typedef struct {
    unsigned writes, drains, fail_write, fail_drain;
    size_t accepted, failed_request, partial;
} fake_t;

static size_t fake_put(void *ctx,const void *data,size_t bytes)
{
    fake_t *f=ctx;
    assert(data && bytes);
    if(++f->writes==f->fail_write){
        f->failed_request=bytes;
        assert(f->partial<bytes);
        f->accepted+=f->partial;
        return f->partial;
    }
    f->accepted+=bytes;
    return bytes;
}

static bool fake_drain(void *ctx)
{
    fake_t *f=ctx;
    return ++f->drains!=f->fail_drain;
}

static live_result_t run(bool wide,fake_t *f)
{
    static const uint8_t bytes[WIDE_BYTES]={0};
    usb_tx_probe_t probe={.sink={f,fake_put,fake_drain}};
    const checked_usb_t io=usb_tx_probe_io(&probe);
    const live_result_t result=wide?checked_wide_frame(io,3,7,bytes,sizeof bytes):
        checked_live_frame(io,3,7,1000000,bytes,4096);
    assert(probe.accepted==f->accepted);
    if(f->failed_request){
        assert(probe.requested==f->failed_request);
        assert(probe.returned==f->partial);
    } else assert(probe.requested==probe.returned);
    return result;
}

int main(void)
{
    for(unsigned wide=0;wide<2;++wide){
        fake_t ok={0};
        assert(run(wide,&ok)==LIVE_OK && ok.drains==2 && ok.writes>6);
        fake_t first={.fail_write=1};
        assert(run(wide,&first)==LIVE_WRITE && !first.accepted && !first.drains);
        fake_t middle={.fail_write=3,.partial=5};
        assert(run(wide,&middle)==LIVE_WRITE && middle.accepted>5 && !middle.drains);
        fake_t body={.fail_drain=1};
        assert(run(wide,&body)==LIVE_BODY_DRAIN && body.writes+1==ok.writes && body.drains==1);
        fake_t end={.fail_write=ok.writes};
        assert(run(wide,&end)==LIVE_END_WRITE && end.drains==1 && end.accepted==body.accepted);
        fake_t tail={.fail_drain=2};
        assert(run(wide,&tail)==LIVE_END_DRAIN && tail.accepted==ok.accepted && tail.drains==2);
    }
    puts("PASS: short and wide USB TX diagnostics, six outcomes each.");
}
