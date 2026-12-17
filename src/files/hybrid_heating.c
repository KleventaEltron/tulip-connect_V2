#include "hybrid_heating.h"
#include <string.h>

uint16_t HYBRID_HEATING_DecodeDelay(uint16_t storedValue)
{
    return storedValue >= 1 && storedValue <= HYBRID_HEATING_DELAY_MAX_MINUTES + 1 ?
        storedValue - 1 : HYBRID_HEATING_DELAY_DEFAULT_MINUTES;
}

void HYBRID_HEATING_Initialize(HYBRID_HEATING_DATA *data)
{
    memset(data, 0, sizeof(*data));
}

static void resetCycle(HYBRID_HEATING_DATA *data)
{
    data->cycle = false;
    data->assistanceLatched = false;
    data->elapsedSeconds = 0;
    data->previouslyEligible = false;
}

void HYBRID_HEATING_Update(HYBRID_HEATING_DATA *data, const HYBRID_HEATING_INPUT *input)
{
    uint32_t delta = data->initialized ? input->nowSeconds - data->lastSeconds : 0;
    data->lastSeconds = input->nowSeconds;
    data->initialized = true;
    data->request = false;
    if (!input->enabled) {
        resetCycle(data);
        data->state = HYBRID_DISABLED;
        data->reason = HYBRID_REASON_DISABLED;
        return;
    }
    if (!input->allowed || !input->heatingSelected) {
        resetCycle(data);
        data->state = HYBRID_BLOCKED;
        data->reason = input->allowed ? HYBRID_REASON_MODE : HYBRID_REASON_BLOCKED;
        return;
    }
    if (!input->heatingSide) {
        data->previouslyEligible = false;
        data->state = HYBRID_PAUSED;
        data->reason = HYBRID_REASON_DIVERSION;
        return;
    }
    if (!input->valid || input->targetDeciC <= 0 || input->targetDeciC > 940 ||
        input->temperatureDeciC < -400 || input->temperatureDeciC > 999 ||
        input->restartDeciC >= input->targetDeciC ||
        input->delaySeconds > HYBRID_HEATING_DELAY_MAX_MINUTES * 60UL) {
        data->previouslyEligible = false;
        data->state = HYBRID_INVALID;
        data->reason = HYBRID_REASON_INVALID;
        return;
    }
    if (input->temperatureDeciC >= input->targetDeciC) {
        resetCycle(data);
        data->state = HYBRID_IDLE;
        data->reason = HYBRID_REASON_TARGET_REACHED;
        return;
    }
    if (!data->cycle && input->temperatureDeciC <= input->restartDeciC) {
        data->cycle = true;
        data->elapsedSeconds = 0;
        delta = 0;
    }
    if (!data->cycle) {
        data->state = HYBRID_IDLE;
        data->reason = HYBRID_REASON_WAITING_CYCLE;
        return;
    }
    if (data->previouslyEligible) {
        data->elapsedSeconds = delta > UINT32_MAX - data->elapsedSeconds ?
            UINT32_MAX : data->elapsedSeconds + delta;
    }
    data->previouslyEligible = true;
    if (data->elapsedSeconds >= input->delaySeconds) data->assistanceLatched = true;
    data->request = data->assistanceLatched;
    data->state = data->request ? HYBRID_ASSISTING : HYBRID_TIMING;
    data->reason = data->request ? HYBRID_REASON_DELAY_ELAPSED : HYBRID_REASON_WAITING_TARGET;
}
