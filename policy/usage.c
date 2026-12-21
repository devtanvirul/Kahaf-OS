#include "usage.h"

enum UsageResult usage_record(Usage *state,UsageSample next)
{
    if (!state || !next.customer || !next.epoch || !next.sequence) return USAGE_INVALID;
    const UsageSample *old=&state->last;
    if ((old->customer && old->customer!=next.customer) || next.epoch<old->epoch)
        return USAGE_INVALID;
    uint64_t up=next.up,down=next.down;
    if (next.epoch==old->epoch) {
        if (next.sequence<old->sequence || up<old->up || down<old->down)
            return USAGE_INVALID;
        up-=old->up;
        down-=old->down;
        if (next.sequence==old->sequence)
            return (up || down) ? USAGE_INVALID : USAGE_REPEAT;
    }
    if (up>UINT64_MAX-state->uploaded || down>UINT64_MAX-state->downloaded)
        return USAGE_OVERFLOW;
    state->uploaded+=up;
    state->downloaded+=down;
    state->last=next;
    return USAGE_OK;
}
