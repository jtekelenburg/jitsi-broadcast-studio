#include <jbs/engine.h>
int main() {
    jbs_engine* e = nullptr;
    jbs_config c{sizeof(jbs_config),32};
    if (jbs_engine_create(&c,&e)!=JBS_OK || !e) return 1;
    int result = 0;
    if (jbs_engine_state(e)!=JBS_STOPPED || jbs_engine_start(e)!=JBS_OK ||
        jbs_engine_start(e)!=JBS_STATE || jbs_engine_state(e)!=JBS_RUNNING ||
        jbs_engine_stop(e)!=JBS_OK || jbs_engine_stop(e)!=JBS_STATE) result=2;
    jbs_engine_destroy(e);
    c.max_channels=0;
    if (jbs_engine_create(&c,&e)!=JBS_INVALID || e) return 3;
    return result;
}
